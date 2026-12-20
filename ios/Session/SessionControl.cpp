// SPDX-License-Identifier: GPL-3.0-or-later
// Wire fields follow KDE Connect's RemoteDesktopPlugin and VirtualMonitorPlugin.
#include "SessionControl.hpp"
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <arpa/inet.h>
#include <algorithm>
#include <stdexcept>
namespace flatheadset {
namespace {
constexpr auto monitor="kdeconnect.virtualmonitor";
constexpr auto requestType="kdeconnect.virtualmonitor.request";
bool hexPin(const std::string& s) {
    return s.size()==64 && s.find_first_not_of("0123456789abcdef")==std::string::npos;
}
bool numericHost(std::string s) {
    const auto zone=s.find('%');
    if(zone!=std::string::npos) {
        if(s.substr(zone+1).empty() || s.substr(zone+1).find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.")!=std::string::npos)return false;
        s.resize(zone);
    }
    in6_addr a6{};in_addr a4{};
    return inet_pton(AF_INET6,s.c_str(),&a6)==1 || (zone==std::string::npos && inet_pton(AF_INET,s.c_str(),&a4)==1);
}
std::string nonce() {
    unsigned char b[16];if(RAND_bytes(b,sizeof(b))!=1)throw std::runtime_error("Random source failed");
    std::string s;for(auto c:b){s+="0123456789abcdef"[c>>4];s+="0123456789abcdef"[c&15];}return s;
}
bool boundedText(const Json& b,const char* key,size_t limit) {
    if(!b.contains(key) || !b[key].is_string())return false;
    const auto& s=b[key].get_ref<const std::string&>();
    return !s.empty() && s.size()<=limit && std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32 || c==127;});
}
}
SessionGrant::~SessionGrant(){if(!password_.empty())OPENSSL_cleanse(password_.data(),password_.size());}
SessionControl::SessionControl(std::string id,std::string pin,std::string local,std::string address,PanelSize size)
    :peerId_(std::move(id)),peerPin_(std::move(pin)),localPin_(std::move(local)),address_(std::move(address)) {
    if(peerId_.empty() || !hexPin(peerPin_) || !hexPin(localPin_) || !numericHost(address_) ||
       size.width<320 || size.width>7680 || size.width%2 || size.height<240 || size.height>4320 ||
       size.refreshMilliHz<=0 || size.refreshMilliHz>1000000 ||
       // "custom": the Custom viewer (row 1106); the computer's panel service takes the id as it is and echoes it.
       (size.lensProfile!="none" && size.lensProfile!="shinecon-fit-d" && size.lensProfile!="cardboard-default" && size.lensProfile!="custom"))throw std::runtime_error("Invalid paired panel");
    panel_={{"version",1},{"identity",localPin_},{"name",size.tracked?"iStereoVR":"Flat Headset"},{"width",size.width},{"height",size.height},
            {"refreshMilliHz",size.refreshMilliHz},{"scale",1.0},{"widthMm",0},{"heightMm",0},{"splitEye",true},{"lensProfile",size.lensProfile},
            // This app takes a picture of any size up to its panel on HEVC and H.264, each eye fitted by one factor
            // (row 1034); an older KRdp ignores the key, KRdp +stereo3d17 bounds the stream by the panel.
            {"anySize",true}};
    if(size.tracked)panel_["tracking"]="orientation";
}
SessionControl::~SessionControl(){invalidate();}
void SessionControl::invalidate(){if(live_)live_->store(false);grant_.reset();live_.reset();deadline_=0;}
void SessionControl::authorize(const std::string& pin) {
    if(pin.size()!=peerPin_.size() || CRYPTO_memcmp(pin.data(),peerPin_.data(),pin.size())!=0) {
        revoke();throw std::runtime_error("Peer not paired");
    }
    trusted_=true;status_=SessionStatus::Idle;
}
void SessionControl::revoke(){invalidate();trusted_=false;available_=false;answered_=false;asked_=false;sessionId_.clear();status_=SessionStatus::Untrusted;}
Json SessionControl::command(const char* action) const {
    return packet(requestType,{{"protocolVersion",2},{"action",action},{"sessionId",sessionId_}});
}
Json SessionControl::capabilities() const {
    if(!trusted_)throw std::runtime_error("Peer not paired");
    return packet(monitor,{{"protocolVersion",2},{"action","capabilities"},{"supports_rdp",true},
        {"supports_virt_mon",false},{"supports_remote_desktop",false},{"sessionModes",Json::array()},
        {"resolutions",Json::array({{{"resolution",std::to_string(panel_["width"].get<int>())+"x"+std::to_string(panel_["height"].get<int>())},{"scale",1.0}}})},
        {"rdpFeatures",{{"graphicsPipeline",true},{"h264",true},{"avc444",true},{"progressive",true},{"nla",true},{"tls",true},{"tlsFingerprint",true}}}});
}
Json SessionControl::capabilityRequest() const {
    if(!trusted_)throw std::runtime_error("Peer not paired");
    return packet(requestType,{{"protocolVersion",2},{"action","requestCapabilities"}});
}
Json SessionControl::request(int64_t now) {
    if(!trusted_){status_=SessionStatus::Untrusted;return nullptr;}
    if(!sessionId_.empty())return nullptr;
    // Row 762i, continuation 10: asked before the computer has said what it offers. "Offers no headset desktop" is said
    // only for an answer that says so; until the answer, the ask is kept and the question goes again now.
    if(!answered_) {
        if(asked_)return nullptr;
        invalidate();asked_=true;deadline_=now+RequestSeconds;nextAsk_=now+AskSeconds;status_=SessionStatus::Asking;
        return capabilityRequest();
    }
    if(!available_){status_=SessionStatus::Unavailable;return nullptr;}
    asked_=false;
    invalidate();sessionId_=nonce();deadline_=now+RequestSeconds;status_=SessionStatus::Waiting;
    auto value=command("request");auto& b=value["body"];
    b["mode"]="virtualMonitor";b["width"]=panel_["width"];b["height"]=panel_["height"];b["scale"]=1.0;b["quality"]=70;b["panel"]=panel_;
    return value;
}
Json SessionControl::poll(int64_t now) {
    if(!trusted_ || !asked_ || !sessionId_.empty())return nullptr;
    // The answer came and says yes: the kept ask becomes the request (receive() already said a no).
    if(answered_)return available_?request(now):nullptr;
    if(now>=nextAsk_){nextAsk_=now+AskSeconds;return capabilityRequest();}
    return nullptr;
}
// A failure ends a kept ask too (row 762i, continuation 11): nothing is asked or requested until the next Catch.
void SessionControl::fail(SessionStatus reason){invalidate();asked_=false;status_=reason;}
void SessionControl::receive(const Json& value,int64_t now) {
    if(!trusted_){fail(SessionStatus::Untrusted);return;}
    try {
        const auto& b=value.at("body");const auto type=value.at("type");
        if(type!=monitor && type!=requestType)return;
        if(b.at("protocolVersion")!=2){fail(SessionStatus::Invalid);return;}
        const auto action=b.at("action");
        if(type==monitor && action=="capabilities") {
            const bool supported=b.value("supports_remote_desktop",false) && b.value("supports_virt_mon",false) && b.contains("nativePanelVersion") && b["nativePanelVersion"]==1;
            available_=supported;answered_=true;
            // A kept ask: yes leaves it to poll(), which sends the request; no ends it with the answer's sentence.
            if(sessionId_.empty() && asked_){if(!supported){asked_=false;fail(SessionStatus::Unavailable);}}
            // Row 762i, continuation 12, settled point 11: a yes with nothing asked changes only the idle sentences; a
            // session's end (Stop, a failure, a time-out) stays on the status line, and the yes is kept for the next Catch.
            // A no with nothing asked says the computer cannot, as before.
            else if(sessionId_.empty()){if(!supported || status_==SessionStatus::Idle || status_==SessionStatus::Unavailable)status_=supported?SessionStatus::Idle:SessionStatus::Unavailable;}
            else if(!supported)fail(SessionStatus::Unavailable);
            return;
        }
        // Old, unsolicited and cross-session replies can never create or replace credentials.
        if(sessionId_.empty() || b.value("sessionId",std::string())!=sessionId_)return;
        if(expire(now))return;
        if(type==monitor && action=="status") {
            const auto state=b.value("status",std::string());
            if(state=="failed")fail(SessionStatus::Refused);
            else if(state=="stopped")fail(SessionStatus::Stopped);
            else if(!live_ && state=="awaitingPermission")status_=SessionStatus::Permission;
            else if(!live_ && state=="starting")status_=SessionStatus::Starting;
            return;
        }
        if(type!=requestType || action!="connect" || live_ ||
           (status_!=SessionStatus::Waiting && status_!=SessionStatus::Permission && status_!=SessionStatus::Starting))return;
        if(b.value("protocol",std::string())!="rdp" || b.value("security",std::string())!="nla" ||
           b.value("certificateHash",std::string())!="sha256" || b.value("status",std::string())!="ready" ||
           !b.contains("panel") || b["panel"]!=panel_ || !b.contains("port") || !b["port"].is_number_integer() || b["port"]<1 || b["port"]>65535 ||
           !boundedText(b,"username",256) || !boundedText(b,"password",4096) || !boundedText(b,"certificateFingerprint",64) ||
           !hexPin(b["certificateFingerprint"].get<std::string>()) || (b.contains("host") && b["host"]!=address_)) {
            fail(SessionStatus::Invalid);return;
        }
        grant_=std::unique_ptr<SessionGrant>(new SessionGrant);
        grant_->host_=address_;grant_->port_=b["port"];grant_->username_=b["username"];grant_->password_=b["password"];
        grant_->fingerprint_=b["certificateFingerprint"];grant_->width_=panel_["width"];grant_->height_=panel_["height"];
        live_=std::make_shared<std::atomic<bool>>(true);grant_->live_=live_;status_=SessionStatus::Connecting;
        deadline_=now+30;
    }catch(const Json::exception&){fail(SessionStatus::Invalid);}
}
std::unique_ptr<SessionGrant> SessionControl::takeGrant(){return std::move(grant_);}
Json SessionControl::connected() {
    if(!trusted_ || !live_ || !live_->load() || status_!=SessionStatus::Connecting)return nullptr;
    deadline_=0;status_=SessionStatus::Connected;return command("clientConnected");
}
// Stop ends a kept ask as well as a session (row 762i, continuation 11): a later yes requests nothing.
Json SessionControl::stop(SessionStatus reason) {
    Json value=sessionId_.empty()?Json():command("stop");invalidate();asked_=false;sessionId_.clear();status_=reason;return value;
}
void SessionControl::waitingForDecoderChoice(int64_t now) {
    if(status_==SessionStatus::Connecting && deadline_)deadline_=now+30;
}
// The request's time ran out: a kept ask the computer never answered says so (NoAnswer); a request already sent, Timeout.
// A kept ask whose yes was received has been answered in time: its request goes at the next poll() (continuation 11).
bool SessionControl::expire(int64_t now) {
    if(asked_ && answered_ && available_ && sessionId_.empty())return false;
    if(deadline_ && now>=deadline_){const bool unanswered=asked_ && sessionId_.empty();asked_=false;fail(unanswered?SessionStatus::NoAnswer:SessionStatus::Timeout);return true;}
    return false;
}
const char* statusName(SessionStatus status) {
    switch(status) {
        case SessionStatus::Untrusted:return "not paired";case SessionStatus::Unavailable:return "the computer offers no headset desktop";
        case SessionStatus::Idle:return "paired, idle";case SessionStatus::Waiting:return "requesting the desktop";
        case SessionStatus::Permission:return "waiting for the request to be allowed on the computer";case SessionStatus::Starting:return "the computer is starting the desktop";
        case SessionStatus::Connecting:return "connecting to the desktop";case SessionStatus::Connected:return "desktop connected";
        case SessionStatus::Refused:return "the computer refused the session";case SessionStatus::Invalid:return "the computer sent an invalid session";
        case SessionStatus::Certificate:return "the desktop certificate does not match the paired session";case SessionStatus::Failed:return "the desktop connection failed";
        case SessionStatus::Timeout:return "the desktop request timed out";case SessionStatus::Stopped:return "session stopped";
        case SessionStatus::Asking:return "asking the computer what it offers";case SessionStatus::NoAnswer:return "the computer did not answer what it offers";
    }
    return "unknown";
}
}
