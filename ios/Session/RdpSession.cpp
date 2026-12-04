// SPDX-License-Identifier: GPL-3.0-or-later
#include "RdpSession.hpp"
#include "GdiFrames.hpp"
#include "SessionLog.hpp"
#include <freerdp/client.h>
#include <freerdp/client/cmdline.h>
#include <freerdp/freerdp.h>
#include <freerdp/error.h>
#include <freerdp/gdi/gdi.h>
#include <freerdp/graphics.h>
#include <winpr/synch.h>
#include <winpr/wlog.h>
#include <openssl/crypto.h>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
namespace flatheadset {
namespace {
// FreeRDP's own warnings and errors go to the receiver's log, where the reason of a failed session is read afterwards;
// with WLOG_LEVEL set (a debugging run) every line it prints goes there. Without an open log they go to stderr.
BOOL coreLine(const wLogMessage* message) {
    static const bool all=std::getenv("WLOG_LEVEL")!=nullptr;
    if(!message || !message->TextString || (!all && message->Level<WLOG_WARN))return TRUE;
    const std::string line=std::string("FreeRDP ")+(message->Level>=WLOG_ERROR?"error":message->Level==WLOG_WARN?"warning":"note")+
        " ["+(message->FunctionName?message->FunctionName:"")+"] "+message->TextString;
    if(!SessionLog::shared().write(line))std::fprintf(stderr,"%s\n",line.c_str());
    return TRUE;
}
BOOL coreOther(const wLogMessage*){return TRUE;}
bool captureCoreLog() {
    wLogCallbacks callbacks{};callbacks.data=coreOther;callbacks.image=coreOther;callbacks.message=coreLine;callbacks.package=coreOther;
    auto* root=WLog_GetRoot();
    const bool captured=root && WLog_SetLogAppenderType(root,WLOG_APPENDER_CALLBACK) && WLog_ConfigureAppender(WLog_GetLogAppender(root),"callbacks",&callbacks);
    if(!captured)SessionLog::shared().write("FreeRDP's own messages are not captured in this log");
    return captured;
}
const char* name(RdpSession::State state) {
    switch(state) {
        case RdpSession::State::Idle:return "idle";case RdpSession::State::Connecting:return "connecting";case RdpSession::State::Connected:return "connected";
        case RdpSession::State::CertificateRejected:return "certificate rejected";case RdpSession::State::Refused:return "refused";
        case RdpSession::State::Failed:return "failed";case RdpSession::State::Stopped:return "stopped";
    }
    return "unknown";
}
const char* name(RdpSession::Failure failure) {
    switch(failure) {
        case RdpSession::Failure::None:return "none";case RdpSession::Failure::Unreachable:return "the desktop service was not reached";
        case RdpSession::Failure::Security:return "the secure connection was not set up";case RdpSession::Failure::Timeout:return "the desktop did not start in time";
        case RdpSession::Failure::Size:return "the desktop offered has another size than the panel";case RdpSession::Failure::Closed:return "the computer closed the connection";
        case RdpSession::Failure::Other:return "another reason";
    }
    return "unknown";
}
}
struct RdpSession::Native {
    struct Context {rdpClientContext client;RdpSession* owner;};
    rdpContext* context=nullptr;
    static RdpSession* owner(freerdp* f){return reinterpret_cast<Context*>(f->context)->owner;}
    static int certificate(freerdp* f,const BYTE* pem,size_t length,const char* host,UINT16 port,DWORD flags) {
        if(!pem || !host || length>65536)return 0;
        return owner(f)->verifyPeer(std::string(reinterpret_cast<const char*>(pem),length),host,port,flags)?2:0;
    }
    static BOOL redirect(freerdp*){return FALSE;}
    static SSIZE_T retry(freerdp*,const char*,size_t,void*){return -1;}
    static BOOL authenticate(freerdp*,char**,char**,char**,rdp_auth_reason){return FALSE;}
    static BOOL preConnect(freerdp* f) {
        auto* o=owner(f);if(o->stopped_ || !o->grant_->valid())return FALSE;
        if(PubSub_SubscribeChannelConnected(f->context->pubSub,freerdp_client_OnChannelConnectedEventHandler)<0 ||
           PubSub_SubscribeChannelDisconnected(f->context->pubSub,freerdp_client_OnChannelDisconnectedEventHandler)<0)return FALSE;
        return freerdp_client_load_addins(f->context->channels,f->context->settings);
    }
    static BOOL resize(rdpContext* c) {
        auto* o=reinterpret_cast<Context*>(c)->owner;
        // Native-panel v1 is an exact full-panel pair, never a resized eye.
        const UINT32 width=freerdp_settings_get_uint32(c->settings,FreeRDP_DesktopWidth),height=freerdp_settings_get_uint32(c->settings,FreeRDP_DesktopHeight);
        if(width==static_cast<UINT32>(o->grant_->width_) && height==static_cast<UINT32>(o->grant_->height_))return TRUE;
        o->sizeRefused_=true;
        SessionLog::shared().write("desktop of "+std::to_string(width)+"x"+std::to_string(height)+" refused: the panel is "+std::to_string(o->grant_->width_)+"x"+std::to_string(o->grant_->height_));
        return FALSE;
    }
    static BOOL beginPaint(rdpContext* c) {return beginGdiPaint(c->gdi);}
    static BOOL endPaint(rdpContext* c) {
        auto* o=reinterpret_cast<Context*>(c)->owner;
        if(o->stopped_ || !o->grant_->valid())return FALSE;
        return endGdiPaint(c->gdi,*o->frames_);
    }
    static BOOL softwarePermission(void* user,H264_SOFTWARE_REASON reason) {
        auto* o=static_cast<RdpSession*>(user);
        if(o->stopped_ || !o->grant_->valid())return FALSE;
        if(reason==H264_SOFTWARE_QUERY)return o->decoderChoice_->state()==DecoderChoice::State::Software;
        if(reason!=H264_HARDWARE_INIT_FAILED && reason!=H264_HARDWARE_FORMAT_FAILED)return FALSE;
        const bool accepted=o->decoderChoice_->hardwareFailed(reason==H264_HARDWARE_INIT_FAILED?DecoderChoice::Failure::Initialization:DecoderChoice::Failure::Format);
        return accepted && !o->stopped_ && o->grant_->valid();
    }
    static BOOL postConnect(freerdp* f) {
        auto* o=owner(f);if(o->stopped_ || !o->grant_->valid() || !resize(f->context))return FALSE;
        if(!gdi_init(f,PIXEL_FORMAT_BGRA32))return FALSE;
        f->context->gdi->h264SoftwarePermission=softwarePermission;
        f->context->gdi->h264SoftwarePermissionUser=o;
        f->context->update->DesktopResize=resize;
        f->context->update->BeginPaint=beginPaint;f->context->update->EndPaint=endPaint;
        return TRUE;
    }
    static void postDisconnect(freerdp* f) {
        PubSub_UnsubscribeChannelConnected(f->context->pubSub,freerdp_client_OnChannelConnectedEventHandler);
        PubSub_UnsubscribeChannelDisconnected(f->context->pubSub,freerdp_client_OnChannelDisconnectedEventHandler);
        gdi_free(f);
    }
    ~Native(){if(context)freerdp_client_context_free(context);}
};
RdpSession::RdpSession(std::unique_ptr<SessionGrant> grant):native_(new Native),grant_(std::move(grant)) {
    if(!grant_ || !grant_->valid())throw std::runtime_error("No paired session grant");
    static const bool captured=captureCoreLog();(void)captured;
    frames_=std::make_shared<Frames>(grant_->width_,grant_->height_);
    decoderChoice_=std::make_shared<DecoderChoice>(frames_);
    RDP_CLIENT_ENTRY_POINTS entry{};entry.Size=sizeof(entry);entry.Version=RDP_CLIENT_INTERFACE_VERSION;
    entry.ContextSize=sizeof(Native::Context);
    native_->context=freerdp_client_context_new(&entry);
    if(!native_->context)throw std::runtime_error("RDP context failed");
    reinterpret_cast<Native::Context*>(native_->context)->owner=this;
    auto* f=native_->context->instance;auto* s=native_->context->settings;
    f->PreConnect=Native::preConnect;f->PostConnect=Native::postConnect;f->PostDisconnect=Native::postDisconnect;
    f->RetryDialog=Native::retry;f->Redirect=Native::redirect;f->VerifyX509Certificate=Native::certificate;f->AuthenticateEx=Native::authenticate;
    auto setBool=[&](FreeRDP_Settings_Keys_Bool key,BOOL v){if(!freerdp_settings_set_bool(s,key,v))throw std::runtime_error("RDP policy failed");};
    auto setNumber=[&](FreeRDP_Settings_Keys_UInt32 key,UINT32 v){if(!freerdp_settings_set_uint32(s,key,v))throw std::runtime_error("RDP policy failed");};
    auto setString=[&](FreeRDP_Settings_Keys_String key,const std::string& v){if(!freerdp_settings_set_string(s,key,v.c_str()))throw std::runtime_error("RDP policy failed");};
    setString(FreeRDP_ServerHostname,grant_->host_);setNumber(FreeRDP_ServerPort,grant_->port_);
    setString(FreeRDP_Username,grant_->username_);setString(FreeRDP_Password,grant_->password_);
    setNumber(FreeRDP_DesktopWidth,grant_->width_);setNumber(FreeRDP_DesktopHeight,grant_->height_);setNumber(FreeRDP_ColorDepth,32);
    setNumber(FreeRDP_TcpConnectTimeout,10000);setNumber(FreeRDP_AuthenticationLevel,2);
    // The desktop measures the link (round trip, bandwidth) on the message channel and paces its video by it,
    // and sends those requests whether or not the client offered the channel: a client without it is dropped
    // at the first one. So the receiver carries network auto-detect and the heartbeat, as the Android one does;
    // FreeRDP's client then registers the device channel, with no device redirected.
    for(auto key:{FreeRDP_NetworkAutoDetect,FreeRDP_SupportHeartbeatPdu})setBool(key,TRUE);
    // A FreeRDP client always sends its multitransport block; this receiver has no second transport to name.
    setNumber(FreeRDP_MultitransportFlags,0);
    for(auto key:{FreeRDP_ExternalCertificateManagement,FreeRDP_NlaSecurity,FreeRDP_SupportGraphicsPipeline,
                 FreeRDP_GfxH264,FreeRDP_GfxAVC444,FreeRDP_SoftwareGdi})setBool(key,TRUE);
    for(auto key:{FreeRDP_IgnoreCertificate,FreeRDP_AutoAcceptCertificate,FreeRDP_AutoReconnectionEnabled,
                 FreeRDP_TlsSecurity,FreeRDP_RdpSecurity,FreeRDP_ExtSecurity,FreeRDP_GatewayEnabled,
                 FreeRDP_SupportMultitransport,FreeRDP_AudioPlayback,FreeRDP_AudioCapture,FreeRDP_RedirectClipboard,
                 FreeRDP_RedirectDrives,FreeRDP_RedirectPrinters,FreeRDP_RedirectSmartCards,FreeRDP_RemoteApplicationMode})setBool(key,FALSE);
}
RdpSession::~RdpSession(){stop();if(worker_.joinable())worker_.join();}
std::string RdpSession::failureName() const {const auto error=error_.load();const char* text=error?freerdp_get_last_error_name(error):nullptr;return text?text:"";}
RdpSession::Failure RdpSession::classify(std::uint32_t error,bool sizeRefused,bool wasConnected) {
    if(sizeRefused)return Failure::Size;
    switch(error) {
        case FREERDP_ERROR_CONNECT_FAILED: case FREERDP_ERROR_DNS_ERROR: case FREERDP_ERROR_DNS_NAME_NOT_FOUND:return Failure::Unreachable;
        case FREERDP_ERROR_TLS_CONNECT_FAILED: case FREERDP_ERROR_SECURITY_NEGO_CONNECT_FAILED:return Failure::Security;
        case FREERDP_ERROR_CONNECT_ACTIVATION_TIMEOUT:return Failure::Timeout;
        case FREERDP_ERROR_CONNECT_TRANSPORT_FAILED:return Failure::Closed;
        default:break;
    }
    // A reason the server sent with its disconnect, or a connected session that ended without one, is the computer's end.
    if(GET_FREERDP_ERROR_CLASS(error)==FREERDP_ERROR_ERRINFO_CLASS || (wasConnected && error==FREERDP_ERROR_SUCCESS))return Failure::Closed;
    return Failure::Other;
}
bool RdpSession::carriesLinkMeasurement() const {
    const auto* s=native_->context->settings;
    return freerdp_settings_get_bool(s,FreeRDP_NetworkAutoDetect) && freerdp_settings_get_bool(s,FreeRDP_SupportHeartbeatPdu) &&
        !freerdp_settings_get_bool(s,FreeRDP_SupportMultitransport) && freerdp_settings_get_uint32(s,FreeRDP_MultitransportFlags)==0;
}
void RdpSession::start() {
    std::lock_guard<std::mutex> lock(mutex_);
    if(worker_.joinable())throw std::runtime_error("RDP session already started");
    if(stopped_ || !grant_->valid()){status_=State::Stopped;return;}
    status_=State::Connecting;worker_=std::thread([this]{run();});
}
void RdpSession::stop() {
    stopped_=true;decoderChoice_->cancel();
    std::lock_guard<std::mutex> lock(mutex_);
    if(native_->context && !freerdp_abort_connect_context(native_->context))status_=State::Failed;
}
bool RdpSession::verifyPeer(const std::string& pem,const std::string& host,unsigned port,unsigned flags) {
    bool valid=false;
    try {
        const auto pin=certificatePin(pem);
        valid=!stopped_ && grant_->valid() && !(flags&(VERIFY_CERT_FLAG_GATEWAY|VERIFY_CERT_FLAG_REDIRECT)) &&
            host==grant_->host_ && port==static_cast<unsigned>(grant_->port_) && pin.size()==grant_->fingerprint_.size() &&
            CRYPTO_memcmp(pin.data(),grant_->fingerprint_.data(),pin.size())==0;
    }catch(const std::exception&){}
    if(!valid)status_=State::CertificateRejected;
    return valid;
}
void RdpSession::run() {
    auto* c=native_->context;auto* f=c->instance;bool eventFailed=false;
    SessionLog::shared().write("desktop connection starting for a panel of "+std::to_string(grant_->width_)+"x"+std::to_string(grant_->height_));
    if(!stopped_ && grant_->valid() && freerdp_connect(f)) {
        status_=State::Connected;
        SessionLog::shared().write("desktop connection established");
        while(!stopped_ && grant_->valid() && !freerdp_shall_disconnect_context(c)) {
            HANDLE handles[64];const DWORD count=freerdp_get_event_handles(c,handles,64);
            if(!count || WaitForMultipleObjects(count,handles,FALSE,200)==WAIT_FAILED || !freerdp_check_event_handles(c)){eventFailed=true;break;}
        }
    }
    decoderChoice_->cancel();
    const auto error=freerdp_get_last_error(c);
    const bool disconnected=freerdp_disconnect(f);
    if(stopped_ || !grant_->valid())status_=State::Stopped;
    else if(status_!=State::CertificateRejected) {
        if(error==FREERDP_ERROR_AUTHENTICATION_FAILED)status_=State::Refused;
        else if(eventFailed || !disconnected || error!=FREERDP_ERROR_SUCCESS || status_!=State::Connected) {
            error_=error;failure_=classify(error,sizeRefused_,status_==State::Connected);status_=State::Failed;
        }
        else status_=State::Stopped;
    }
    if(!grant_->password_.empty())OPENSSL_cleanse(grant_->password_.data(),grant_->password_.size());
    const char* errorName=freerdp_get_last_error_name(error);
    SessionLog::shared().write(std::string("desktop connection ended: ")+name(status_.load())+(status_==State::Failed?std::string(", ")+name(failure_.load()):std::string())+
        ", FreeRDP "+(errorName?errorName:"reported no name")+(eventFailed?", its events failed":"")+(disconnected?"":", its disconnect failed"));
}
}
