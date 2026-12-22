// SPDX-License-Identifier: GPL-3.0-or-later
// The iPhone's pose channel client against the contract's own bytes (KRdp's Protocol.cpp and Session.cpp checks, the
// Android arm's StereoPoseController), and the Core Motion mapping against literal signed-axis fixtures.
#include "../Session/Motion.hpp"
#include "../Session/Pose.hpp"
#include "../Session/PoseLink.hpp"
#include <thread>
#include "MotionFixture.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace flatheadset;
using namespace flatheadset::pose;
namespace {
int failures=0;
void check(bool ok,const std::string& what){if(!ok){std::cerr<<"FAIL: "<<what<<"\n";++failures;}}
std::uint64_t get(const std::vector<std::uint8_t>& p,std::size_t at,std::size_t n){std::uint64_t v=0;for(std::size_t i=0;i<n;++i)v|=std::uint64_t(p[at+i])<<(8*i);return v;}
void put(std::vector<std::uint8_t>& p,std::size_t at,std::uint64_t v,std::size_t n){for(std::size_t i=0;i<n;++i)p[at+i]=static_cast<std::uint8_t>(v>>(8*i));}
float getFloat(const std::vector<std::uint8_t>& p,std::size_t at){const auto v=static_cast<std::uint32_t>(get(p,at,4));float f;std::memcpy(&f,&v,4);return f;}
struct Wire {
    std::vector<std::vector<std::uint8_t>> sent;
    std::vector<std::pair<State,Reason>> told;
    std::uint64_t now=1000000000ULL;
};
// SELECT exactly as KRdp's Session builds it.
std::vector<std::uint8_t> selectFrom(const std::vector<std::uint8_t>& hello,std::uint32_t epoch,std::uint16_t hz=60,std::uint16_t sensor=15,std::uint16_t mount=1,std::uint64_t sequence=0) {
    std::vector<std::uint8_t> p(64);
    for(int i=0;i<16;++i)p[i]=static_cast<std::uint8_t>(0xa0+i);
    std::copy(hello.begin()+32,hello.begin()+48,p.begin()+16);
    put(p,32,1,8);put(p,40,hz,2);put(p,42,sensor,2);put(p,44,100,2);put(p,46,250,2);put(p,48,mount,2);put(p,50,1,2);put(p,52,epoch,4);
    return encode(Type::Select,epoch,sequence,5,p);
}
std::vector<std::uint8_t> clockRequest(std::uint32_t epoch,std::uint64_t sequence,std::uint64_t t0) {
    std::vector<std::uint8_t> p(8);put(p,0,t0,8);return encode(Type::ClockRequest,epoch,sequence,t0,p);
}
std::vector<std::uint8_t> statusMessage(std::uint32_t epoch,std::uint64_t sequence,State s,Reason r) {
    std::vector<std::uint8_t> p(8);put(p,0,static_cast<std::uint16_t>(s),2);put(p,2,static_cast<std::uint16_t>(r),2);return encode(Type::Status,epoch,sequence,7,p);
}
std::array<std::uint8_t,16> bytes16(std::uint8_t base){std::array<std::uint8_t,16> a{};for(int i=0;i<16;++i)a[i]=static_cast<std::uint8_t>(base+i);return a;}
}
int main(int argc,char** argv) {
    if(argc!=2){std::cerr<<"usage: pose-test head-motion.rec\n";return 2;}
    // 1. The envelope, byte for byte (KRdp Protocol.cpp encode: magic, version 1, type, total, epoch, sequence, time).
    {
        const auto m=encode(Type::Status,0x01020304,0x1122334455667788ULL,0x0a0b0c0d0e0f1011ULL,{1,2,3,4,5,6,7,8});
        const std::vector<std::uint8_t> expected={'S','D','P','1',1,0,6,0,40,0,0,0,4,3,2,1,0x88,0x77,0x66,0x55,0x44,0x33,0x22,0x11,
            0x11,0x10,0x0f,0x0e,0x0d,0x0c,0x0b,0x0a,1,2,3,4,5,6,7,8};
        check(m==expected,"envelope bytes");
    }
    // 2. The framer: the phone takes SELECT, CLOCK_REQUEST and STATUS, across reads; it refuses the PC's directions and other versions.
    {
        Framer f;std::vector<Message> out;bool unsupported=false;
        auto a=clockRequest(9,1,77),b=statusMessage(9,2,State::Paused,Reason::StaleInput);a.insert(a.end(),b.begin(),b.end());
        for(std::size_t i=0;i<a.size();i+=5)check(f.feed(a.data()+i,std::min<std::size_t>(5,a.size()-i),out,unsupported),"fragmented feed");
        check(out.size()==2 && out[0].type==Type::ClockRequest && out[1].type==Type::Status && out[0].sequence==1,"two framed messages");
        Framer hello;auto h=encode(Type::Hello,0,0,0,std::vector<std::uint8_t>(64));
        check(!hello.feed(h.data(),h.size(),out,unsupported) && !unsupported,"HELLO is the phone's own direction: refused");
        Framer version;auto v=clockRequest(9,1,77);v[4]=2;
        check(!version.feed(v.data(),v.size(),out,unsupported) && unsupported,"another version: refused as unsupported");
        Framer text;std::vector<std::uint8_t> bad(10);put(bad,0,2,2);put(bad,2,0,2);put(bad,4,2,4);bad[8]=0xc0;bad[9]=0x80;
        auto s=encode(Type::Status,0,1,0,bad);check(!text.feed(s.data(),s.size(),out,unsupported),"overlong UTF-8 in a status: refused");
    }
    // 3. HELLO as KRdp's Session accepts it, and the whole client against a scripted computer.
    const auto samples=test::readMotion(argv[1]);
    {
        Wire w;test::FixtureSensor sensor(samples);
        Client c(sensor,[&](const std::vector<std::uint8_t>& m){w.sent.push_back(m);return true;},[&](State s,Reason r){w.told.push_back({s,r});},[&]{return w.now;},bytes16(0x10),bytes16(0x40));
        c.open();
        check(w.sent.size()==1 && w.sent[0].size()==96 && get(w.sent[0],6,2)==1 && get(w.sent[0],12,4)==0,"HELLO: 64 bytes, epoch 0");
        const auto& h=w.sent[0];
        check((get(h,48,8)&1) && (get(h,56,4)&1) && get(h,60,2)>=60 && get(h,60,2)<=120 && get(h,62,2)<=3 && get(h,68,4)>=96 && get(h,78,2)==0,"HELLO fields as KRdp checks them");
        c.setResumed(true);
        auto select=selectFrom(h,7);
        check(c.receive(select.data(),select.size(),w.now),"SELECT received");
        c.pump();
        check(c.facts().selected && sensor.starts()==1 && sensor.running(),"selected: the sensor runs");
        bool active=false;for(const auto& m:w.sent)if(get(m,6,2)==6 && get(m,32,2)==1 && get(m,12,4)==7)active=true;
        check(active,"STATUS Active sent under the epoch");
        // Clock: t0 echoed, the receipt time and the send time on the phone's clock.
        w.now+=1000;auto request=clockRequest(7,1,555);c.receive(request.data(),request.size(),w.now-400);c.pump();
        const auto& reply=w.sent.back();
        check(get(reply,6,2)==5 && get(reply,32,8)==555 && get(reply,40,8)==w.now-400 && get(reply,48,8)==w.now,"CLOCK_RESPONSE t0, t1, t2");
        // Poses: at most one per 1/60 s, only fresh readings, the selected sensor, flags 3 (valid, yaw may drift), mount 1.
        std::size_t poses=0;const auto from=w.sent.size();
        for(int ms=0;ms<1000;++ms){w.now+=1000000;sensor.feed(c,w.now);c.pump();}
        for(std::size_t i=from;i<w.sent.size();++i)if(get(w.sent[i],6,2)==3) {
            ++poses;const auto& m=w.sent[i];
            check(get(m,48,2)==15 && static_cast<std::int16_t>(get(m,50,2))==-1 && get(m,52,4)==3 && get(m,56,4)==1 && get(m,60,4)==1,"POSE fields");
            check(validQuaternion({getFloat(m,32),getFloat(m,36),getFloat(m,40),getFloat(m,44)}),"POSE quaternion xyzw at 0, 4, 8, 12");
        }
        check(poses>=58 && poses<=61,"60 Hz pacing ("+std::to_string(poses)+" poses in 1 s)");
        // A reading older than 100 ms is never sent.
        // (Newer than the last pose sent, so only its age keeps it back.)
        sensor.stop();w.now+=300000000ULL;const auto before=w.sent.size();
        pose::Reading old;old.xyzw={0,0,0,1};old.timeNs=w.now-150000000ULL;old.sourceEpoch=1;c.offer(old);c.pump();
        check(w.sent.size()==before,"a stale reading is not published");
        // Recenter, then paused: the sensor is released at once and the computer told.
        c.requestRecenter();c.pump();
        check(get(w.sent.back(),6,2)==6 && get(w.sent.back(),32,2)==0 && get(w.sent.back(),34,2)==10,"recenter: STATUS Pending, CalibrationRequired");
        c.setResumed(false);c.pump();
        check(get(w.sent.back(),32,2)==2 && get(w.sent.back(),34,2)==0,"paused: STATUS Paused");
        // The computer's Error closes the channel and the sensor.
        auto error=statusMessage(7,2,State::Error,Reason::TimingUnavailable);c.receive(error.data(),error.size(),w.now);c.pump();
        check(c.closed() && !sensor.running() && w.told.back().second==Reason::TimingUnavailable,"Error from the computer closes");
    }
    // 4. Refusals: a SELECT with a wrong nonce echo, a replayed sequence, a rate the phone does not reach.
    {
        Wire w;test::FixtureSensor sensor(samples);
        Client c(sensor,[&](const std::vector<std::uint8_t>& m){w.sent.push_back(m);return true;},[&](State s,Reason r){w.told.push_back({s,r});},[&]{return w.now;},bytes16(0x10),bytes16(0x40));
        c.open();auto select=selectFrom(w.sent[0],7);select[32+16]^=1;c.receive(select.data(),select.size(),w.now);c.pump();
        check(c.closed() && get(w.sent.back(),32,2)==4 && get(w.sent.back(),34,2)==9,"a SELECT echoing another nonce: Error, InvalidMessage");
    }
    {
        Wire w;test::FixtureSensor sensor(samples);
        Client c(sensor,[&](const std::vector<std::uint8_t>& m){w.sent.push_back(m);return true;},[&](State s,Reason r){w.told.push_back({s,r});},[&]{return w.now;},bytes16(0x10),bytes16(0x40));
        c.open();auto select=selectFrom(w.sent[0],7,120);c.receive(select.data(),select.size(),w.now);c.pump();
        check(c.closed() && get(w.sent.back(),32,2)==3 && get(w.sent.back(),34,2)==1,"120 Hz above the phone's 100: Unavailable, NoSensor");
    }
    {
        Wire w;test::FixtureSensor sensor(samples);
        Client c(sensor,[&](const std::vector<std::uint8_t>& m){w.sent.push_back(m);return true;},[&](State s,Reason r){w.told.push_back({s,r});},[&]{return w.now;},bytes16(0x10),bytes16(0x40));
        c.open();auto select=selectFrom(w.sent[0],7);c.receive(select.data(),select.size(),w.now);c.pump();
        auto a=clockRequest(7,3,1),b=clockRequest(7,3,2);c.receive(a.data(),a.size(),w.now);c.receive(b.data(),b.size(),w.now);c.pump();
        check(c.closed() && get(w.sent.back(),34,2)==9,"a replayed sequence: Error, InvalidMessage");
    }
    // 5. What the person reads, as the Android arm's PoseStatusView chooses it.
    {
        check(statusText(State::Unavailable,Reason::StaleInput)==StatusText::Lost && statusText(State::Paused,Reason::StaleInput)==StatusText::Stale,"stale and lost");
        check(statusText(State::Pending,Reason::SensorRestarted)==StatusText::Recenter && statusText(State::Error,Reason::None)==StatusText::Unavailable,"recenter, error");
        check(statusText(State::Unavailable,Reason::TrackerUnavailable)==StatusText::PcMissing && statusText(State::Active,Reason::None)==StatusText::Active,"PC missing, active");
        check(statusText(State::Unavailable,Reason::PeerDisconnected)==StatusText::Disconnected && statusText(State::Stopped,Reason::None)==StatusText::Stopped,"disconnected, stopped");
        // Continuation 11, settled point 3, and continuation 12, settled points 3 and 5: the pose channel ending while the
        // session may go on is "Head tracking stopped" (the phone's 5/11, the computer's 4/11); "PC disconnected" only for
        // the RDP session's end (the phone's 3/11).
        check(statusText(State::Stopped,Reason::PeerDisconnected)==StatusText::Stopped,"the channel closed (Stopped, PeerDisconnected): head tracking stopped");
        check(statusText(State::Error,Reason::PeerDisconnected)==StatusText::Stopped,"the computer's Error, PeerDisconnected (no Active within 5 s): head tracking stopped, not \"PC disconnected\"");
    }
    // 5b. Continuation 12, settled point 1: what the client answers when the person chooses Recenter, as the Android arm's
    // StereoPoseController.requestRecenter at 16fde51: not selected yet; the computer's receiver unavailable (3/6, until
    // another status); requested (the request goes at the next pump); closed. And (settled point 3) a write that fails
    // says "Head tracking stopped", not "PC disconnected".
    {
        Wire w;test::FixtureSensor sensor(samples);bool writes=true;
        Client c(sensor,[&](const std::vector<std::uint8_t>& m){w.sent.push_back(m);return writes;},[&](State s,Reason r){w.told.push_back({s,r});},[&]{return w.now;},bytes16(0x10),bytes16(0x40));
        c.setResumed(true);c.open();
        check(c.requestRecenter()==RecenterAnswer::NotSelected,"before SELECT: not selected, no recenter");
        auto select=selectFrom(w.sent[0],7);c.receive(select.data(),select.size(),w.now);c.pump();
        auto unavailable=statusMessage(7,1,State::Unavailable,Reason::TrackerUnavailable);c.receive(unavailable.data(),unavailable.size(),w.now);c.pump();
        check(c.requestRecenter()==RecenterAnswer::ReceiverUnavailable,"after the computer's 3/6: its receiver is unavailable, no recenter");
        auto active=statusMessage(7,2,State::Active,Reason::None);c.receive(active.data(),active.size(),w.now);c.pump();
        const auto before=w.sent.size();
        check(c.requestRecenter()==RecenterAnswer::Requested,"after the computer's 1/0: requested");
        c.pump();
        bool asked=false;for(std::size_t i=before;i<w.sent.size();++i)if(w.sent[i][6]==static_cast<std::uint8_t>(Type::Status) && get(w.sent[i],32,2)==0 && get(w.sent[i],34,2)==10)asked=true;
        check(asked,"the request went at the next pump (STATUS 0/10)");
        auto clock=clockRequest(7,3,5);c.receive(clock.data(),clock.size(),w.now);writes=false;c.pump(); // Its answer's write fails.
        check(c.closed() && !w.told.empty() && w.told.back().first==State::Stopped && w.told.back().second==Reason::PeerDisconnected
              && statusText(w.told.back().first,w.told.back().second)==StatusText::Stopped,"a write that fails: Stopped, PeerDisconnected, \"Head tracking stopped\"");
        check(c.requestRecenter()==RecenterAnswer::Closed,"closed: no recenter");
    }
    // 5c. Continuation 14, settled point 10: the computer's 3/6 cancels a recenter not sent yet, tells it once and before the
    // state, and nothing goes to the computer even when the receiver is back in the same batch; one already sent is not
    // cancelled, and a 3/6 with none asked says nothing.
    {
        Wire w;test::FixtureSensor sensor(samples);int cancelled=0;std::size_t toldThen=0;
        Client c(sensor,[&](const std::vector<std::uint8_t>& m){w.sent.push_back(m);return true;},[&](State s,Reason r){w.told.push_back({s,r});},[&]{return w.now;},bytes16(0x10),bytes16(0x40));
        c.onRecenterCancelled([&]{++cancelled;toldThen=w.told.size();});
        c.setResumed(true);c.open();auto select=selectFrom(w.sent[0],7);c.receive(select.data(),select.size(),w.now);c.pump();
        const auto recenters=[&]{int n=0;for(const auto& m:w.sent)if(m[6]==static_cast<std::uint8_t>(Type::Status) && get(m,32,2)==0 && get(m,34,2)==10)++n;return n;};
        const int before=recenters();const std::size_t told=w.told.size();
        check(c.requestRecenter()==RecenterAnswer::Requested,"a recenter requested");
        auto unavailable=statusMessage(7,1,State::Unavailable,Reason::TrackerUnavailable);c.receive(unavailable.data(),unavailable.size(),w.now);
        auto active=statusMessage(7,2,State::Active,Reason::None);c.receive(active.data(),active.size(),w.now);c.pump();c.pump();
        check(cancelled==1 && recenters()==before && toldThen==told,"3/6 before it was sent, and 1/0 in the same batch: cancelled, told once and before the state, never sent");
        check(c.requestRecenter()==RecenterAnswer::Requested,"asked again");c.pump();
        check(recenters()==before+1,"and sent");
        auto again=statusMessage(7,3,State::Unavailable,Reason::TrackerUnavailable);c.receive(again.data(),again.size(),w.now);c.pump();
        check(cancelled==1,"a 3/6 after it was sent cancels nothing");
    }
    // 5d. Continuation 14, settled point 8: a status before SELECT closes the client whatever it says, so it is told as a state
    // from which only a new session brings head tracking back.
    for(const auto& [state,reason]:{std::pair{State::Unavailable,Reason::TrackerUnavailable},std::pair{State::Error,Reason::UnsupportedVersion},std::pair{State::Unavailable,Reason::NoSensor}}) { // 3/1 ends it by itself, so it keeps its own state.
        Wire w;test::FixtureSensor sensor(samples);
        Client c(sensor,[&](const std::vector<std::uint8_t>& m){w.sent.push_back(m);return true;},[&](State s,Reason r){w.told.push_back({s,r});},[&]{return w.now;},bytes16(0x10),bytes16(0x40));
        c.open();auto refusal=statusMessage(0,0,state,reason);c.receive(refusal.data(),refusal.size(),w.now);c.pump();
        check(c.closed() && !w.told.empty() && w.told.back().first==(state==State::Error || reason==Reason::NoSensor?state:State::Stopped) && w.told.back().second==reason,
              "a refusal before SELECT ("+std::to_string(static_cast<int>(state))+"/"+std::to_string(static_cast<int>(reason))+"): closed, told as ended");
    }
    // 6. The mapping, literal signed axes (mounting 1, looking at the horizon, in the arbitrary frame turned 0):
    // device x down, y east, z south (out of the screen, toward the face looking north): attitude (0.5, 0.5, -0.5, 0.5),
    // gravity +x. Turned into the world, gravity points down only when the attitude is read device to reference.
    {
        const motion::Quaternion rest{0.5,0.5,-0.5,0.5};
        const auto wire=motion::toWire(rest,motion::Frame::XArbitraryZVertical);
        check(wire[0]==0.5f && wire[1]==0.5f && wire[2]==-0.5f && wire[3]==0.5f,"arbitrary frame: the attitude as it is, xyzw");
        check(std::fabs(motion::gravityAngle(rest,{1,0,0},true))<1e-9,"gravity agrees device to reference");
        check(std::fabs(motion::gravityAngle(rest,{1,0,0},false)-90)<1e-9,"the other direction disagrees by 90 degrees");
        const auto north=motion::toWire({0,0,0,1},motion::Frame::XMagneticNorthZVertical);
        check(std::fabs(north[2]-std::sqrt(0.5f))<1e-6 && std::fabs(north[3]-std::sqrt(0.5f))<1e-6,"magnetic north frame: a quarter turn so north is +Y");
        check(motion::accuracy(motion::Frame::XArbitraryZVertical,2)==-1 && motion::accuracy(motion::Frame::XMagneticNorthZVertical,-1)==0
              && motion::accuracy(motion::Frame::XMagneticNorthZVertical,2)==3,"accuracy");
        check(motion::timestampNs(12.5)==12500000000ULL,"seconds since boot to ns");
        for(const auto& s:samples)check(std::fabs(motion::gravityAngle(s.attitude,s.gravity,true))<1e-6,"fixture gravity consistent");
    }
    // 7. The session's link: one live channel, a second ignored without harming the first, and (continuation 11) "Head
    // tracking unavailable" when the desktop connected and no pose channel came within 5 s.
    {
        std::atomic<std::uint64_t> now{1000000000ULL};std::mutex m;std::vector<std::pair<State,Reason>> told;std::atomic<int> firstWrites{0},secondWrites{0};
        auto sensor=std::make_shared<test::FixtureSensor>(samples);
        PoseLink link(sensor,[&]{return now.load();},[&](State s,Reason r,std::uint16_t,std::uint16_t){std::lock_guard<std::mutex> l(m);told.push_back({s,r});});
        int first=1,second=2;
        check(link.opened(&first,[&](const std::vector<std::uint8_t>& b){++firstWrites;return b.size()==96;}),"the first channel is taken");
        check(!link.opened(&second,[&](const std::vector<std::uint8_t>&){++secondWrites;return true;}),"a second channel is ignored");
        link.closed(&second);
        auto request=clockRequest(0,1,5);(void)request;
        check(firstWrites==1 && secondWrites==0 && !link.facts().selected,"HELLO went to the first channel only");
        link.closed(&first);
        {std::lock_guard<std::mutex> l(m);check(!told.empty() && statusText(told.back().first,told.back().second)==StatusText::Stopped,
            "the closed channel: \"Head tracking stopped\", not \"PC disconnected\" (continuation 11)");}
        check(link.requestRecenter()==RecenterAnswer::Closed,"the closed channel: Recenter answered closed (continuation 12)");
        link.connected(false);
        {std::lock_guard<std::mutex> l(m);check(statusText(told.back().first,told.back().second)==StatusText::Disconnected,"the RDP session ended: \"PC disconnected\"");}
        link.stop();
    }
    {
        std::atomic<std::uint64_t> now{1000000000ULL};std::mutex m;std::vector<std::pair<State,Reason>> told;
        auto sensor=std::make_shared<test::FixtureSensor>(samples);
        PoseLink link(sensor,[&]{return now.load();},[&](State s,Reason r,std::uint16_t,std::uint16_t){std::lock_guard<std::mutex> l(m);told.push_back({s,r});});
        link.connected(true);now+=4900000000ULL;std::this_thread::sleep_for(std::chrono::milliseconds(30));
        {std::lock_guard<std::mutex> l(m);check(told.size()==1 && told[0].first==State::Pending,"nothing before 5 s");}
        now+=200000000ULL;std::this_thread::sleep_for(std::chrono::milliseconds(30));
        {std::lock_guard<std::mutex> l(m);check(told.size()==2 && statusText(told[1].first,told[1].second)==StatusText::Unavailable,
            "no channel 5 s after connecting: the generic \"Head tracking unavailable\" (the phone cannot tell why; continuation 11)");}
        check(link.requestRecenter()==RecenterAnswer::NoChannel,"no channel: Recenter answered no channel (continuation 12)");
        link.stop();
    }
    if(failures){std::cerr<<failures<<" checks failed\n";return 1;}
    std::cout<<"pose channel client: all checks passed\n";
    return 0;
}
