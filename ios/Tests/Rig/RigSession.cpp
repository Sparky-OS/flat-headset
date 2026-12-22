// SPDX-License-Identifier: GPL-3.0-or-later
// The receiver's own session code against a real KRdp in the rig: a paired grant made the way the KDE Connect
// reply makes it, then RdpSession for a fixed time. Every picture the receiver hands to its presentation queue
// is read back: its sequence, the rig picture's frame number in each eye, and the monotonic time it was taken.
#include "../../Session/PictureFit.hpp"
#include "../../Session/RdpSession.hpp"
#include "../MotionFixture.hpp"
#include "../../Sources/OsdMenu.hpp"
#include "../../Sources/PoseBand.hpp"
#include "../../Sources/VolumeKeys.hpp"
#include "../MenuKeyStandIn.hpp"
#include <algorithm>
#include <vector>
#include <atomic>
#include <cstring>
#include <mutex>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include "../../Session/SessionLog.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sys/resource.h>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <thread>
using namespace flatheadset;
namespace {
long long monotonic() {timespec now{};clock_gettime(CLOCK_MONOTONIC,&now);return now.tv_sec*1000000000LL+now.tv_nsec;}
std::string slurp(const std::string& path) {
    std::ifstream in(path,std::ios::binary);if(!in)throw std::runtime_error("cannot read "+path);
    std::ostringstream out;out<<in.rdbuf();return out.str();
}
int size(const std::string& text,char axis) {
    const auto x=text.find('x');if(x==std::string::npos)throw std::runtime_error("size is WIDTHxHEIGHT: "+text);
    return std::stoi(axis=='w'?text.substr(0,x):text.substr(x+1));
}
// The rig picture's frame number, read from one eye: four grey blocks of 3 bits each (Fixture.cpp).
// EYE is the eye's rectangle in the decoded picture. The picture's window is that eye as KWin lays out the link,
// so the blocks are read in the eye's own pixels: on sbs-720 they stand at 72-pixel steps of a 1280x720 eye
// (a dumped picture), not at the 960x1080 panel eye scaled to it, which read the background on every 720 link.
// PAINTED is the eye's height as the fixture painted it; SX and SY are how KRdp squeezed it on a half link:
// it crops each 1280x720 eye from the 2560x720 output and scales it to 640x720 (sbs-half) or 1280x360 (tb-half).
int frameNumber(const Frame& f,int ex,int ey,int painted,double sx,double sy) {
    const double side=painted/10.0;
    int number=0;
    for(int i=0;i<4;++i) {
        const int cx=ex+static_cast<int>(std::lround(side*(1+1.5*i)*sx));
        const int cy=ey+static_cast<int>(std::lround(side*sy));
        const int r=std::max(1,static_cast<int>(side*std::min(sx,sy)/8));
        long sum=0,count=0;
        for(int y=cy-r;y<=cy+r;++y)for(int x=cx-r;x<=cx+r;++x) {
            if(x<0 || y<0 || x>=static_cast<int>(f.width) || y>=static_cast<int>(f.height))continue;
            sum+=f.pixels[(static_cast<size_t>(y)*f.width+x)*4+1];++count;
        }
        if(!count)return -1;
        const int level=static_cast<int>(std::lround(static_cast<double>(sum)/count/36.0));
        number|=std::min(7,std::max(0,level))<<(3*i);
    }
    return number;
}
// Row 1034: the output's pictures KWin may fit into a stream of the size its consumer asked for (FH_RIG_SOURCE_PICTURES,
// WxH[,WxH]); each eye stands in its half by one factor, centred, as KWin's fitEyes places it (outputscreencastsource.cpp).
struct SourcePlacement{int x=0,y=0,painted=0;double scale=1;};
std::vector<SourcePlacement> sourcePlacements(int fw,int fh) {
    std::vector<SourcePlacement> result;const char* list=std::getenv("FH_RIG_SOURCE_PICTURES");if(!list || fw<2 || fw%2 || fh<1)return result;
    std::string text(list);std::size_t at=0;
    while(at<text.size()) {
        const std::size_t end=std::min(text.find(',',at),text.size());const std::string item=text.substr(at,end-at);at=end+1;
        const std::size_t x=item.find('x');if(x==std::string::npos)continue;
        const int sw=std::atoi(item.substr(0,x).c_str()),sh=std::atoi(item.substr(x+1).c_str());if(sw<2 || sh<1)continue;
        const int half=fw/2;const double s=std::min(static_cast<double>(half)/(sw/2),static_cast<double>(fh)/sh);
        int w=std::clamp(static_cast<int>(std::lround(sw/2*s)),1,half),h=std::clamp(static_cast<int>(std::lround(sh*s)),1,fh);
        w-=(half-w)%2;h-=(fh-h)%2;if(w<1 || h<1)continue;
        result.push_back({(half-w)/2,(fh-h)/2,sh,s});
    }
    return result;
}
}
namespace {
// The tracked row's stand-in for StereoDroidVR's pose socket: KRdp's HeadsetPoseConsumer connects to
// $XDG_RUNTIME_DIR/stereodroidvr/pose (SOCK_SEQPACKET) and sends fixed 160-byte "SDVR" records (ABI 1:
// kind at 6; capture, source capture, uncertainty and origin at 72/80/88/96; xyzw doubles at 104; source
// epoch, mounting, valid and reason at 136/140/144/148). Every record is kept as received.
struct PoseRecord { unsigned kind=0,reason=0; std::uint64_t capture=0,source=0,uncertainty=0,origin=0; double xyzw[4]{}; std::uint32_t epoch=0,mounting=0,valid=0; };
class PoseSink {
public:
    explicit PoseSink(const std::string& path):path_(path) {
        const auto slash=path.rfind('/');if(slash!=std::string::npos)::mkdir(path.substr(0,slash).c_str(),0700);
        ::unlink(path.c_str());
        listen_=::socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
        sockaddr_un address{};address.sun_family=AF_UNIX;
        if(listen_<0 || path.size()>=sizeof(address.sun_path))throw std::runtime_error("pose socket path");
        std::memcpy(address.sun_path,path.c_str(),path.size()+1);
        if(::bind(listen_,reinterpret_cast<sockaddr*>(&address),sizeof(address))!=0 || ::listen(listen_,4)!=0)throw std::runtime_error("pose socket "+path);
        thread_=std::thread([this]{run();});
    }
    ~PoseSink(){run_=false;thread_.join();::close(listen_);::unlink(path_.c_str());}
    std::vector<PoseRecord> records() const {std::lock_guard<std::mutex> lock(mutex_);return records_;}
    unsigned connections() const {return connections_;}
private:
    std::string path_;int listen_=-1;std::atomic<bool> run_{true};std::atomic<unsigned> connections_{0};
    mutable std::mutex mutex_;std::vector<PoseRecord> records_;std::thread thread_;
    static std::uint64_t at(const unsigned char* b,int offset,int width){std::uint64_t v=0;for(int i=0;i<width;++i)v|=std::uint64_t(b[offset+i])<<(8*i);return v;}
    void run() {
        std::vector<pollfd> fds{{listen_,POLLIN,0}};
        while(run_) {
            if(::poll(fds.data(),fds.size(),50)<=0)continue;
            if(fds[0].revents&POLLIN){const int c=::accept4(listen_,nullptr,nullptr,SOCK_CLOEXEC);if(c>=0){fds.push_back({c,POLLIN,0});++connections_;}}
            for(std::size_t i=1;i<fds.size();++i) {
                if(!(fds[i].revents&(POLLIN|POLLHUP)))continue;
                unsigned char b[256];const auto n=::recv(fds[i].fd,b,sizeof(b),0);
                if(n<=0){::close(fds[i].fd);fds.erase(fds.begin()+static_cast<long>(i));--i;continue;}
                if(n!=160 || std::memcmp(b,"SDVR",4)!=0 || at(b,4,2)!=1)continue;
                PoseRecord r;r.kind=static_cast<unsigned>(at(b,6,2));r.capture=at(b,72,8);r.source=at(b,80,8);r.uncertainty=at(b,88,8);r.origin=at(b,96,8);
                for(int k=0;k<4;++k){const auto bits=at(b,104+8*k,8);std::memcpy(&r.xyzw[k],&bits,8);}
                r.epoch=static_cast<std::uint32_t>(at(b,136,4));r.mounting=static_cast<std::uint32_t>(at(b,140,4));r.valid=static_cast<std::uint32_t>(at(b,144,4));r.reason=static_cast<unsigned>(at(b,148,2));
                std::lock_guard<std::mutex> lock(mutex_);records_.push_back(r);
            }
        }
        for(std::size_t i=1;i<fds.size();++i)::close(fds[i].fd);
    }
};
std::uint64_t phoneClock(){timespec now{};clock_gettime(CLOCK_MONOTONIC_RAW,&now);return static_cast<std::uint64_t>(now.tv_sec)*1000000000ULL+static_cast<std::uint64_t>(now.tv_nsec);}
// Continuation 8, --menu=message: the rig's stand-in for a computer that has the menu keys. KRdp's own session is the
// computer; this sits where FreeRDP hands the pose channel to the phone's code and does what MenuKeyStandIn.hpp says: it
// reads the phone's HELLO, marks KRdp's SELECT as choosing the menu keys when the phone offered them, numbers everything
// toward the phone again, and sends the keys of the computer's controller between KRdp's messages. ORDER_ keeps the
// deliveries to the phone in one sequence (KRdp's bytes and the keys); STATE_ guards the sender, which the phone's
// writes reach from the client's worker.
class StandInLink final : public PoseLink {
public:
    using PoseLink::PoseLink;
    bool opened(const void* channel,Writer writer) override {
        {std::lock_guard<std::mutex> lock(state_);if(channel_ && channel_!=channel)return PoseLink::opened(channel,std::move(writer));sender_.reset();channel_=channel;}
        // The writer is the channel's (it holds FreeRDP's channel, dropped by PoseLink at closed()); THIS outlives it.
        auto observed=[this,writer](const std::vector<std::uint8_t>& m){{std::lock_guard<std::mutex> lock(state_);sender_.fromPhone(m.data(),m.size());}return writer(m);};
        const bool taken=PoseLink::opened(channel,observed);
        if(!taken){std::lock_guard<std::mutex> lock(state_);if(channel_==channel)channel_=nullptr;}
        return taken;
    }
    void received(const void* channel,const std::uint8_t* data,std::size_t size) override {
        std::lock_guard<std::mutex> order(order_);std::vector<std::uint8_t> out;
        {std::lock_guard<std::mutex> lock(state_);if(channel!=channel_)out.assign(data,data+size);else out=sender_.toPhone(data,size);}
        if(!out.empty())PoseLink::received(channel,out.data(),out.size());
    }
    void closed(const void* channel) override {{std::lock_guard<std::mutex> lock(state_);if(channel==channel_)channel_=nullptr;}PoseLink::closed(channel);}
    // A key of the computer's controller; false when this session did not choose the menu keys (nothing is sent).
    bool key(test::MenuKeySender::Key k,bool pressed,std::uint64_t timeNs) {
        std::lock_guard<std::mutex> order(order_);std::vector<std::uint8_t> m;const void* channel=nullptr;
        {std::lock_guard<std::mutex> lock(state_);channel=channel_;if(channel)m=sender_.key(k,pressed,timeNs);}
        if(m.empty())return false;
        PoseLink::received(channel,m.data(),m.size());return true;
    }
    bool chosen() const {std::lock_guard<std::mutex> lock(state_);return sender_.chosen();}
    std::uint64_t sent() const {std::lock_guard<std::mutex> lock(state_);return sender_.sent();}
private:
    std::mutex order_;
    mutable std::mutex state_;
    test::MenuKeySender sender_;
    const void* channel_=nullptr;
};
std::string rectText(const EyeRect& r){char b[96];std::snprintf(b,sizeof(b),"%.1f,%.1f,%.1f,%.1f",r.x,r.y,r.width,r.height);return b;}
}
int main(int argc,char** argv) {
    std::map<std::string,std::string> a;
    for(int i=1;i<argc;++i){std::string s=argv[i];const auto eq=s.find('=');if(s.rfind("--",0)!=0 || eq==std::string::npos){std::cerr<<"arguments are --key=value\n";return 2;}a[s.substr(2,eq-2)]=s.substr(eq+1);}
    // The tracked row takes the port, user, password and certificate from the panel service's reply (rig-acquire).
    const bool trackedRow=a.count("tracked") && a["tracked"]=="1";
    for(const char* key:{"decoded","panel","millihz","seconds","layout","out"})
        if(!a.count(key)){std::cerr<<"missing --"<<key<<"\n";return 2;}
    for(const char* key:{"port","user","password-file","certificate"})
        if(!trackedRow && !a.count(key)){std::cerr<<"missing --"<<key<<"\n";return 2;}
    if(trackedRow && !a.count("motion")){std::cerr<<"missing --motion\n";return 2;}
    const std::string out=a["out"],layout=a["layout"];
    const int width=size(a["decoded"],'w'),height=size(a["decoded"],'h');
    SessionLog::shared().open(out+"/flat-headset.log",64*1024*1024);
    // The paired grant, made exactly as a KDE Connect reply makes it (SessionTest.cpp), carrying the rig server's port,
    // its bench credential and the pin of its certificate. Loopback in a container with no network.
    const auto peer=makeIdentity(),local=makeIdentity();
    const auto peerPin=certificatePin(peer.certificate),localPin=certificatePin(local.certificate);
    std::string password=trackedRow?std::string():slurp(a["password-file"]);while(!password.empty() && (password.back()=='\n'||password.back()=='\r'))password.pop_back();
    // iStereoVR (--tracked=1): the panel asks for head tracking; the computer's side is KRdp's panel service, reached
    // through rig-acquire (row.sh) with the descriptor this receiver wrote, as the KDE Connect plugin would pass it.
    const bool tracked=a.count("tracked") && a["tracked"]=="1";
    PanelSize panelSize{width,height,std::stoi(a["millihz"])};panelSize.tracked=tracked;
    if(a.count("lens"))panelSize.lensProfile=a["lens"]; // FH_RIG_LENS: the viewer's id in the descriptor (custom, row 1106).
    SessionControl control(peer.id,peerPin,localPin,"127.0.0.1",panelSize);
    control.authorize(peerPin);
    control.receive(packet("kdeconnect.virtualmonitor",{{"protocolVersion",2},{"action","capabilities"},{"supports_remote_desktop",true},{"supports_virt_mon",true},{"nativePanelVersion",1}}),0);
    const auto request=control.request(1);
    if(tracked) {
        {std::ofstream panel(out+"/panel-request.json.part");panel<<request["body"]["panel"].dump();}
        std::rename((out+"/panel-request.json.part").c_str(),(out+"/panel-request.json").c_str());
        const long long deadline=monotonic()+60000000000LL;
        while(monotonic()<deadline && !std::ifstream(out+"/acquire-reply.json"))std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const auto reply=Json::parse(slurp(out+"/acquire-reply.json"));
        // As the computer's KDE Connect plugin does (virtualmonitorplugin.cpp, sendConnectionInfo): the connect packet
        // carries the panel the phone asked for, and the port, user, password and pin from the panel service's reply.
        control.receive(packet("kdeconnect.virtualmonitor.request",{{"protocolVersion",2},{"action","connect"},{"sessionId",request["body"]["sessionId"]},{"protocol","rdp"},
            {"security","nla"},{"certificateHash","sha256"},{"status","ready"},{"port",reply.at("port")},{"username",reply.at("username")},{"password",reply.at("password")},
            {"certificateFingerprint",reply.at("certificateFingerprint")},{"panel",request["body"]["panel"]}}),2);
    } else
    control.receive(packet("kdeconnect.virtualmonitor.request",{{"protocolVersion",2},{"action","connect"},{"sessionId",request["body"]["sessionId"]},{"protocol","rdp"},
        {"security","nla"},{"certificateHash","sha256"},{"status","ready"},{"port",std::stoi(a["port"])},{"username",a["user"]},{"password",password},
        {"certificateFingerprint",certificatePin(slurp(a["certificate"]))},{"panel",request["body"]["panel"]}}),2);
    auto grant=control.takeGrant();
    if(!grant || !grant->valid()){std::cerr<<"no grant: "<<statusName(control.status())<<"\n";return 1;}
    // The codec entry: --codec=automatic|hevc|h264 (--hevc=1 is the older spelling of hevc). HEVC under Automatic or HEVC:
    // the host has no VideoToolbox, so the rig decodes with the same code and FFmpeg's software decoder.
    HeadsetVideo::Codec codec=a.count("hevc") && a["hevc"]=="1"?HeadsetVideo::Codec::Hevc:HeadsetVideo::Codec::H264;
    if(a.count("codec"))codec=a["codec"]=="automatic"?HeadsetVideo::Codec::Automatic:a["codec"]=="hevc"?HeadsetVideo::Codec::Hevc:HeadsetVideo::Codec::H264;
    const bool hevc=codec!=HeadsetVideo::Codec::H264;
    // iStereoVR's head tracking: the motion file stands in for Core Motion, on this host's raw monotonic clock.
    struct BandLabels : PoseBand::Labels {
        pose::StatusText text=pose::StatusText::Pending;bool quiet=false;
        void show(pose::StatusText t,std::uint16_t,std::uint16_t) override {text=t;}
        void setQuiet(bool q) override {quiet=q;}
        void setRecovery(pose::Recovery) override {}
        void setCancelled(bool,bool) override {}
    } bandLabels;
    PoseBand band;
    std::mutex toldMutex;std::vector<std::pair<long long,std::string>> told;
    // Round 8: declared after what the link's listener takes in by reference (band, told), so the link is destroyed first.
    std::shared_ptr<test::FixtureSensor> sensor;std::shared_ptr<PoseLink> link;std::shared_ptr<StandInLink> standIn;std::unique_ptr<PoseSink> sink;
    // Continuation 8: --menu=1 works the menu with a game controller on the phone (round 7), --menu=message with the
    // computer's controller through MENU_KEY (the stand-in above), --menu=volume with the volume buttons as iOS shows them
    // (VolumeKeys.hpp). The computer's keys reach the menu as the app takes them: the pose worker hands them over, the
    // loop applies them; the queue is shared with the link's listener, never taken in by reference.
    const std::string menuWay=tracked && a.count("menu")?a["menu"]:std::string();
    // Round 9: stamped as they arrive on the row's menu clock (seconds from the script's start), as the app stamps them on
    // its own; the start is known once the session runs, before the first key can come.
    auto menuStartNs=std::make_shared<std::atomic<long long>>(0);
    const auto messageKeys=std::make_shared<osd::MessageKeys>([menuStartNs]{return static_cast<double>(monotonic()-menuStartNs->load())/1e9;});
    if(tracked) {
        const char* runtime=std::getenv("XDG_RUNTIME_DIR");
        sink=std::make_unique<PoseSink>(a.count("pose-socket")?a["pose-socket"]:std::string(runtime?runtime:"/tmp")+"/stereodroidvr/pose");
        sensor=std::make_shared<test::FixtureSensor>(test::readMotion(a["motion"]));
        // The band as the app runs it (PoseBand, round 4): "drawn" is its labels' hidden state, so a build that drew the
        // band while tracking works fails check.py's tracked-pose.
        band.attach(&bandLabels);
        auto listener=[&](pose::State st,pose::Reason r,std::uint16_t source,std::uint16_t rate){
            std::lock_guard<std::mutex> lock(toldMutex);
            band.status(st,r,source,rate);
            told.push_back({monotonic(),std::to_string(static_cast<int>(st))+"/"+std::to_string(static_cast<int>(r))+" text "+std::to_string(static_cast<int>(bandLabels.text))
                +" source "+std::to_string(source)+" "+std::to_string(rate)+" Hz drawn "+(bandLabels.quiet?"no":"yes")});
        };
        if(menuWay=="message"){standIn=std::make_shared<StandInLink>(sensor,phoneClock,listener);link=standIn;}
        else link=std::make_shared<PoseLink>(sensor,phoneClock,listener);
        // As the app in the tracked mode: its menu takes the computer's keys, so HELLO offers them in every tracked row.
        link->setMenuKeys([messageKeys](const pose::MenuKeyEvent& e){messageKeys->push(e.key==pose::MenuKeyCode::Up?osd::Key::Up:osd::Key::Down,e.pressed,e.cancelled);});
        link->setResumed(true);
    }
    // Round 7, --menu=1: iStereoVR's on-screen menu (OsdMenu.hpp, the app's own code) worked as a person works it with a
    // game controller (its Menu button held with the pad's up or down, osd::Controller), on a fixed script from 30% of the
    // row: open, hold up to recenter; open, down, hold up for brightness, up three times, hold down back, hold down to
    // close; open once more and leave it to close by itself. The screen's brightness starts at 0.5 here. Round 8: the same
    // script as the computer's MENU_KEY (--menu=message), and its acts by the volume buttons (--menu=volume, below).
    const bool menuRow=tracked && (menuWay=="1" || menuWay=="message" || menuWay=="volume");
    const int panelWidth=size(a["panel"],'w'),panelHeight=size(a["panel"],'h');
    struct MenuScreen : osd::Screen {
        std::vector<std::pair<long long,std::string>> lines;std::shared_ptr<PoseLink> link;bool* recentered=nullptr;
        double value=0.5;std::vector<double> sets;int opens=0,recenters=0,byHold=0,byTimeout=0,backs=0,noticesShown=0;osd::Page page=osd::Page::Closed;
        osd::Notice notice=osd::Notice::None;bool noticeCleared=false;double width=0,height=0;std::vector<std::string> noticeNames;
        void show(const osd::View& v) override {
            // A notice newly drawn in the open menu (its name kept, in order), and a notice that went while it stayed open.
            if(v.page!=osd::Page::Closed && v.notice!=osd::Notice::None && (page==osd::Page::Closed || notice!=v.notice)){++noticesShown;noticeNames.push_back(osd::noticeName(v.notice));}
            if(v.page!=osd::Page::Closed && page!=osd::Page::Closed && notice!=osd::Notice::None && v.notice==osd::Notice::None)noticeCleared=true;
            page=v.page;notice=v.notice;
            // Round 8, R7-5: what is drawn, as the app lays it out (Desktop.mm's FHMenuPair: the menu's box in each eye from
            // inBothEyes, its parts from osd::parts, the notice's strip only with a notice; nothing while closed).
            std::string at=" at none";
            if(v.page!=osd::Page::Closed) {
                const auto eyes=inBothEyes(EyeElement::Menu,width,height);
                at=" at L "+rectText(eyes[0])+" R "+rectText(eyes[1]);
                if(v.notice!=osd::Notice::None){const auto l=osd::parts(v,eyes[0]),r=osd::parts(v,eyes[1]);at+=" notice L "+rectText(l.notice)+" R "+rectText(r.notice);}
            }
            lines.push_back({monotonic(),"shown "+osd::describe(v)+" drawn "+(v.page==osd::Page::Closed?"no":"yes")+at});
        }
        // Continuation 12, settled point 1: the pose channel answers; the rig's rows run while tracking is active, so the
        // answer is "requested" there and no reason is drawn (the refusal is the tests' row, TrackedOverlayTest).
        osd::Recenter recenter() override {
            ++recenters;if(recentered)*recentered=true;
            const auto answer=link?link->requestRecenter():pose::RecenterAnswer::NoChannel;
            if(answer==pose::RecenterAnswer::Requested)return {};
            lines.push_back({monotonic(),std::string("recenter refused: ")+pose::recenterAnswerName(answer)});
            return {false,static_cast<unsigned>(pose::StatusText::Unavailable),pose::recenterAnswerName(answer)};
        }
        void goBack() override {lines.push_back({monotonic(),"go back"});}
        double brightness() override {return value;}
        void setBrightness(double v) override {value=v;sets.push_back(v);}
        void log(const std::string& line) override {
            lines.push_back({monotonic(),line});SessionLog::shared().write(line);
            if(line.find("opened with")!=std::string::npos)++opens;
            if(line.find("closed with a hold")!=std::string::npos)++byHold;
            if(line.find("closed by itself")!=std::string::npos)++byTimeout;
            if(line.find("back with a hold")!=std::string::npos)++backs;
        }
    } menuScreen;
    menuScreen.width=panelWidth;menuScreen.height=panelHeight;
    osd::Menu menu;osd::Controller menuKeys(menu);
    osd::VolumeKeys volumeKeys(menu,[&menuScreen](const std::string& line){menuScreen.log(line);});
    // Offset in seconds, then the Menu button, the pad's up and down.
    struct Step { double at; bool menu, up, down; };
    const std::vector<Step> menuScript{{0.0,1,1,0},{0.1,1,0,0},{1.0,1,1,0},{1.7,1,0,0},{3.0,1,0,1},{3.1,1,0,0},{3.6,1,0,1},{3.7,1,0,0},
        {4.2,1,1,0},{4.9,1,0,0},{5.5,1,1,0},{5.6,1,0,0},{6.0,1,1,0},{6.1,1,0,0},{6.5,1,1,0},{6.6,1,0,0},{7.0,1,0,1},{7.7,1,0,0},
        {8.5,1,0,1},{9.2,1,0,0},{9.5,0,0,0},{10.0,1,1,0},{10.1,1,0,0},{10.2,0,0,0}};
    std::size_t menuNext=0;Step menuNow{0,0,0,0};bool messageUp=false,messageDown=false;
    // --menu=volume: the same acts by the volume buttons, as the volume they change (from 6/16, the steps 1/16): open with
    // up, hold up to recenter; open with down, down, hold up for brightness, up three times, hold down back, hold down to
    // close; then a hold of up from 8/16 to the top, which opens the menu; one step below the top it shows that a hold of up
    // is not seen there, at the top that up is not seen (round 9, point 3); down once brings the first notice back, down
    // again, as the notice asks, takes it away; the menu is left to close by itself. A held button repeats as iOS did on
    // Daniel's phone (round 10: the first repeat MeasuredRepeatDelay after the first step, then every MeasuredRepeatCadence;
    // round 8 had assumed 0.5 s and 0.1 s, which his numbers read as presses). The row runs 40 s. Continuation 12, settled
    // point 6: on the brightness page each step is a click, so the held down that goes back sets 0.7 and 0.6 before its
    // third step, the hold, puts the screen's 0.8 back and goes back. Continuation 14: at 14/16 on the brightness page nothing is
    // said of a hold of up, which does nothing there.
    struct VolumeStep { double at; int steps; };
    const double d=osd::MeasuredRepeatDelay,c=osd::MeasuredRepeatCadence;
    const std::vector<VolumeStep> volumeScript{{0.0,1},{1.0,1},{1.0+d,1},{1.0+d+c,1},{2.5,-1},{3.5,-1},{4.5,1},{4.5+d,1},{4.5+d+c,1},{6.0,1},{7.0,1},{8.0,1},
        {9.0,-1},{9.0+d,-1},{9.0+d+c,-1},{10.5,-1},{10.5+d,-1},{10.5+d+c,-1},{12.0,1},{12.0+d,1},{12.0+d+c,1},{12.0+d+2*c,1},{12.0+d+3*c,1},
        {12.0+d+4*c,1},{12.0+d+5*c,1},{12.0+d+6*c,1},{14.0,-1},{15.0,-1}};
    std::size_t volumeNext=0;double volume=6.0/16;int volumeSteps=0;bool volumeStarted=false;
    // FH_RIG_DECODER_REFUSES=WxH: the rig's decoder stands in for a phone whose decoder takes pictures up to WxH and
    // refuses to open a larger one, so a refusal and the stop that tells the computer why can be run (row 1034).
    HeadsetVideo::DecoderFactory decoders=hevc?HeadsetVideo::DecoderFactory(makeSoftwareHevcDecoderForTests):HeadsetVideo::DecoderFactory();
    if(const char* refuses=std::getenv("FH_RIG_DECODER_REFUSES"); hevc && refuses) {
        unsigned maxWidth=0,maxHeight=0;
        if(std::sscanf(refuses,"%ux%u",&maxWidth,&maxHeight)!=2 || !maxWidth || !maxHeight){std::cerr<<"FH_RIG_DECODER_REFUSES is WxH\n";return 2;}
        struct Limited : HevcDecoder {
            std::unique_ptr<HevcDecoder> inner;std::uint32_t maxWidth,maxHeight;
            bool open(std::uint32_t w,std::uint32_t h,std::uint32_t rate,std::string& reason) override {
                if(w>maxWidth || h>maxHeight){reason="this phone's HEVC decoder takes up to "+std::to_string(maxWidth)+"x"+std::to_string(maxHeight)+" (the rig's stand-in)";return false;}
                return inner->open(w,h,rate,reason);
            }
            void setOutput(std::uint32_t w,std::uint32_t h) override {inner->setOutput(w,h);}
            bool decode(const std::uint8_t* d,std::size_t n,bool k,std::vector<std::uint8_t>& b,std::string& r) override {return inner->decode(d,n,k,b,r);}
            std::string name() const override {return inner->name();}
            std::pair<std::uint32_t,std::uint32_t> pictureSize() const override {return inner->pictureSize();}
        };
        decoders=[maxWidth,maxHeight]{auto d=std::make_unique<Limited>();d->inner=makeSoftwareHevcDecoderForTests();d->maxWidth=maxWidth;d->maxHeight=maxHeight;
            return std::unique_ptr<HevcDecoder>(std::move(d));};
        std::cout<<"receiver: the decoder stands in for one that takes up to "<<maxWidth<<"x"<<maxHeight<<"\n";
    }
    RdpSession session(std::move(grant),codec,decoders,link);
    auto frames=session.frames();auto choice=session.decoderChoice();auto headset=session.headsetVideo();
    // The red of KRdp's ordering trap: the ready reply goes with the offer, before the graphics pipeline confirms
    // its capabilities (as the Android arm sends it). Marked through the class's own call, nothing else changes.
    if(a.count("ready-at-offer") && a["ready-at-offer"]=="1") {
        std::vector<std::uint8_t> none;headset->graphicsConfirmed(none);
        SessionLog::shared().write("rig: the headset's ready reply goes with the offer (ready-at-offer)");
    }
    // The channel exactly as received, as 32-bit little-endian length and message, for the offline decoder test.
    const unsigned long recordLimit=a.count("record-messages")?std::stoul(a["record-messages"]):0;
    auto record=std::make_shared<std::ofstream>();std::atomic<unsigned long> recorded{0};
    if(recordLimit) {
        record->open(out+"/headset-video.rec",std::ios::binary);
        headset->record([record,recordLimit,&recorded](const std::uint8_t* data,std::size_t size){
            if(recorded>=recordLimit)return;
            ++recorded;
            const std::uint8_t length[4]={static_cast<std::uint8_t>(size),static_cast<std::uint8_t>(size>>8),static_cast<std::uint8_t>(size>>16),static_cast<std::uint8_t>(size>>24)};
            record->write(reinterpret_cast<const char*>(length),4);record->write(reinterpret_cast<const char*>(data),static_cast<std::streamsize>(size));record->flush();
        });
    }
    std::ofstream log(out+"/receiver-frames.log");
    const long long started=monotonic(),until=started+std::stoll(a["seconds"])*1000000000LL;
    int background[3]={-1,-1,-1};
    const unsigned long dumpAt=a.count("dump-frame")?std::stoul(a["dump-frame"]):0;
    // Every Nth taken picture, at most M, for the artifact measure (FH_RIG_DUMP_EVERY, FH_RIG_DUMP_MAX). Copied when taken
    // and written at the end, so no file write delays a take, and with it the headset channel's acknowledgement.
    const unsigned long dumpEvery=a.count("dump-every")?std::stoul(a["dump-every"]):0;
    const unsigned long dumpMax=a.count("dump-max")?std::stoul(a["dump-max"]):40;
    struct Kept { unsigned long taken; int left, right; std::size_t width, height; std::vector<std::uint8_t> pixels; };
    std::vector<Kept> kept;
    long long firstFrame=-1;unsigned long taken=0,matched=0,unread=0;std::uint64_t lastSequence=0,skipped=0;bool choseSoftware=false;
    session.start();
    // The sensor's queue: every sample due is offered to the live channel's client, as Core Motion's handler would.
    std::atomic<bool> feeding{tracked};std::thread feeder;
    if(tracked)feeder=std::thread([&]{while(feeding){sensor->feed(*link,phoneClock());std::this_thread::sleep_for(std::chrono::milliseconds(1));}});
    bool recentered=false;
    if(menuRow){menuScreen.link=link;menuScreen.recentered=&recentered;menu.attach(&menuScreen);}
    const long long menuStart=started+(until-started)*3/10;menuStartNs->store(menuStart);
    int lastRead=-1;long fittedReads=0;
    while(monotonic()<until) {
        // Half way, the person recenters (as the menu's Recenter asks): KRdp starts a new origin. A menu row recenters
        // through the menu.
        if(tracked && !menuRow && !recentered && monotonic()>started+(until-started)/2){recentered=true;link->requestRecenter();SessionLog::shared().write("rig: recenter requested");}
        if(menuRow) {
            const double s=(monotonic()-menuStart)/1e9;
            // The computer's keys are applied every pass, as the app applies them on its menu timer.
            messageKeys->apply(menu,s);
            // The volume is observed from a second before the script, as the app observes it from the screen's start.
            if(menuWay=="volume" && !volumeStarted && s>=-1){volumeStarted=true;volumeKeys.start(volume,s);}
            if(s>=0 && menuWay=="1") {
                while(menuNext<menuScript.size() && menuScript[menuNext].at<=s)menuNow=menuScript[menuNext++];
                menuKeys.state(menuNow.menu,menuNow.up,menuNow.down,s);
            } else if(s>=0 && menuWay=="message") {
                // The person's combination on the computer's controller, as the computer sends it: each key's press and release.
                while(menuNext<menuScript.size() && menuScript[menuNext].at<=s)menuNow=menuScript[menuNext++];
                const bool up=menuNow.menu && menuNow.up,down=menuNow.menu && menuNow.down;
                if(up!=messageUp){messageUp=up;standIn->key(test::MenuKeySender::Key::Up,up,phoneClock());}
                if(down!=messageDown){messageDown=down;standIn->key(test::MenuKeySender::Key::Down,down,phoneClock());}
            } else if(volumeStarted) {
                while(s>=0 && volumeNext<volumeScript.size() && volumeScript[volumeNext].at<=s){volume=std::clamp(volume+volumeScript[volumeNext++].steps/16.0,0.0,1.0);++volumeSteps;volumeKeys.changed(volume,s);}
                volumeKeys.tick(s);
            }
        }
        const auto state=session.state();
        if(state!=RdpSession::State::Connecting && state!=RdpSession::State::Connected)break;
        // The host has no VideoToolbox: H.264 reaches FreeRDP's FFmpeg software decoder only after the person allows it.
        // The rig allows it once, as the person's "Continue with software decoding" does.
        if(choice->state()==DecoderChoice::State::Waiting && choice->useSoftware()){choseSoftware=true;SessionLog::shared().write("rig: software H.264 decoding allowed for this host session");}
        
        if(auto frame=frames->take()) {
            const long long now=monotonic();
            if(firstFrame<0)firstFrame=now;
            ++taken;if(lastSequence && frame->sequence>lastSequence+1)skipped+=frame->sequence-lastSequence-1;lastSequence=frame->sequence;
            const bool topBottom=layout=="tb-720" || layout=="tb-half-720";
            const int ew=topBottom?width:width/2,eh=topBottom?height/2:height;
            double sx=layout=="sbs-half-720"?0.5:1.0,sy=layout=="tb-half-720"?0.5:1.0;
            int painted=static_cast<int>(std::lround(eh/sy)),fx=0,fy=0;
            // A side-by-side picture of another size than the panel (row 1034): each eye stands fitted in its half
            // (PictureFit.hpp), so the blocks are read at the eye's painted height scaled by the fit, from its corner.
            if(headset && !topBottom) {
                auto picture=headset->pictureSize();EyeFit fit;
                // The H.264 path: the desktop the session fits (RdpSession::desktopSize), as the HEVC path's picture size.
                if(!picture.first){const auto d=session.desktopSize();picture={static_cast<std::uint32_t>(d>>32),static_cast<std::uint32_t>(d&0xffffffffu)};}
                if(picture.first && (picture.first!=static_cast<std::uint32_t>(width) || picture.second!=static_cast<std::uint32_t>(height)) &&
                   fitEye(picture.first,picture.second,width,height,fit)){painted=static_cast<int>(picture.second);sx*=fit.scale;sy=fit.scale;fx=fit.x;fy=fit.y;}
            }
            int left=frameNumber(*frame,fx,fy,painted,sx,sy);
            int right=frameNumber(*frame,topBottom?0:ew+fx,topBottom?eh:fy,painted,sx,sy);
            // Row 1034: a placement of a fitted output picture wins when its number follows the last one read.
            if(!topBottom && !(left==right && left>=0 && (lastRead<0 || ((left-lastRead)%4096+4096)%4096<=8))) {
                const auto distance=[&](int v){return lastRead<0?0:((v-lastRead)%4096+4096)%4096;};
                bool fitted=false;
                for(const auto& p:sourcePlacements(width,height)) {
                    const int l=frameNumber(*frame,p.x,p.y,p.painted,sx*p.scale,p.scale),r=frameNumber(*frame,ew+p.x,p.y,p.painted,sx*p.scale,p.scale);
                    if(l==r && l>=0 && distance(l)<=8){left=l;right=r;fitted=true;break;}
                }
                if(fitted)++fittedReads;
            }
            if(left==right && left>=0)lastRead=left;
            if(left==right && left>=0)++matched;else ++unread;
            // The view's dark background near the left eye's top right corner, to compare the two codecs' colours.
            {const std::size_t x=(topBottom?frame->width:frame->width/2)-10;const std::size_t at=(static_cast<std::size_t>(10)*frame->width+x)*4;
             if(frame->pixels.size()>=at+4){background[0]=frame->pixels[at+2];background[1]=frame->pixels[at+1];background[2]=frame->pixels[at];}}
            log<<frame->sequence<<' '<<left<<' '<<right<<' '<<now<<'\n';
            // One received picture as a PPM, to see what a link format carries (FH_RIG_DUMP_FRAME).
            if(dumpAt && taken==dumpAt) {
                std::ofstream ppm(out+"/frame-"+std::to_string(dumpAt)+".ppm",std::ios::binary);
                ppm<<"P6\n"<<frame->width<<' '<<frame->height<<"\n255\n";
                for(std::size_t i=0;i+3<frame->pixels.size();i+=4){const char rgb[3]={static_cast<char>(frame->pixels[i+2]),static_cast<char>(frame->pixels[i+1]),static_cast<char>(frame->pixels[i])};ppm.write(rgb,3);}
            }
            if(dumpEvery && taken%dumpEvery==0 && kept.size()<dumpMax)
                kept.push_back({taken,left,right,frame->width,frame->height,frame->pixels});
        } else std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
    const auto endState=session.state();
    if(tracked){feeding=false;feeder.join();}
    // The tracked row's evidence: every SDVR record KRdp sent, and KRdp's head orientation against the head path the
    // motion file was made from (make_head_motion.py), at the phone time each pose was read.
    std::ostringstream poseSummary;
    if(tracked) {
        const auto records=sink->records();
        std::ofstream sdvr(out+"/sdvr-records.log");
        unsigned registered=0,poses=0,invalidated=0,unregistered=0;double maxError=0,recenterYaw=0;
        // A Recenter turns the origin by the head's yaw at that moment, so what is expected after it is the path turned back by that
        // yaw (row 762i, continuation 16: until then the path itself was expected, and a row whose Recenter fell while pitch and
        // roll gave the head a yaw of 0.9 degrees failed on it). TURNS: each later origin's turn, from its first pose: it must be a
        // turn about the vertical alone (what is not counts as error), and that pose must look forward (recenterYaw).
        std::map<std::uint64_t,motion::Quaternion> turns;std::uint64_t maxOrigin=0;unsigned unmatched=0;
        for(const auto& r:records) {
            sdvr<<r.kind<<' '<<r.capture<<' '<<r.source<<' '<<r.uncertainty<<' '<<r.origin<<' '<<r.xyzw[0]<<' '<<r.xyzw[1]<<' '<<r.xyzw[2]<<' '<<r.xyzw[3]
                <<' '<<r.epoch<<' '<<r.mounting<<' '<<r.valid<<' '<<r.reason<<'\n';
            if(r.kind==0)++registered;else if(r.kind==2)++invalidated;else if(r.kind==3)++unregistered;
            if(r.kind!=1)continue;
            ++poses;maxOrigin=std::max(maxOrigin,r.origin);
            const auto* sample=sensor->sampleAt(r.source);
            if(!sample){++unmatched;continue;}
            const motion::Quaternion got{r.xyzw[0],r.xyzw[1],r.xyzw[2],r.xyzw[3]};
            auto turn=turns.find(r.origin);
            if(turn==turns.end()) {
                const auto by=turns.empty()?motion::Quaternion{0,0,0,1}:motion::multiply(got,motion::conjugate(sample->canonical));
                turn=turns.emplace(r.origin,by).first;
                if(turns.size()>1) {
                    maxError=std::max(maxError,2*std::asin(std::min(1.0,std::hypot(by[0],by[2])))*180/M_PI);
                    const auto back=motion::rotate(got,{0,0,1});recenterYaw=std::max(recenterYaw,std::fabs(std::atan2(back[0],back[2]))*180/M_PI);
                }
            }
            maxError=std::max(maxError,test::angleBetween(got,motion::multiply(turn->second,sample->canonical)));
        }
        std::ofstream statuses(out+"/pose-statuses.log");
        {std::lock_guard<std::mutex> lock(toldMutex);for(const auto& [t,line]:told)statuses<<(t-started)/1000000<<" ms "<<line<<'\n';}
        const auto facts=link->facts();
        poseSummary<<", \"pose\": {\"socketConnections\": "<<sink->connections()<<", \"registered\": "<<registered<<", \"poses\": "<<poses<<", \"invalidated\": "<<invalidated
            <<", \"unregistered\": "<<unregistered<<", \"unmatched\": "<<unmatched<<", \"maxErrorDegrees\": "<<maxError<<", \"recenterYawDegrees\": "<<recenterYaw<<", \"maxOrigin\": "<<maxOrigin
            <<", \"selected\": "<<(facts.selected?"true":"false")<<", \"rate\": "<<facts.rate<<", \"mounting\": "<<facts.mounting<<", \"published\": "<<facts.published
            <<", \"sensorStarts\": "<<sensor->starts()<<", \"recentered\": "<<(recentered?"true":"false")
            <<", \"menuKeysOffered\": "<<(facts.menuKeysOffered?"true":"false")<<", \"menuKeysChosen\": "<<(facts.menuKeysSelected?"true":"false")<<", \"menuKeys\": "<<facts.menuKeys<<"}";
    }
    if(menuRow) {
        // Round 8, R7-1: the tracked session ended, so the menu gives the person's own brightness back, as the app does.
        const double brightnessEnd=menuScreen.value;const auto setsByMenu=menuScreen.sets;
        menu.giveBack("the tracked session ended");
        std::ofstream menuLog(out+"/menu.log");
        for(const auto& [t,line]:menuScreen.lines)menuLog<<(t-started)/1000000<<" ms "<<line<<'\n';
        poseSummary<<", \"menu\": {\"opens\": "<<menuScreen.opens<<", \"recenters\": "<<menuScreen.recenters<<", \"closedByHold\": "<<menuScreen.byHold
            <<", \"closedByTimeout\": "<<menuScreen.byTimeout<<", \"backs\": "<<menuScreen.backs<<", \"brightnessEnd\": "<<brightnessEnd<<", \"brightnessGivenBack\": "<<menuScreen.value<<", \"brightnessSets\": [";
        for(std::size_t k=0;k<setsByMenu.size();++k)poseSummary<<(k?", ":"")<<setsByMenu[k];
        poseSummary<<"], \"finalPage\": \""<<osd::pageName(menuScreen.page)<<"\", \"scriptSteps\": "<<(menuWay=="volume"?volumeNext:menuNext)<<", \"way\": \""<<menuWay
            <<"\", \"panel\": ["<<panelWidth<<", "<<panelHeight<<"], \"noticesShown\": "<<menuScreen.noticesShown<<", \"noticeCleared\": "<<(menuScreen.noticeCleared?"true":"false")
            <<", \"noticeNames\": ["<<[&]{std::string j;for(const auto& name:menuScreen.noticeNames)j+=(j.empty()?"\"":", \"")+name+"\"";return j;}()<<"]"<<", \"volumeSteps\": "<<volumeSteps<<", \"keysSent\": "<<(standIn?standIn->sent():0)<<", \"keysChosen\": "<<(standIn && standIn->chosen()?"true":"false")<<"}";
    }
    session.stop();
    headset->record({});
    const auto timing=headset->timing();
    rusage usage{};getrusage(RUSAGE_SELF,&usage);
    const double cpu=usage.ru_utime.tv_sec+usage.ru_utime.tv_usec/1e6+usage.ru_stime.tv_sec+usage.ru_stime.tv_usec/1e6;
    std::ofstream summary(out+"/receiver-summary.json");
    summary<<"{\"state\": \""<<static_cast<int>(endState)<<"\", \"failure\": "<<static_cast<int>(session.failure())<<", \"failureName\": \""<<session.failureName()
           <<"\", \"framesTaken\": "<<taken<<", \"framesPublished\": "<<lastSequence<<", \"framesReplacedBeforeTaken\": "<<skipped
           <<", \"eyesMatched\": "<<matched<<", \"eyesUnread\": "<<unread<<", \"firstFrameSeconds\": "<<(firstFrame<0?-1.0:(firstFrame-started)/1e9)
           <<", \"cpuSeconds\": "<<cpu<<", \"softwareH264Allowed\": "<<(choseSoftware?"true":"false")
           <<", \"hevcChosen\": "<<(hevc?"true":"false")<<", \"headsetState\": "<<static_cast<int>(headset->state())
           <<", \"headsetFrames\": "<<timing.frames<<", \"headsetDecodeMeanMs\": "<<(timing.frames?timing.sumMilliseconds/timing.frames:0.0)
           <<", \"headsetDecodeMaxMs\": "<<timing.maxMilliseconds<<", \"codecFailure\": \""<<session.codecFailure()<<"\", \"recordedMessages\": "<<recorded.load()
           <<", \"backgroundRGB\": ["<<background[0]<<", "<<background[1]<<", "<<background[2]<<"]"
           <<", \"codec\": \""<<HeadsetVideo::codecName(codec)<<"\", \"tracked\": "<<(tracked?"true":"false")<<poseSummary.str()<<"}\n";
    // The kept pictures, BGRA as taken, written as PPM named by the take and the frame number read in each eye; written
    // after the session stopped and the summary was made, so the writing neither leaves a frame untaken nor counts as load.
    for(const auto& k:kept) {
        std::ofstream ppm(out+"/taken-"+std::to_string(k.taken)+"-frame-"+std::to_string(k.left)+"-"+std::to_string(k.right)+".ppm",std::ios::binary);
        ppm<<"P6\n"<<k.width<<' '<<k.height<<"\n255\n";
        for(std::size_t i=0;i+3<k.pixels.size();i+=4){const char rgb[3]={static_cast<char>(k.pixels[i+2]),static_cast<char>(k.pixels[i+1]),static_cast<char>(k.pixels[i])};ppm.write(rgb,3);}
    }
    std::cout<<"receiver: "<<taken<<" pictures taken, "<<matched<<" with the same frame number in both eyes\n";
    if(std::getenv("FH_RIG_SOURCE_PICTURES"))std::cout<<"receiver: "<<fittedReads<<" pictures read where KWin fits "<<std::getenv("FH_RIG_SOURCE_PICTURES")<<" into the stream\n";
    return 0;
}
