// SPDX-License-Identifier: GPL-3.0-or-later
#include "../Session/RdpSession.hpp"
#include "../Session/SessionLog.hpp"
#include <freerdp/freerdp.h>
#include <freerdp/error.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>
#include <type_traits>
#include <utility>
using namespace flatheadset;
template<class F> void rejects(F f){bool failed=false;try{f();}catch(const std::exception&){failed=true;}assert(failed);}
// Row 762i, continuation 10: the rows of a request made before the computer has said what it offers print each check and
// count the failures, so the same rows built against fb02db08 show every red (that tree has no poll(): POLL finds it).
int askFailures=0;
void check(bool ok,const std::string& what){std::cout<<(ok?"PASS: ":"FAIL: ")<<what<<std::endl;if(!ok)++askFailures;}
template<class C,class=void> struct HasPoll:std::false_type{};
template<class C> struct HasPoll<C,std::void_t<decltype(std::declval<C&>().poll(int64_t{}))>>:std::true_type{};
template<class C> Json poll(C& c,int64_t t){if constexpr(HasPoll<C>::value)return c.poll(t);else{(void)c;(void)t;return nullptr;}}
std::string said(const SessionControl& c){return statusName(c.status());}
bool question(const Json& v){return !v.is_null() && v["type"]=="kdeconnect.virtualmonitor.request" && v["body"]["action"]=="requestCapabilities";}
bool desktopRequest(const Json& v){return !v.is_null() && v["type"]=="kdeconnect.virtualmonitor.request" && v["body"]["action"]=="request";}
std::string slurp(const std::string& path){std::ifstream in(path,std::ios::binary);std::ostringstream out;out<<in.rdbuf();return out.str();}
// A loopback listener on a port the system chose; the port is returned through PORT.
int listener(int& port) {
    const int fd=socket(AF_INET,SOCK_STREAM,0);assert(fd>=0);sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    assert(bind(fd,reinterpret_cast<sockaddr*>(&a),sizeof(a))==0 && listen(fd,1)==0);socklen_t n=sizeof(a);
    assert(getsockname(fd,reinterpret_cast<sockaddr*>(&a),&n)==0);port=ntohs(a.sin_port);return fd;
}
RdpSession::State ended(RdpSession& session) {
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    while(std::chrono::steady_clock::now()<until) {
        const auto state=session.state();
        if(state!=RdpSession::State::Idle && state!=RdpSession::State::Connecting && state!=RdpSession::State::Connected)return state;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return session.state();
}
int main() {
    const auto peer=makeIdentity(),local=makeIdentity(),server=makeIdentity(),other=makeIdentity();
    const auto peerPin=certificatePin(peer.certificate),localPin=certificatePin(local.certificate),rdpPin=certificatePin(server.certificate);
    auto caps=packet("kdeconnect.virtualmonitor",{{"protocolVersion",2},{"action","capabilities"},{"supports_remote_desktop",true},{"supports_virt_mon",true},{"nativePanelVersion",1}});
    auto response=[&](const Json& request){return packet("kdeconnect.virtualmonitor.request",{{"protocolVersion",2},{"action","connect"},{"sessionId",request["body"]["sessionId"]},{"protocol","rdp"},{"security","nla"},{"certificateHash","sha256"},{"status","ready"},{"port",3389},{"username","test"},{"password","test-only"},{"certificateFingerprint",rdpPin},{"panel",request["body"]["panel"]}});};
    auto controller=[&]{return std::make_unique<SessionControl>(peer.id,peerPin,localPin,"192.0.2.1",PanelSize{1920,1080,60000});};
    auto begin=[&](SessionControl& c){c.authorize(peerPin);c.receive(caps,0);auto q=c.request(1);assert(!q.is_null());return q;};
    {
        auto c=controller();assert(c->request(0).is_null());rejects([&]{c->authorize(localPin);});rejects([&]{c->capabilities();});
        c->receive(caps,0);assert(!c->takeGrant());
        c->authorize(peerPin);
        rejects([&]{SessionControl bad(peer.id,peerPin,localPin,"untrusted.example",{1920,1080,60000});});
        rejects([&]{RdpSession bad(nullptr);});
    }
    // Row 762i, continuation 10, settled point 1: Daniel asked 2 s after the link (21:37:14) and the computer's answer came
    // 20 s after it (21:37:32). The ask is kept until the answer: asked again every AskSeconds, the request sent by itself
    // when the answer says yes; "no" keeps its sentence; no answer within the request's 45 s has its own.
    {
        auto c=controller();c->authorize(peerPin);
        const Json ask=c->request(2);
        check(question(ask) && said(*c)=="asking the computer what it offers","asked before the answer: the computer is asked again at once and the status says the app is asking ("+said(*c)+")");
        int questions=question(ask),requests=0;
        for(int64_t t=3;t<20;++t){const auto v=poll(*c,t);questions+=question(v);requests+=desktopRequest(v);}
        check(questions==9 && requests==0,"until the answer, the question again every 2 s and no request: "+std::to_string(questions)+" questions from 2 s to 19 s, "+std::to_string(requests)+" requests");
        c->receive(caps,20);
        check(said(*c)=="asking the computer what it offers","the answer says yes: still asking until the request goes ("+said(*c)+")");
        const Json sent=poll(*c,20);
        check(desktopRequest(sent) && said(*c)=="requesting the desktop","the answer says yes: the request goes by itself ("+said(*c)+")");
        // Round 11 (the reader's point on round 10: this passed with no request at all): one request, and none after it.
        int later=0;for(int64_t t=21;t<30;++t){const auto v=poll(*c,t);later+=desktopRequest(v)+question(v);}
        check(desktopRequest(sent) && later==0,"the request goes once: 1 request when the yes came, then "+std::to_string(later)+" more packets from 21 s to 29 s");
        if(desktopRequest(sent))c->receive(packet("kdeconnect.virtualmonitor",{{"protocolVersion",2},{"action","status"},{"sessionId",sent["body"]["sessionId"]},{"status","starting"}}),21);
        check(said(*c)=="the computer is starting the desktop","then the computer's own status: starting ("+said(*c)+")");
    }
    {
        auto c=controller();c->authorize(peerPin);
        c->request(2);
        auto no=caps;no["body"]["supports_remote_desktop"]=false;no["body"]["supports_virt_mon"]=false;c->receive(no,5);
        const Json after=poll(*c,6);
        check(said(*c)=="the computer offers no headset desktop" && after.is_null(),"asked before the answer, and the answer says no: today's sentence, nothing sent ("+said(*c)+")");
        check(c->request(7).is_null() && said(*c)=="the computer offers no headset desktop","asked again after the no: the same sentence at once, nothing sent");
    }
    {
        auto c=controller();c->authorize(peerPin);
        int questions=question(c->request(2));
        for(int64_t t=3;t<47;++t){if(c->expire(t))break;questions+=question(poll(*c,t));}
        check(questions==23,"no answer: the question every 2 s while the 45 s run, "+std::to_string(questions)+" times from 2 s to 46 s");
        check(c->expire(47),"45 s after the ask the request's time is over");
        check(said(*c)=="the computer did not answer what it offers","no answer within the request's 45 s: its own sentence ("+said(*c)+")");
        check(poll(*c,48).is_null() && poll(*c,60).is_null(),"after that nothing more is sent");
    }
    // Row 762i, continuation 11, settled point 1: the ask ends when the person or the link ends it. After Stop, an invalid
    // packet or a revoke, nothing is asked or requested until the next Catch. Each turn runs as Computers.mm's loop does:
    // expire(), then poll(), then what was received.
    auto turns=[&](SessionControl& c,int64_t from,int64_t to,int& questions,int& requests,const Json* answer=nullptr,int64_t at=-1) {
        for(int64_t t=from;t<=to;++t) {
            c.expire(t);const auto v=poll(c,t);questions+=question(v);requests+=desktopRequest(v);
            if(answer && t==at)c.receive(*answer,t);
        }
    };
    {   // Stop while asking (the reader's K1: Daniel stops at 10 s, the computer says yes at 20 s).
        auto c=controller();c->authorize(peerPin);c->request(2);
        int questions=0,requests=0;turns(*c,3,9,questions,requests);
        const Json told=c->stop();
        check(told.is_null() && said(*c)=="session stopped","Stop while asking: nothing to tell the computer, the status says stopped ("+said(*c)+")");
        questions=0;requests=0;turns(*c,10,40,questions,requests,&caps,20);
        check(questions==0 && requests==0,"Stop while asking: the computer is not asked again and the desktop is not requested when its yes comes ("
            +std::to_string(questions)+" questions, "+std::to_string(requests)+" requests from 10 s to 40 s)");
        // Continuation 12, settled point 11: the late yes leaves "Desktop session stopped." on the status line.
        check(said(*c)=="session stopped","Stop while asking, then the yes at 20 s: the status line still says stopped ("+said(*c)+")");
        const Json next=c->request(41);
        check(desktopRequest(next) && said(*c)=="requesting the desktop","the next Catch: the desktop is requested, the yes being known ("+said(*c)+")");
    }
    {   // An invalid packet while asking (the reader's K2).
        auto c=controller();c->authorize(peerPin);c->request(2);
        auto bad=caps;bad["body"]["protocolVersion"]=3;c->receive(bad,5);
        check(said(*c)=="the computer sent an invalid session","an invalid packet while asking: its own sentence ("+said(*c)+")");
        int questions=0,requests=0;turns(*c,6,40,questions,requests,&caps,20);
        check(questions==0 && requests==0,"an invalid packet while asking: nothing more is asked, and the later yes requests nothing ("
            +std::to_string(questions)+" questions, "+std::to_string(requests)+" requests from 6 s to 40 s)");
        check(said(*c)=="the computer sent an invalid session","and the later yes leaves its sentence on the status line ("+said(*c)+")");
        const Json next=c->request(41);
        check(desktopRequest(next),"the next Catch after the invalid packet: the desktop is requested ("+said(*c)+")");
    }
    {   // The yes in the last second of the ask (the reader's K3): the ask was made at 2 s, its time ends at 47 s, the answer
        // is received at 46 s; the next turn runs expire(47) before poll(47).
        auto c=controller();c->authorize(peerPin);c->request(2);
        int questions=0,requests=0;turns(*c,3,46,questions,requests,&caps,46);
        turns(*c,47,47,questions,requests);
        check(requests==1 && said(*c)=="requesting the desktop","a yes received before the ask's time ended requests the desktop, not \"did not answer\" ("
            +std::to_string(requests)+" requests, "+said(*c)+")");
    }
    {   // Unpaired while asking (the reader's K6): nothing is asked or requested after. Held on round 10's tree as well.
        auto c=controller();c->authorize(peerPin);c->request(2);c->revoke();
        int questions=0,requests=0;turns(*c,3,40,questions,requests,&caps,20);
        check(questions==0 && requests==0 && said(*c)=="not paired","unpaired while asking: nothing is asked or requested ("+said(*c)+")");
    }
    assert(askFailures==0);
    {   // The descriptor says this app takes a picture of any size up to its panel (row 1034; KRdp's PanelDescriptor "anySize").
        auto c=controller();auto q=begin(*c);
        assert(q["body"]["panel"].contains("anySize") && q["body"]["panel"]["anySize"]==true && q["body"]["panel"]["splitEye"]==true);
    }
    for(const auto* field:{"protocol","security","certificateHash","certificateFingerprint","username","password","panel","port","status"}) {
        auto c=controller();auto r=response(begin(*c));r["body"].erase(field);c->receive(r,2);assert(!c->takeGrant());assert(c->status()==SessionStatus::Invalid);
    }
    for(const auto& change:Json::array({{{"host","198.51.100.2"}},{{"security","tls"}},{{"port",65536}},{{"port",-1}},{{"port",3389.5}},{{"certificateFingerprint",std::string(64,'X')}},{{"protocolVersion",4294967298ULL}},{{"password",std::string("x\0y",3)}}})) {
        auto c=controller();auto r=response(begin(*c));for(auto i=change.begin();i!=change.end();++i)r["body"][i.key()]=i.value();
        c->receive(r,2);assert(!c->takeGrant());assert(c->status()==SessionStatus::Invalid);
    }
    {
        auto c=controller();auto r=response(begin(*c));r["body"]["panel"]["identity"]=peerPin;c->receive(r,2);assert(!c->takeGrant());
        auto broken=caps;broken["body"]["nativePanelVersion"]=4294967297ULL;c->receive(broken,3);assert(c->status()==SessionStatus::Unavailable);
    }
    {
        auto c=controller();auto q=begin(*c);auto r=response(q);auto stale=r;stale["body"]["sessionId"]="old";c->receive(stale,2);assert(!c->takeGrant());
        c->receive(r,2);auto grant=c->takeGrant();assert(grant && grant->valid());assert(!c->takeGrant());
        c->receive(r,3);assert(!c->takeGrant());assert(!c->connected().is_null());assert(c->connected().is_null());
        auto stop=c->stop();assert(stop["body"]["sessionId"]==q["body"]["sessionId"] && !grant->valid());
        auto next=c->request(4);assert(next["body"]["sessionId"]!=q["body"]["sessionId"]);c->receive(r,5);assert(!c->takeGrant());
        c->receive(response(next),5);grant=c->takeGrant();assert(grant->valid());c->revoke();assert(!grant->valid());c->receive(response(next),6);assert(!c->takeGrant());
    }
    {
        auto c=controller();auto q=begin(*c);c->receive(packet("kdeconnect.virtualmonitor",{{"protocolVersion",2},{"action","status"},{"sessionId",q["body"]["sessionId"]},{"status","awaitingPermission"}}),10);
        assert(c->status()==SessionStatus::Permission);assert(c->expire(46));c->receive(response(q),47);assert(!c->takeGrant());
        c->stop();q=c->request(50);c->receive(response(q),51);auto grant=c->takeGrant();assert(grant->valid());assert(c->expire(81));assert(!grant->valid());
        c->stop();q=c->request(90);c->receive(packet("kdeconnect.virtualmonitor",{{"protocolVersion",2},{"action","status"},{"sessionId",q["body"]["sessionId"]},{"status","failed"}}),91);assert(c->status()==SessionStatus::Refused && !c->takeGrant());
    }
    {
        auto c=controller();auto q=begin(*c);c->receive(response(q),2);auto grant=c->takeGrant();
        c->waitingForDecoderChoice(31);assert(!c->expire(40) && grant->valid());
        c->waitingForDecoderChoice(50);assert(!c->expire(70));assert(c->expire(80) && !grant->valid());
    }
    for(int i=0;i<12;++i) {
        auto c=controller();auto q=begin(*c);c->receive(response(q),2);RdpSession session(c->takeGrant());
        assert(session.carriesLinkMeasurement());
        assert(session.verifyPeer(server.certificate,"192.0.2.1",3389,0));
        assert(!session.verifyPeer(other.certificate,"192.0.2.1",3389,0));
        assert(!session.verifyPeer(server.certificate,"198.51.100.2",3389,0));
        assert(!session.verifyPeer(server.certificate,"192.0.2.1",3390,0));
        assert(!session.verifyPeer(server.certificate,"192.0.2.1",3389,VERIFY_CERT_FLAG_REDIRECT));
        assert(!session.verifyPeer(server.certificate,"192.0.2.1",3389,VERIFY_CERT_FLAG_GATEWAY));
        assert(!session.verifyPeer("not a certificate","192.0.2.1",3389,0));
        c->revoke();assert(!session.verifyPeer(server.certificate,"192.0.2.1",3389,0));
        auto frames=session.frames();assert(frames && frames->active());
        session.stop();assert(!frames->active() && !frames->take());session.start();assert(session.state()==RdpSession::State::Stopped);
    }
    std::cout<<"PASS: paired grants, bounded panel/session replies, refusal/timeout/replay/revocation, exact RDP pins, link measurement offered and no second transport announced, twelve native context lifecycles; no connection attempted in these\n";
    {
        using F=RdpSession::Failure;
        assert(RdpSession::classify(FREERDP_ERROR_CONNECT_FAILED,false,false)==F::Unreachable);
        assert(RdpSession::classify(FREERDP_ERROR_DNS_ERROR,false,false)==F::Unreachable && RdpSession::classify(FREERDP_ERROR_DNS_NAME_NOT_FOUND,false,false)==F::Unreachable);
        assert(RdpSession::classify(FREERDP_ERROR_TLS_CONNECT_FAILED,false,false)==F::Security && RdpSession::classify(FREERDP_ERROR_SECURITY_NEGO_CONNECT_FAILED,false,false)==F::Security);
        assert(RdpSession::classify(FREERDP_ERROR_CONNECT_ACTIVATION_TIMEOUT,false,false)==F::Timeout);
        assert(RdpSession::classify(FREERDP_ERROR_CONNECT_TRANSPORT_FAILED,false,false)==F::Closed && RdpSession::classify(FREERDP_ERROR_CONNECT_TRANSPORT_FAILED,false,true)==F::Closed);
        assert(RdpSession::classify(FREERDP_ERROR_RPC_INITIATED_DISCONNECT,false,true)==F::Closed && RdpSession::classify(FREERDP_ERROR_SUCCESS,false,true)==F::Closed);
        assert(RdpSession::classify(FREERDP_ERROR_POST_CONNECT_FAILED,true,false)==F::Size && RdpSession::classify(FREERDP_ERROR_CONNECT_FAILED,true,false)==F::Size);
        assert(RdpSession::classify(FREERDP_ERROR_POST_CONNECT_FAILED,false,false)==F::Other && RdpSession::classify(FREERDP_ERROR_SUCCESS,false,false)==F::Other);
        for(auto status:{SessionStatus::Untrusted,SessionStatus::Unavailable,SessionStatus::Idle,SessionStatus::Waiting,SessionStatus::Permission,SessionStatus::Starting,SessionStatus::Connecting,
                         SessionStatus::Connected,SessionStatus::Refused,SessionStatus::Invalid,SessionStatus::Certificate,SessionStatus::Failed,SessionStatus::Timeout,SessionStatus::Stopped})
            assert(std::string(statusName(status))!="unknown");
    }
    char folder[]="/tmp/fh-session-log-XXXXXX";assert(mkdtemp(folder));
    const std::string path=std::string(folder)+"/flat-headset.log",older=SessionLog::previous(path);
    {
        auto& log=SessionLog::shared();
        assert(older==std::string(folder)+"/flat-headset.previous.log" && SessionLog::previous("/a.b/log")=="/a.b/log.previous");
        assert(!log.kept() && !log.write("no file yet"));
        log.open(path,200);assert(log.write("first\nline") && log.kept());
        const auto first=slurp(path);assert(first.size()==32 && first.compare(20,12," first line\n")==0 && first[10]=='T' && first[19]=='Z');
        for(int i=0;i<40;++i)assert(log.write("line "+std::to_string(i)));
        // Bounded: the current file and the one previous file each stop one line after the limit; the newest line is in the current one.
        const auto now=slurp(path),before=slurp(older);
        assert(!before.empty() && now.size()<240 && before.size()<240 && now.size()>=28 && now.compare(now.size()-9,9," line 39\n")==0);
        log.open(std::string(folder)+"/no-such-folder/flat-headset.log");assert(!log.write("nowhere") && !log.kept());
        assert(unlink(path.c_str())==0 && unlink(older.c_str())==0);
        log.open(path);
    }
    auto failing=[&](int port,const char* secret) {
        auto c=std::make_unique<SessionControl>(peer.id,peerPin,localPin,"127.0.0.1",PanelSize{1920,1080,60000});
        auto q=begin(*c);auto r=response(q);r["body"]["port"]=port;r["body"]["password"]=secret;c->receive(r,2);
        auto grant=c->takeGrant();assert(grant && grant->valid());
        auto session=std::make_unique<RdpSession>(std::move(grant));
        assert(session->failure()==RdpSession::Failure::None && session->failureName().empty());
        session->start();const auto state=ended(*session);
        std::cout<<"port "<<port<<": state "<<static_cast<int>(state)<<", failure "<<static_cast<int>(session->failure())<<", "<<session->failureName()<<std::endl;
        assert(state==RdpSession::State::Failed);
        return session;
    };
    {
        // Nothing listens on the port: the desktop service was not reached.
        int port=0;const int fd=listener(port);close(fd);
        const auto session=failing(port,"secret-one-never-logged");
        assert(session->failure()==RdpSession::Failure::Unreachable && session->failureName()=="ERRCONNECT_CONNECT_FAILED");
    }
    {
        // A service that takes the connection and closes it: the computer's end.
        int port=0;const int fd=listener(port);
        // FreeRDP comes back once for each security protocol it may still try, so every connection is closed until the test ends.
        std::thread server([fd]{for(;;){const int peer=accept(fd,nullptr,nullptr);if(peer<0)break;close(peer);}});
        const auto session=failing(port,"secret-two-never-logged");shutdown(fd,SHUT_RDWR);server.join();close(fd);
        assert(session->failure()==RdpSession::Failure::Closed && session->failureName()=="ERRCONNECT_CONNECT_TRANSPORT_FAILED");
    }
    const auto text=slurp(path);std::cout<<text;
    assert(text.find("desktop connection starting for a panel of 1920x1080")!=std::string::npos);
    assert(text.find("desktop connection ended: failed, the desktop service was not reached, FreeRDP ERRCONNECT_CONNECT_FAILED")!=std::string::npos);
    assert(text.find("desktop connection ended: failed, the computer closed the connection, FreeRDP ERRCONNECT_CONNECT_TRANSPORT_FAILED")!=std::string::npos);
    assert(text.find("FreeRDP error [")!=std::string::npos || text.find("FreeRDP warning [")!=std::string::npos);
    assert(text.find("never-logged")==std::string::npos && text.find("test-only")==std::string::npos);
    assert(unlink(path.c_str())==0);unlink(older.c_str());assert(rmdir(folder)==0);
    std::cout<<"PASS: each FreeRDP connection error has its reason; a port nothing listens on and a service that closes at once, on loopback, each fail with their reason and FreeRDP's name; the log keeps them with FreeRDP's own messages, bounded to two files, without the password\n";
}
