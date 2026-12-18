// SPDX-License-Identifier: GPL-3.0-or-later
// Row 1091: the pose client's rate with a worker that pumps the way PoseLink's does (a 2 ms wait, then the scheduler),
// never exactly on a pose's due time. The rig measured 54 poses a second where 60 were selected, the Redmi 56; with
// the publisher on its own schedule every second carries the selected rate when the sensor gives enough readings, and
// every reading when it gives fewer.
#include "../Session/Pose.hpp"
#include "MotionFixture.hpp"
#include <cstring>
#include <iostream>
using namespace flatheadset;
using namespace flatheadset::pose;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::cout<<(ok?"PASS: ":"FAIL: ")<<what<<"\n";if(!ok)++failures;}
std::uint64_t get(const std::vector<std::uint8_t>& p,std::size_t at,std::size_t n){std::uint64_t v=0;for(std::size_t i=0;i<n;++i)v|=std::uint64_t(p[at+i])<<(8*i);return v;}
void put(std::vector<std::uint8_t>& p,std::size_t at,std::uint64_t v,std::size_t n){for(std::size_t i=0;i<n;++i)p[at+i]=static_cast<std::uint8_t>(v>>(8*i));}
std::array<std::uint8_t,16> bytes16(std::uint8_t base){std::array<std::uint8_t,16> a{};for(int i=0;i<16;++i)a[i]=static_cast<std::uint8_t>(base+i);return a;}
// SELECT exactly as KRdp's Session builds it (PoseTest.cpp's selectFrom).
std::vector<std::uint8_t> selectFrom(const std::vector<std::uint8_t>& hello,std::uint32_t epoch,std::uint16_t hz) {
    std::vector<std::uint8_t> p(64);
    for(int i=0;i<16;++i)p[i]=static_cast<std::uint8_t>(0xa0+i);
    std::copy(hello.begin()+32,hello.begin()+48,p.begin()+16);
    put(p,32,1,8);put(p,40,hz,2);put(p,42,15,2);put(p,44,100,2);put(p,46,250,2);put(p,48,1,2);put(p,50,1,2);put(p,52,epoch,4);
    return encode(Type::Select,epoch,0,5,p);
}
// A sensor at a fixed rate: readings stamped k/HZ seconds after it starts, a slow turn about the vertical.
class SteadySensor : public Sensor {
public:
    explicit SteadySensor(double hz):hz_(hz){}
    Sources sources() const override {return {true,false,100,10000,1,17};}
    bool start(std::uint16_t,std::uint16_t,std::uint32_t epoch) override {running_=true;epoch_=epoch;return true;}
    void stop() override {running_=false;}
    void feed(Client& client,std::uint64_t now) {
        if(!running_)return;
        if(!origin_)origin_=now;
        for(;;) {
            const auto at=origin_+static_cast<std::uint64_t>(std::llround(next_*1e9/hz_));
            if(at>now)break;
            const double half=0.001*static_cast<double>(next_);
            Reading r;r.xyzw={0,0,static_cast<float>(std::sin(half)),static_cast<float>(std::cos(half))};r.timeNs=at;r.sourceEpoch=epoch_;
            client.offer(r);++next_;
        }
    }
    std::uint64_t offered() const {return next_;}
private:
    double hz_;bool running_=false;std::uint32_t epoch_=0;std::uint64_t origin_=0,next_=0;
};
struct Run { std::size_t poses=0,readings=0,busiestSecond=0,quietestSecond=SIZE_MAX; };
// The worker's turns: PoseLink waits 2 ms on its condition variable and the scheduler adds its own delay, so a turn
// lasts BASE plus a spread drawn here from a fixed generator (the same turns at every run, never one that divides the
// pose period exactly). The rig's own row published 1,618 poses in about 30 s for 60 selected (part 2, tracked-green).
struct Turns {
    std::uint64_t base,spread,state=12345;
    std::uint64_t next(){state=state*6364136223846793005ULL+1442695040888963407ULL;return base+(spread?(state>>33)%spread:0);}
};
// SECONDS of a selected RATE with readings from SENSOR; the worker pumps at the end of each of TURNS.
template<class SensorType,class Feed> Run run(SensorType& sensor,Feed feed,std::uint16_t rate,Turns turns,int seconds) {
    std::uint64_t now=1000000000ULL;std::vector<std::vector<std::uint8_t>> sent;
    Client c(sensor,[&](const std::vector<std::uint8_t>& m){sent.push_back(m);return true;},[](State,Reason){},[&]{return now;},bytes16(0x10),bytes16(0x40));
    c.open();c.setResumed(true);
    auto select=selectFrom(sent.at(0),7,rate);c.receive(select.data(),select.size(),now);c.pump();
    const auto from=sent.size();const auto start=now;
    std::vector<std::size_t> perSecond(static_cast<std::size_t>(seconds),0);
    while(now-start<static_cast<std::uint64_t>(seconds)*1000000000ULL) {
        now+=turns.next();feed(sensor,c,now);const auto before=sent.size();c.pump();
        for(auto i=before;i<sent.size();++i)if(get(sent[i],6,2)==3){const auto second=static_cast<std::size_t>((now-start)/1000000000ULL);if(second<perSecond.size())++perSecond[second];}
    }
    Run r;
    for(auto i=from;i<sent.size();++i)if(get(sent[i],6,2)==3)++r.poses;
    for(auto n:perSecond){r.busiestSecond=std::max(r.busiestSecond,n);r.quietestSecond=std::min(r.quietestSecond,n);}
    return r;
}
}
int main(int argc,char** argv) {
    if(argc!=2){std::cerr<<"usage: pose-rate-test head-motion.rec\n";return 2;}
    const Turns pump{2000000,1000000}; // PoseLink's 2 ms wait, then up to 1 ms of scheduling.
    // 1. Readings at 100 a second (the recorded head motion, as Core Motion gives them at 0.01 s), 60 selected.
    {
        test::FixtureSensor sensor(test::readMotion(argv[1]));
        const auto r=run(sensor,[](test::FixtureSensor& s,Client& c,std::uint64_t now){s.feed(c,now);},60,pump,10);
        check(r.poses>=595 && r.poses<=601,"100 readings a second, 60 selected, a pump every 2 to 3 ms: "+std::to_string(r.poses)+" poses in 10 s (595 to 601)");
        check(r.busiestSecond<=61,"no second carries more than the selected 60 ("+std::to_string(r.busiestSecond)+" at most)");
        check(r.quietestSecond>=59,"every second carries at least 59 ("+std::to_string(r.quietestSecond)+" at least)");
    }
    // 2. Readings at exactly the selected rate: every reading becomes a pose.
    {
        SteadySensor sensor(60);
        const auto r=run(sensor,[](SteadySensor& s,Client& c,std::uint64_t now){s.feed(c,now);},60,pump,10);
        check(r.poses+2>=sensor.offered() && r.poses>=595,"60 readings a second, 60 selected: "+std::to_string(r.poses)+" poses of "+std::to_string(sensor.offered())+" readings (595 at least)");
    }
    // 3. Fewer readings than the rate (the iPhone 8 Plus gave 33.5 a second for 60): the sensor bounds the poses, and
    // the publisher loses none of them.
    {
        SteadySensor sensor(100.0/3);
        const auto r=run(sensor,[](SteadySensor& s,Client& c,std::uint64_t now){s.feed(c,now);},60,pump,10);
        check(r.poses+2>=sensor.offered() && r.poses<=sensor.offered(),"33.3 readings a second, 60 selected: "+std::to_string(r.poses)+" poses of "+std::to_string(sensor.offered())+" readings: the sensor is the limit");
    }
    // 4. A late worker (a pump every 7 to 9 ms): the schedule never sends more than the selected rate.
    {
        test::FixtureSensor sensor(test::readMotion(argv[1]));
        const auto r=run(sensor,[](test::FixtureSensor& s,Client& c,std::uint64_t now){s.feed(c,now);},60,Turns{7000000,2000000},10);
        check(r.busiestSecond<=61,"a pump every 7 to 9 ms: no second above 60 ("+std::to_string(r.busiestSecond)+" at most, "+std::to_string(r.poses)+" in 10 s)");
    }
    std::cout<<(failures?"pose rate: "+std::to_string(failures)+" checks failed":"pose rate: all checks passed")<<"\n";
    return failures?1:0;
}
