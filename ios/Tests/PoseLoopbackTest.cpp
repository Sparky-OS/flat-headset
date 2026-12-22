// SPDX-License-Identifier: GPL-3.0-or-later
// The iPhone's pose client against KRdp's own tracking session (src/stereotracking of the KRdp source given at build
// time), message for message and with no RDP in between: HELLO, SELECT, eight clock exchanges, poses, recenter, pause.
// The computer's clock runs 3 s ahead of the phone's. KRdp's canonical head orientation (look -Z, up +Y) is compared with
// the head path the motion file was made from. Red controls: KRdp told mounting 3, quaternions sent w first, and the
// attitude turned the other way; each must miss the path.
// Continuation 8, MENU_KEY (docs/pose-channel-menu-keys.md): the same run with a phone that offers the menu keys and KRdp
// as it is (a computer without them), with the rig's stand-in for a computer that has them (Tests/MenuKeyStandIn.hpp,
// between KRdp and the phone), and with a phone that does not offer them; each session must be the plain run's. What an
// older phone does with a MENU_KEY a computer sends against the rule, and what KRdp does with one sent to it, are shown.
// The file also builds against a phone without the menu keys (9fe392d8): every phone there is the old one.
// Continuation 12, settled point 3: a phone not resumed from SELECT gets KRdp's Error, PeerDisconnected (4/11) 5 s after
// the session started; the band (as Desktop.mm joins it) says "Head tracking stopped" and the menu still opens.
// Continuation 16, settled point 5: what a KRdp does when its pose receiver is not there or goes away, when the permission is
// not the connection's, and when the desktop session is released; the band's sentence after each.
#include "../Session/Pose.hpp"
#include "../Sources/PoseBand.hpp"
#include "MenuKeyStandIn.hpp"
#include "MotionFixture.hpp"
#include "stereotracking/Session.h"
#if __has_include("../Session/PoseMenuKeys.hpp")
#define FH_MENU_KEYS 1
#endif
#include <algorithm>
#include <cstdlib>
#include <deque>
#include <iostream>
using namespace flatheadset;
namespace st=KRdp::StereoTracking;
namespace {
struct Consumer : KRdp::StereoPoseConsumer {
    std::vector<KRdp::StereoPose> poses;unsigned registered=0,invalidated=0;
    // THERE: the computer's pose receiver runs. As KRdp's own HeadsetPoseConsumer (its server/HeadsetPoseConsumer.h): away, the
    // source is not registered, for the reason TrackerUnavailable.
    bool there=true,connected=false;
    bool available() const noexcept override {return connected && there;}
    KRdp::TrackingReason unavailableReason() const noexcept override {return KRdp::TrackingReason::TrackerUnavailable;}
    bool registerSource(const KRdp::TrackingSource&) noexcept override {++registered;return connected=there;}
    void submitPose(const KRdp::StereoPose& p) noexcept override {poses.push_back(p);}
    void invalidateSource(const KRdp::TrackingSource&,KRdp::TrackingReason) noexcept override {++invalidated;}
    void unregisterSource(const KRdp::TrackingSource&) noexcept override {}
};
struct Result { std::size_t poses=0,posesAfterRestart=0; double maxError=0; std::uint64_t maxOrigin=0; bool sawStale=false,sawActiveAfterPause=false,sawRecenterPrompt=false,timeMapped=true; unsigned starts=0;
    bool offered=false,chosen=false,phoneClosed=false,refusedInvalid=false; std::uint64_t keysSent=0,keysDelivered=0; };
// MENU: the phone has the menu (it offers the menu keys). STANDIN: the stand-in computer sits between KRdp and the phone
// and presses up for 0.6 s at 3 s and down briefly at 4 s; REGARDLESS: it sends them even where the session did not
// choose them.
struct Way { bool menu=false,standIn=false,regardless=false; };
Result run(const std::vector<test::MotionSample>& samples,test::Fault fault,std::uint16_t krdpMount,Way way={}) {
    const std::uint64_t offset=3000000000ULL;
    std::uint64_t phone=5000000000ULL;
    std::deque<std::vector<std::uint8_t>> toPc,toPhone;
    Consumer consumer;
    KRdp::TrackingGrant grant;grant.peerToken=42;grant.remoteInputApproved=true;grant.active=std::make_shared<std::atomic_bool>(true);
    grant.source.source.fill(1);grant.source.session.fill(2);grant.source.lease.fill(3);grant.source.output.fill(4);grant.source.seat="paired-headset";
    st::Session pc(grant,42,{60,15,krdpMount},7,consumer,[&](std::span<const uint8_t> b){toPhone.emplace_back(b.begin(),b.end());return true;},phone+offset);
    test::FixtureSensor sensor(samples,fault);
    Result result;bool paused=false;
    test::MenuKeySender standIn;
    pose::Client client(sensor,[&](const std::vector<std::uint8_t>& m){toPc.push_back(m);return true;},
        [&](pose::State s,pose::Reason r){
            if(pose::statusText(s,r)==pose::StatusText::Stale)result.sawStale=true;
            if(paused && result.sawStale && s==pose::State::Active)result.sawActiveAfterPause=true;
            // A restarted sensor has a new source epoch: KRdp asks for a recenter (SensorRestarted), as on Android.
            if(paused && r==pose::Reason::SensorRestarted && pose::statusText(s,r)==pose::StatusText::Recenter)result.sawRecenterPrompt=true;
        },[&]{return phone;},{9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9},{5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5});
#ifdef FH_MENU_KEYS
    if(way.menu)client.acceptMenuKeys([&](const pose::MenuKeyEvent&){++result.keysDelivered;});
#endif
    client.setResumed(true);client.open();
    for(int ms=0;ms<12000 && !client.closed() && !pc.closed();++ms) {
        phone+=1000000ULL;
        if(ms==6000)client.requestRecenter();
        if(ms==9000){client.setResumed(false);paused=true;}
        if(ms==9500)client.setResumed(true);
        if(ms==9800)client.requestRecenter(); // The person, told "Face forward and recenter", recenters.
        sensor.feed(client,phone);client.pump();
        while(!toPc.empty()){auto m=std::move(toPc.front());toPc.pop_front();if(way.standIn)standIn.fromPhone(m.data(),m.size());pc.receive(m,phone+offset);}
        pc.tick(phone+offset);
        while(!toPhone.empty()) {
            auto m=std::move(toPhone.front());toPhone.pop_front();
            if(way.standIn)m=standIn.toPhone(m.data(),m.size());
            client.receive(m.data(),m.size(),phone);
        }
        if(way.standIn && (ms==3000 || ms==3600 || ms==4000 || ms==4100)) {
            using K=test::MenuKeySender::Key;
            const auto key=standIn.key(ms<4000?K::Up:K::Down,ms==3000 || ms==4000,phone+offset,way.regardless);
            if(!key.empty())client.receive(key.data(),key.size(),phone);
        }
    }
    // Offered and chosen as the stand-in computer saw them, or, with KRdp alone, as the phone's own facts say.
    result.offered=standIn.offered();result.chosen=standIn.chosen();result.keysSent=standIn.sent();result.phoneClosed=client.closed();
#ifdef FH_MENU_KEYS
    if(!way.standIn){result.offered=client.facts().menuKeysOffered;result.chosen=client.facts().menuKeysSelected;}
#endif
    result.poses=consumer.poses.size();result.starts=sensor.starts();
    if(std::getenv("POSE_LOOPBACK_SECONDS")) {
        std::array<unsigned,13> perSecond{};
        for(const auto& p:consumer.poses){const auto s=(p.sourceCaptureTimeNs-5000000000ULL)/1000000000ULL;if(s<perSecond.size())++perSecond[s];}
        std::cout<<"poses per second of the run:";for(auto n:perSecond)std::cout<<' '<<n;std::cout<<'\n';
    }
    for(const auto& p:consumer.poses) {
        const auto* s=sensor.sampleAt(p.sourceCaptureTimeNs);
        if(!s){result.maxError=180;continue;}
        const motion::Quaternion got{p.orientation[0],p.orientation[1],p.orientation[2],p.orientation[3]};
        result.maxError=std::max(result.maxError,test::angleBetween(got,s->canonical));
        result.maxOrigin=std::max(result.maxOrigin,p.origin);
        if(p.sourceEpoch==2)++result.posesAfterRestart;
        const auto mapped=static_cast<std::int64_t>(p.captureTimeNs-p.sourceCaptureTimeNs)-static_cast<std::int64_t>(offset);
        if(std::llabs(mapped)>static_cast<std::int64_t>(p.uncertaintyNs))result.timeMapped=false;
    }
    if(client.closed())std::cerr<<"note: the phone's channel closed during the run\n";
    return result;
}
bool sameSession(const Result& a,const Result& b) {
    return a.poses==b.poses && a.posesAfterRestart==b.posesAfterRestart && a.maxError==b.maxError && a.maxOrigin==b.maxOrigin && a.sawStale==b.sawStale
        && a.sawActiveAfterPause==b.sawActiveAfterPause && a.sawRecenterPrompt==b.sawRecenterPrompt && a.timeMapped==b.timeMapped && a.starts==b.starts && a.phoneClosed==b.phoneClosed;
}
}
int main(int argc,char** argv) {
    if(argc!=2){std::cerr<<"usage: pose-loopback-test head-motion.rec\n";return 2;}
    const auto samples=test::readMotion(argv[1]);
    int failures=0;
    auto say=[&](const char* name,const Result& r){std::cout<<name<<": "<<r.poses<<" poses accepted by KRdp, largest error "<<r.maxError<<" degrees, origin "<<r.maxOrigin
        <<", capture times mapped "<<(r.timeMapped?"within":"OUTSIDE")<<" their uncertainty, sensor starts "<<r.starts<<"\n";};
    const auto green=run(samples,test::Fault::None,1);say("green, mounting 1",green);
    if(green.poses<600 || green.maxError>0.05 || !green.timeMapped){std::cerr<<"FAIL: the phone's poses do not reach KRdp as the head moved\n";++failures;}
    if(green.maxOrigin!=3){std::cerr<<"FAIL: the phone's two recenters did not start origins 2 and 3\n";++failures;}
    if(!green.sawStale || !green.sawActiveAfterPause || green.starts!=2){std::cerr<<"FAIL: pause and resume were not told, or the sensor did not restart\n";++failures;}
    if(!green.sawRecenterPrompt || green.posesAfterRestart<100){std::cerr<<"FAIL: after the restart KRdp did not ask for a recenter, or took no pose after it\n";++failures;}
    // MENU_KEY, continuation 8: each session as the plain one; the keys only where both sides have them.
    auto menuSay=[&](const char* name,const Result& r){say(name,r);std::cout<<"  menu keys: offered "<<(r.offered?"yes":"no")<<", chosen "<<(r.chosen?"yes":"no")
        <<", sent "<<r.keysSent<<", delivered "<<r.keysDelivered<<", phone channel "<<(r.phoneClosed?"closed":"open")<<"\n";};
    const auto phoneWithMenu=run(samples,test::Fault::None,1,{true,false,false});menuSay("a phone with the menu, KRdp as it is",phoneWithMenu);
#if __has_include("stereotracking/MenuKeys.h")
    const bool krdpHasKeys=true; // Row 1301's KRdp (6.7.4-1+stereo3d35 has it) chooses them by itself.
#else
    const bool krdpHasKeys=false;
#endif
    if(!sameSession(green,phoneWithMenu) || phoneWithMenu.chosen!=krdpHasKeys){std::cerr<<"FAIL: a phone that offers the menu keys changed KRdp's session\n";++failures;}
    const auto withStandIn=run(samples,test::Fault::None,1,{true,true,false});menuSay("a phone with the menu, the stand-in computer with the menu keys",withStandIn);
    if(!sameSession(green,withStandIn)){std::cerr<<"FAIL: the menu keys changed the session\n";++failures;}
    if(!withStandIn.offered || !withStandIn.chosen || withStandIn.keysSent!=4 || withStandIn.keysDelivered!=4){std::cerr<<"FAIL: the four keys did not reach the phone's menu\n";++failures;}
    const auto oldPhone=run(samples,test::Fault::None,1,{false,true,false});menuSay("a phone without the menu, the stand-in computer with the menu keys",oldPhone);
    if(!sameSession(green,oldPhone) || oldPhone.offered || oldPhone.chosen || oldPhone.keysSent!=0){std::cerr<<"FAIL: a phone without the menu keys was sent one or its session changed\n";++failures;}
    // What a phone without the capability does with a MENU_KEY all the same: it refuses it, and its channel ends.
    const auto broken=run(samples,test::Fault::None,1,{false,true,true});menuSay("a phone without the menu, a computer sending MENU_KEY against the rule",broken);
    if(!broken.phoneClosed || broken.keysSent==0){std::cerr<<"FAIL: the phone without the menu keys took a MENU_KEY\n";++failures;}
    // What KRdp does with a MENU_KEY sent to it (the direction is the computer's to the phone only): it fails the session.
    {
        Consumer consumer;KRdp::TrackingGrant grant;grant.peerToken=42;grant.remoteInputApproved=true;grant.active=std::make_shared<std::atomic_bool>(true);
        std::vector<std::vector<std::uint8_t>> out;
        st::Session pc(grant,42,{60,15,1},7,consumer,[&](std::span<const uint8_t> b){out.emplace_back(b.begin(),b.end());return true;},1000);
        std::vector<std::uint8_t> key(40,0);const char magic[4]={'S','D','P','1'};std::copy(magic,magic+4,key.begin());key[4]=1;key[6]=7;key[8]=40;key[32]=1;key[34]=1;
        const bool taken=pc.receive(key,2000);
        std::cout<<"KRdp given a MENU_KEY: "<<(taken?"taken":"refused")<<", session "<<(pc.closed()?"closed":"open")<<", its last message type "<<(out.empty()?0:out.back()[6])<<"\n";
        if(taken || !pc.closed()){std::cerr<<"FAIL: KRdp took a MENU_KEY\n";++failures;}
    }
#ifdef FH_MENU_KEYS
    // Round 9 (row 1301, addition 1, point 6): a phone with the menu and no head sensor offers bit 1 alone (HELLO 2).
    // KRdp answers it as it answers any HELLO without bit 0: STATUS Error NoSensor at epoch 0, and the session closes;
    // SELECT is never sent. The phone has already said NoSensor itself and closes on that STATUS.
    {
        Consumer consumer;KRdp::TrackingGrant grant;grant.peerToken=42;grant.remoteInputApproved=true;grant.active=std::make_shared<std::atomic_bool>(true);
        grant.source.source.fill(1);grant.source.session.fill(2);grant.source.lease.fill(3);grant.source.output.fill(4);grant.source.seat="paired-headset";
        std::deque<std::vector<std::uint8_t>> toPc,toPhone;std::uint64_t phone=5000000000ULL;
        st::Session pc(grant,42,{60,15,1},7,consumer,[&](std::span<const uint8_t> b){toPhone.emplace_back(b.begin(),b.end());return true;},phone);
        test::FixtureSensor sensor(samples,test::Fault::None,pose::Sources{false,false,0,0,3,17});
        std::vector<std::pair<pose::State,pose::Reason>> told;std::vector<std::uint8_t> helloCaps,types;
        pose::Client client(sensor,[&](const std::vector<std::uint8_t>& m){toPc.push_back(m);return true;},
            [&](pose::State s,pose::Reason r){told.emplace_back(s,r);},[&]{return phone;},{9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9},{5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5});
        client.acceptMenuKeys([](const pose::MenuKeyEvent&){});client.setResumed(true);client.open();
        for(int ms=0;ms<200 && !(client.closed() && pc.closed());++ms) {
            phone+=1000000ULL;client.pump();
            while(!toPc.empty()){auto m=std::move(toPc.front());toPc.pop_front();if(m.size()>=40 && m[6]==1)helloCaps.assign(m.begin()+48,m.begin()+56);pc.receive(m,phone);}
            pc.tick(phone);
            while(!toPhone.empty()){auto m=std::move(toPhone.front());toPhone.pop_front();types.push_back(m.size()>6?m[6]:0);client.receive(m.data(),m.size(),phone);}
        }
        const bool helloTwo=helloCaps.size()==8 && helloCaps[0]==2 && std::all_of(helloCaps.begin()+1,helloCaps.end(),[](std::uint8_t b){return b==0;});
        const bool noSelect=std::find(types.begin(),types.end(),std::uint8_t(2))==types.end();
        const bool status=!types.empty() && types.back()==6;
        const bool saidNoSensor=std::any_of(told.begin(),told.end(),[](auto& t){return t.first==pose::State::Unavailable && t.second==pose::Reason::NoSensor;});
        std::cout<<"a phone with the menu and no head sensor: HELLO capabilities "<<(helloTwo?"2 (bit 1 alone)":"not 2")<<", KRdp sent "<<types.size()<<" message(s), the last of type "
            <<(types.empty()?0:types.back())<<", SELECT "<<(noSelect?"never sent":"SENT")<<", KRdp's session "<<(pc.closed()?"closed":"open")<<", the phone's channel "
            <<(client.closed()?"closed":"open")<<", the phone said no sensor: "<<(saidNoSensor?"yes":"no")<<"\n";
        if(!helloTwo || !noSelect || !status || !pc.closed() || !client.closed() || !saidNoSensor){std::cerr<<"FAIL: HELLO 2 was not answered as a HELLO without bit 0\n";++failures;}
    }
#endif
    // Continuation 12, settled point 3: the phone is not resumed from SELECT (the app left for the home screen, say) and
    // sends no Active; KRdp's session fails with Error, PeerDisconnected 5 s after it started (Session.cpp's tick), while
    // the RDP session and its picture would go on. The band says "Head tracking stopped", not "PC disconnected"; the
    // menu still opens, Recenter is refused with that line under it and the menu kept (continuation 13), Brightness works.
    {
        struct BandLabels : PoseBand::Labels {
            pose::StatusText text=pose::StatusText::Pending;
            void show(pose::StatusText t,std::uint16_t,std::uint16_t) override {text=t;}
            void setQuiet(bool) override {}
            pose::Recovery recovery=pose::Recovery::None;
            void setRecovery(pose::Recovery what) override {recovery=what;}
            void setCancelled(bool,bool) override {}
        };
        struct MenuScreen : osd::Screen {
            PoseBand* band=nullptr;pose::Client* client=nullptr;double value=0.47;int recenters=0;
            void show(const osd::View&) override {}
            osd::Recenter recenter() override {++recenters;return band->recenter(client->requestRecenter());}
            double brightness() override {return value;}
            void setBrightness(double v) override {value=v;}
            void log(const std::string&) override {}
            void goBack() override {}
        };
        Consumer consumer;KRdp::TrackingGrant grant;grant.peerToken=42;grant.remoteInputApproved=true;grant.active=std::make_shared<std::atomic_bool>(true);
        grant.source.source.fill(1);grant.source.session.fill(2);grant.source.lease.fill(3);grant.source.output.fill(4);grant.source.seat="paired-headset";
        std::deque<std::vector<std::uint8_t>> toPc,toPhone;std::uint64_t phone=5000000000ULL;const std::uint64_t started=phone;
        st::Session pc(grant,42,{60,15,1},7,consumer,[&](std::span<const uint8_t> b){toPhone.emplace_back(b.begin(),b.end());return true;},phone);
        test::FixtureSensor sensor(samples);
        osd::Menu menu;MenuScreen screen;menu.attach(&screen);
        PoseBand band;BandLabels labels;band.attach(&labels); // As Desktop.mm joins them.
        std::vector<std::pair<pose::State,pose::Reason>> told;std::uint64_t failedAt=0;bool selected=false;
        pose::Client client(sensor,[&](const std::vector<std::uint8_t>& m){toPc.push_back(m);return true;},
            [&](pose::State s,pose::Reason r){told.emplace_back(s,r);band.status(s,r,15,60);},[&]{return phone;},{9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9},{5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5});
        screen.band=&band;screen.client=&client;
        client.setResumed(true);client.open();
        for(int ms=0;ms<7000 && !client.closed();++ms) {
            phone+=1000000ULL;sensor.feed(client,phone);client.pump();
            while(!toPc.empty()){auto m=std::move(toPc.front());toPc.pop_front();pc.receive(m,phone);}
            pc.tick(phone);
            while(!toPhone.empty()) {
                auto m=std::move(toPhone.front());toPhone.pop_front();
                if(m.size()>6 && m[6]==2 && !selected){selected=true;client.setResumed(false);} // Not resumed from SELECT on.
                if(m.size()>6 && m[6]==6 && !failedAt)failedAt=phone;
                client.receive(m.data(),m.size(),phone);
            }
        }
        const bool error11=std::any_of(told.begin(),told.end(),[](auto& t){return t.first==pose::State::Error && t.second==pose::Reason::PeerDisconnected;});
        const double after=failedAt?(failedAt-started)/1e9:0;
        double t=1;
        menu.keyDown(osd::Way::Controller,osd::Key::Up,t);menu.keyUp(osd::Way::Controller,osd::Key::Up,t+0.1);t+=0.4;menu.tick(t);
        const bool opened=menu.open();
        menu.keyDown(osd::Way::Controller,osd::Key::Up,t);menu.tick(t+0.5);menu.keyUp(osd::Way::Controller,osd::Key::Up,t+0.6);t+=0.9;menu.tick(t);
        const bool refused=screen.recenters==1 && menu.view().page==osd::Page::Main && menu.view().refused && menu.view().line==static_cast<unsigned>(pose::StatusText::Stopped);
        for(const auto& [key,held]:{std::pair{osd::Key::Down,false},std::pair{osd::Key::Up,true},std::pair{osd::Key::Up,false}}) {
            menu.keyDown(osd::Way::Controller,key,t);if(held)menu.tick(t+0.5);menu.keyUp(osd::Way::Controller,key,t+(held?0.6:0.1));t+=0.9;menu.tick(t);
        }
        const bool brightness=menu.view().page==osd::Page::Brightness && screen.value>0.49 && screen.value<0.51;
        std::cout<<"the phone not resumed from SELECT: KRdp sent "<<(error11?"Error, PeerDisconnected (4/11)":"no 4/11")<<" "<<after<<" s after its session started, its session "
            <<(pc.closed()?"closed":"open")<<"; the band says "<<(labels.text==pose::StatusText::Stopped?"\"Head tracking stopped\"":labels.text==pose::StatusText::Disconnected?"\"PC disconnected\"":"another line")
            <<"; the menu "<<(opened?"opens":"does not open")<<", Recenter "<<(refused?"refused with \"Head tracking stopped\" under it, the menu kept":"not refused with that line")
            <<", Brightness "<<(brightness?"47% to 50%":"not reached")<<"\n";
        if(!error11 || after<5.0 || !pc.closed()){std::cerr<<"FAIL: KRdp did not end the pose session with 4/11 after 5 s\n";++failures;}
        if(labels.text!=pose::StatusText::Stopped){std::cerr<<"FAIL: the computer's 4/11 is not said as \"Head tracking stopped\"\n";++failures;}
        if(labels.recovery!=pose::Recovery::NewSession){std::cerr<<"FAIL: after the computer's 4/11 the band does not say how to get head tracking back\n";++failures;}
        if(!opened || !refused || !brightness){std::cerr<<"FAIL: after the computer's 4/11 the menu does not open, refuse Recenter with the band's line and set the brightness\n";++failures;}
    }
    {
        struct Labels : PoseBand::Labels {
            pose::Recovery recovery=pose::Recovery::None;pose::StatusText text=pose::StatusText::Pending;
            void show(pose::StatusText t,std::uint16_t,std::uint16_t) override {text=t;}
            void setQuiet(bool) override {}
            void setRecovery(pose::Recovery what) override {recovery=what;}
            void setCancelled(bool,bool) override {}
        };
        enum class What { ReceiverAway, ReceiverLost, OtherPeer, NewGrant, Released };
        const auto session=[&](What what,std::vector<std::string>& told,std::size_t& poses,pose::Recovery& after,bool& closed){
            Consumer consumer;consumer.there=what!=What::ReceiverAway;
            KRdp::TrackingGrant grant;grant.peerToken=what==What::OtherPeer?41:42;grant.remoteInputApproved=true;auto active=std::make_shared<std::atomic_bool>(true);grant.active=active;
            grant.source.source.fill(1);grant.source.session.fill(2);grant.source.lease.fill(3);grant.source.output.fill(4);grant.source.seat="paired-headset";
            std::deque<std::vector<std::uint8_t>> toPc,toPhone;std::uint64_t phone=5000000000ULL;
            st::Session pc(grant,42,{60,15,1},7,consumer,[&](std::span<const uint8_t> b){toPhone.emplace_back(b.begin(),b.end());return true;},phone);
            test::FixtureSensor sensor(samples);PoseBand band;Labels labels;band.attach(&labels);
            pose::Client client(sensor,[&](const std::vector<std::uint8_t>& m){toPc.push_back(m);return true;},
                [&](pose::State s,pose::Reason r){const auto now=std::to_string(static_cast<int>(s))+"/"+std::to_string(static_cast<int>(r));if(told.empty() || told.back()!=now)told.push_back(now);band.status(s,r,15,60);},
                [&]{return phone;},{9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9},{5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5});
            client.setResumed(true);client.open();
            for(int ms=0;ms<8000 && !client.closed();++ms) {
                phone+=1000000ULL;if(ms==2000 && what==What::ReceiverLost)consumer.there=false;
                if(ms==4000){consumer.there=true;if(what==What::Released)*active=false;}
                sensor.feed(client,phone);client.pump();
                while(!toPc.empty()){auto m=std::move(toPc.front());toPc.pop_front();pc.receive(m,phone);}
                pc.tick(phone);
                while(!toPhone.empty()){auto m=std::move(toPhone.front());toPhone.pop_front();client.receive(m.data(),m.size(),phone);}
            }
            client.pump();poses=consumer.poses.size();after=labels.recovery;closed=client.closed();
        };
        const auto list=[](const std::vector<std::string>& v){std::string s;for(const auto& t:v)s+=(s.empty()?"":", ")+t;return s;};
        const auto said=[](pose::Recovery r){return r==pose::Recovery::NewSession?"how to get head tracking back":r==pose::Recovery::Update?"an update is needed":"nothing more";};
        for(const auto& [what,name]:{std::pair{What::ReceiverAway,"the PC's pose receiver not there for the first 4 s"},std::pair{What::ReceiverLost,"the PC's pose receiver gone from 2 s to 4 s"},
                                     std::pair{What::OtherPeer,"a permission that is not this connection's"},
                                     std::pair{What::NewGrant,"the next connection, with its own permission"},std::pair{What::Released,"the desktop session released after 4 s"}}) {
            std::vector<std::string> told;std::size_t poses=0;pose::Recovery after=pose::Recovery::None;bool closed=false;session(what,told,poses,after,closed);
            std::cout<<name<<": KRdp's states as the phone was told them: "<<list(told)<<"; "<<poses<<" poses; the channel "<<(closed?"closed":"open")<<"; the band says "<<said(after)<<"\n";
            const bool six=std::find(told.begin(),told.end(),"4/6")!=told.end();
            const bool ok=what==What::ReceiverAway || what==What::ReceiverLost?!closed && !six && std::find(told.begin(),told.end(),"3/6")!=told.end() && told.back()=="1/0" && poses>100 && after==pose::Recovery::None:
                what==What::OtherPeer?closed && told.back()=="4/3" && poses==0 && after==pose::Recovery::NewSession:
                what==What::NewGrant?!closed && poses>100:closed && told.back()=="5/0" && after==pose::Recovery::NewSession;
            if(!ok){std::cerr<<"FAIL: "<<name<<"\n";++failures;}
        }
    }
    for(const auto& [name,fault,mount]:{std::tuple{"red, KRdp told mounting 3",test::Fault::None,std::uint16_t(3)},
                                         std::tuple{"red, quaternion w first",test::Fault::WFirst,std::uint16_t(1)},
                                         std::tuple{"red, attitude turned reference to device",test::Fault::Inverse,std::uint16_t(1)}}) {
        const auto red=run(samples,fault,mount);say(name,red);
        if(red.poses>0 && red.maxError<5){std::cerr<<"FAIL: "<<name<<" matched the head path; the comparison cannot tell\n";++failures;}
    }
    if(failures){std::cerr<<failures<<" checks failed\n";return 1;}
    std::cout<<"pose loopback against KRdp: all checks passed\n";
    return 0;
}
