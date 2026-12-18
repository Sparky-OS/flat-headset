// SPDX-License-Identifier: GPL-3.0-or-later
// Row 1091: the interval asked of Core Motion, and the log lines a real try reads the rate from.
#include "../Session/Motion.hpp"
#include "../Session/RateMeter.hpp"
#include <iostream>
#include <string>
using namespace flatheadset;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::cout<<(ok?"PASS: ":"FAIL: ")<<what<<"\n";if(!ok)++failures;}
bool has(const std::string& line,const std::string& part){return line.find(part)!=std::string::npos;}
}
int main() {
    // 1. The interval asked: the Android arm's min(10000, 1000000/rate) microseconds, in seconds.
    check(motion::updateInterval(60)==0.01,"60 selected: Core Motion is asked every 10 ms (100 Hz), not every 16.7 ms");
    check(motion::updateInterval(30)==0.01,"30 selected: still 10 ms");
    check(motion::updateInterval(120)==1.0/120,"120 selected: every 8.3 ms");
    check(motion::updateInterval(0)==0.01,"no rate: 10 ms");
    // 2. Core Motion's side, read from the readings' own timestamps: 600 readings 30 ms apart (33.3 a second, what an
    // iPhone 8 Plus gave for 60 asked), each handled 1 ms after its stamp, the last one 7 ms after.
    {
        meter::Readings r(0.01);
        std::uint64_t t=5000000000ULL;
        for(int i=0;i<600;++i){r.add(t,t+(i==599?7000000ULL:1000000ULL));t+=30000000ULL;}
        const auto line=r.line("thermal nominal, low power off");
        std::cout<<"  "<<line<<"\n";
        check(has(line,"asked every 10.0 ms"),"the interval asked");
        check(has(line,"600 readings, 33.3 a second by their own timestamps"),"the rate by the readings' own timestamps");
        check(has(line,"gaps p10/p50/p90 30.0/30.0/30.0 ms"),"the gaps between readings");
        check(has(line,"the handler ran p50/p95/max 1.0/1.0/7.0 ms after the reading"),"how late the handler ran");
        check(has(line,"; thermal nominal, low power off"),"the extra facts");
    }
    // A reading whose handler ran on a slower clock than its stamp (never on the phone) adds no delay, and a reading
    // stamped at or before the last one adds no gap.
    {
        meter::Readings r(0.01);r.add(100,50);r.add(100,150);
        check(has(r.line(),"2 readings, 0.0 a second") && has(r.line(),"gaps p10/p50/p90 0.0/0.0/0.0"),"no gap from a repeated stamp");
    }
    // 3. The publisher: 300 poses 16.667 ms apart, each sent 1 ms after it was due; 200 readings replaced; 2 due times
    // without a newer reading.
    {
        meter::Poses p;std::uint64_t due=1000000000ULL;
        for(int i=0;i<300;++i){p.published(due+1000000ULL,due);due+=16666667ULL;}
        p.starved();p.starved();
        const auto line=p.line(60,200);
        std::cout<<"  "<<line<<"\n";
        check(has(line,"300 poses sent, 60.0 a second for 60 selected"),"poses a second for the rate selected");
        check(has(line,"between poses p10/p50/p90 16.7/16.7/16.7 ms"),"the time between poses");
        check(has(line,"sent p50/p95/max 1.0/1.0/1.0 ms after due"),"how late each pose went out");
        check(has(line,"200 readings replaced unsent; due without a newer reading 2 times"),"replaced and starved");
    }
    // 4. The window keeps the last 600 durations: older ones leave it.
    {
        meter::Durations d;for(int i=0;i<600;++i)d.add(100);for(int i=0;i<600;++i)d.add(1);
        check(d.count()==600 && d.max()==1 && d.percentile(50)==1,"the window holds the newest 600");
    }
    std::cout<<(failures?"rate meter: "+std::to_string(failures)+" checks failed":"rate meter: all checks passed")<<"\n";
    return failures?1:0;
}
