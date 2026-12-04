// SPDX-License-Identifier: GPL-3.0-or-later
// The receiver's own session code against a real KRdp in the rig: a paired grant made the way the KDE Connect
// reply makes it, then RdpSession for a fixed time. Every picture the receiver hands to its presentation queue
// is read back: its sequence, the rig picture's frame number in each eye, and the monotonic time it was taken.
#include "../../Session/RdpSession.hpp"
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
// EYE is the eye's rectangle in the decoded picture; PANEL is the panel the picture was painted for.
int frameNumber(const Frame& f,int ex,int ey,int ew,int eh,int panelWidth,int panelHeight) {
    const double side=panelHeight/10.0,eyeWidth=panelWidth/2.0;
    int number=0;
    for(int i=0;i<4;++i) {
        const int cx=ex+static_cast<int>(std::lround(side*(1+1.5*i)/eyeWidth*ew));
        const int cy=ey+static_cast<int>(std::lround(side/panelHeight*eh));
        const int r=std::max(1,static_cast<int>(side/panelHeight*eh/8));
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
}
int main(int argc,char** argv) {
    std::map<std::string,std::string> a;
    for(int i=1;i<argc;++i){std::string s=argv[i];const auto eq=s.find('=');if(s.rfind("--",0)!=0 || eq==std::string::npos){std::cerr<<"arguments are --key=value\n";return 2;}a[s.substr(2,eq-2)]=s.substr(eq+1);}
    for(const char* key:{"port","user","password-file","certificate","decoded","panel","millihz","seconds","layout","out"})
        if(!a.count(key)){std::cerr<<"missing --"<<key<<"\n";return 2;}
    const std::string out=a["out"],layout=a["layout"];
    const int width=size(a["decoded"],'w'),height=size(a["decoded"],'h'),panelWidth=size(a["panel"],'w'),panelHeight=size(a["panel"],'h');
    SessionLog::shared().open(out+"/flat-headset.log",64*1024*1024);
    // The paired grant, made exactly as a KDE Connect reply makes it (SessionTest.cpp), carrying the rig server's port,
    // its bench credential and the pin of its certificate. Loopback in a container with no network.
    const auto peer=makeIdentity(),local=makeIdentity();
    const auto peerPin=certificatePin(peer.certificate),localPin=certificatePin(local.certificate);
    std::string password=slurp(a["password-file"]);while(!password.empty() && (password.back()=='\n'||password.back()=='\r'))password.pop_back();
    SessionControl control(peer.id,peerPin,localPin,"127.0.0.1",PanelSize{width,height,std::stoi(a["millihz"])});
    control.authorize(peerPin);
    control.receive(packet("kdeconnect.virtualmonitor",{{"protocolVersion",2},{"action","capabilities"},{"supports_remote_desktop",true},{"supports_virt_mon",true},{"nativePanelVersion",1}}),0);
    const auto request=control.request(1);
    control.receive(packet("kdeconnect.virtualmonitor.request",{{"protocolVersion",2},{"action","connect"},{"sessionId",request["body"]["sessionId"]},{"protocol","rdp"},
        {"security","nla"},{"certificateHash","sha256"},{"status","ready"},{"port",std::stoi(a["port"])},{"username",a["user"]},{"password",password},
        {"certificateFingerprint",certificatePin(slurp(a["certificate"]))},{"panel",request["body"]["panel"]}}),2);
    auto grant=control.takeGrant();
    if(!grant || !grant->valid()){std::cerr<<"no grant: "<<statusName(control.status())<<"\n";return 1;}
    RdpSession session(std::move(grant));
    auto frames=session.frames();auto choice=session.decoderChoice();
    std::ofstream log(out+"/receiver-frames.log");
    const long long started=monotonic(),until=started+std::stoll(a["seconds"])*1000000000LL;
    long long firstFrame=-1;unsigned long taken=0,matched=0,unread=0;std::uint64_t lastSequence=0,skipped=0;bool choseSoftware=false;
    session.start();
    while(monotonic()<until) {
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
            const int left=frameNumber(*frame,0,0,ew,eh,panelWidth,panelHeight);
            const int right=frameNumber(*frame,topBottom?0:ew,topBottom?eh:0,ew,eh,panelWidth,panelHeight);
            if(left==right && left>=0)++matched;else ++unread;
            log<<frame->sequence<<' '<<left<<' '<<right<<' '<<now<<'\n';
        } else std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
    const auto endState=session.state();
    session.stop();
    rusage usage{};getrusage(RUSAGE_SELF,&usage);
    const double cpu=usage.ru_utime.tv_sec+usage.ru_utime.tv_usec/1e6+usage.ru_stime.tv_sec+usage.ru_stime.tv_usec/1e6;
    std::ofstream summary(out+"/receiver-summary.json");
    summary<<"{\"state\": \""<<static_cast<int>(endState)<<"\", \"failure\": "<<static_cast<int>(session.failure())<<", \"failureName\": \""<<session.failureName()
           <<"\", \"framesTaken\": "<<taken<<", \"framesPublished\": "<<lastSequence<<", \"framesReplacedBeforeTaken\": "<<skipped
           <<", \"eyesMatched\": "<<matched<<", \"eyesUnread\": "<<unread<<", \"firstFrameSeconds\": "<<(firstFrame<0?-1.0:(firstFrame-started)/1e9)
           <<", \"cpuSeconds\": "<<cpu<<", \"softwareH264Allowed\": "<<(choseSoftware?"true":"false")<<"}\n";
    std::cout<<"receiver: "<<taken<<" pictures taken, "<<matched<<" with the same frame number in both eyes\n";
    return 0;
}
