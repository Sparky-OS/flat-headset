// SPDX-License-Identifier: GPL-3.0-or-later
// The iPhone's pose client against KRdp's own tracking session (src/stereotracking of the KRdp source given at build
// time), message for message and with no RDP in between: HELLO, SELECT, eight clock exchanges, poses, recenter, pause.
// The computer's clock runs 3 s ahead of the phone's. KRdp's canonical head orientation (look -Z, up +Y) is compared with
// the head path the motion file was made from. Red controls: KRdp told mounting 3, quaternions sent w first, and the
// attitude turned the other way; each must miss the path.
#include "../Session/Pose.hpp"
#include "MotionFixture.hpp"
#include "stereotracking/Session.h"
#include <cstdlib>
#include <deque>
#include <iostream>
using namespace flatheadset;
namespace st=KRdp::StereoTracking;
namespace {
struct Consumer : KRdp::StereoPoseConsumer {
    std::vector<KRdp::StereoPose> poses;unsigned registered=0,invalidated=0;
    bool registerSource(const KRdp::TrackingSource&) noexcept override {++registered;return true;}
    void submitPose(const KRdp::StereoPose& p) noexcept override {poses.push_back(p);}
    void invalidateSource(const KRdp::TrackingSource&,KRdp::TrackingReason) noexcept override {++invalidated;}
    void unregisterSource(const KRdp::TrackingSource&) noexcept override {}
};
struct Result { std::size_t poses=0,posesAfterRestart=0; double maxError=0; std::uint64_t maxOrigin=0; bool sawStale=false,sawActiveAfterPause=false,sawRecenterPrompt=false,timeMapped=true; unsigned starts=0; };
Result run(const std::vector<test::MotionSample>& samples,test::Fault fault,std::uint16_t krdpMount) {
    const std::uint64_t offset=3000000000ULL;
    std::uint64_t phone=5000000000ULL;
    std::deque<std::vector<std::uint8_t>> toPc,toPhone;
    Consumer consumer;
    KRdp::TrackingGrant grant;grant.peerToken=42;grant.remoteInputApproved=true;grant.active=std::make_shared<std::atomic_bool>(true);
    grant.source.source.fill(1);grant.source.session.fill(2);grant.source.lease.fill(3);grant.source.output.fill(4);grant.source.seat="paired-headset";
    st::Session pc(grant,42,{60,15,krdpMount},7,consumer,[&](std::span<const uint8_t> b){toPhone.emplace_back(b.begin(),b.end());return true;},phone+offset);
    test::FixtureSensor sensor(samples,fault);
    Result result;bool paused=false;
    pose::Client client(sensor,[&](const std::vector<std::uint8_t>& m){toPc.push_back(m);return true;},
        [&](pose::State s,pose::Reason r){
            if(pose::statusText(s,r)==pose::StatusText::Stale)result.sawStale=true;
            if(paused && result.sawStale && s==pose::State::Active)result.sawActiveAfterPause=true;
            // A restarted sensor has a new source epoch: KRdp asks for a recenter (SensorRestarted), as on Android.
            if(paused && r==pose::Reason::SensorRestarted && pose::statusText(s,r)==pose::StatusText::Recenter)result.sawRecenterPrompt=true;
        },[&]{return phone;},{9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9},{5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5});
    client.setResumed(true);client.open();
    for(int ms=0;ms<12000 && !client.closed() && !pc.closed();++ms) {
        phone+=1000000ULL;
        if(ms==6000)client.requestRecenter();
        if(ms==9000){client.setResumed(false);paused=true;}
        if(ms==9500)client.setResumed(true);
        if(ms==9800)client.requestRecenter(); // The person, told "Face forward and recenter", taps the band.
        sensor.feed(client,phone);client.pump();
        while(!toPc.empty()){auto m=std::move(toPc.front());toPc.pop_front();pc.receive(m,phone+offset);}
        pc.tick(phone+offset);
        while(!toPhone.empty()){auto m=std::move(toPhone.front());toPhone.pop_front();client.receive(m.data(),m.size(),phone);}
    }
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
