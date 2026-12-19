// SPDX-License-Identifier: GPL-3.0-or-later
// Round 9, settled point 1 of continuation 9: the press-or-hold rule (Sources/VolumeKeys.hpp: gap() over a RepeatTiming)
// on a table of plausible iOS repeat timings, first-repeat delays 0.3, 0.5, 0.75 and 1.0 s and cadences 0.1, 0.2 and
// 0.3 s (Apple documents neither; the try measures them), for four walks: two clicks 0.3 s apart, three clicks 0.3 s
// apart, a hold of 2 s, and the same hold with its repeats 20 ms early and late in turn (so an interval is up to 40 ms
// off, within the 50 ms tolerance). Each reading is compared with a prediction
// made apart from the code: a click is told from iOS's repeat when its interval lies outside the repeat's window (the
// measured value, within RepeatTolerance); a hold is always told, its steps coming at iOS's own times. The table shows for
// which timings clicks and holds can be told apart. Its last row is today's unmeasured rule (any step within 0.75 s is
// the repeat) on the same walks: there the clicks read as a hold, the departure the phone's numbers end.
#include "../Sources/VolumeKeys.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
using namespace flatheadset;
using namespace flatheadset::osd;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());if(!ok)++failures;}
struct Null : Screen {
    void show(const View&) override {}
    void recenter() override {}
    double brightness() override {return 0.5;}
    void setBrightness(double) override {}
    void log(const std::string&) override {}
};
struct Reading { int presses=0,holds=0; };
// The volume rises one step (1/16) from 0 at each time of STEPS (seconds from 10), the app's timer running at 30 Hz
// meanwhile and for 2 s after; at the top a step changes nothing, so nothing is observed (iOS). The presses and holds the
// rule told are counted from its log's own lines for them.
Reading walk(const RepeatTiming& timing,const std::vector<double>& steps) {
    Null screen;Menu menu;menu.attach(&screen);Reading r;
    VolumeKeys keys(menu,[&r](const std::string& line){
        if(line=="volume: a press of up")++r.presses;
        if(line=="volume: a hold of up")++r.holds;
    },timing);
    double now=10,volume=0;keys.start(volume,now);
    auto runTo=[&](double t){while(now+1.0/30<=t){now+=1.0/30;keys.tick(now);}now=t;keys.tick(now);};
    for(const double at:steps){runTo(10+at);if(volume>=1-1e-9)continue;volume+=1.0/16;keys.changed(volume,now);}
    runTo(now+2);
    return r;
}
std::vector<double> clicks(int n,double apart){std::vector<double> v;for(int i=0;i<n;++i)v.push_back(i*apart);return v;}
// A hold of LENGTH seconds: the first step, iOS's first repeat DELAY later, then one every CADENCE; each repeat moved by
// JITTER seconds, alternately early and late.
std::vector<double> hold(double delay,double cadence,double length,double jitter) {
    std::vector<double> v{0};
    int i=0;for(double t=delay;t<=length+1e-9;t+=cadence,++i)v.push_back(t+(i%2?jitter:-jitter));
    return v;
}
std::string reading(const Reading& r) {
    if(r.holds==0)return std::to_string(r.presses)+(r.presses==1?" press":" presses");
    return std::to_string(r.holds)+(r.holds==1?" hold":" holds")+(r.presses?" and "+std::to_string(r.presses)+(r.presses==1?" press":" presses"):"");
}
std::string cell(bool told,const Reading& r){return std::string(told?"told: ":"cannot be told: ")+reading(r);}
}
int main() {
    const std::vector<double> delays{0.3,0.5,0.75,1.0},cadences{0.1,0.2,0.3};
    const double apart=0.3,jitter=0.02;
    std::printf("first repeat | cadence | two clicks %.1f s apart | three clicks %.1f s apart | a hold of 2 s | the hold, repeats %d ms off\n",apart,apart,static_cast<int>(jitter*1000));
    int toldClicks=0,cells=0;
    for(const double d:delays)for(const double c:cadences) {
        const auto timing=RepeatTiming::measured(d,c,RepeatTolerance);
        // The prediction, apart from the code: the clicks' interval outside [d - tolerance, d + tolerance].
        const bool clicksTold=apart<d-RepeatTolerance || apart>d+RepeatTolerance;
        const Reading two=walk(timing,clicks(2,apart)),three=walk(timing,clicks(3,apart)),held=walk(timing,hold(d,c,2.0,0)),shaky=walk(timing,hold(d,c,2.0,jitter));
        const bool twoRight=two.presses==2 && two.holds==0,threeRight=three.presses==3 && three.holds==0;
        const bool heldRight=held.holds==1 && held.presses==0,shakyRight=shaky.holds==1 && shaky.presses==0;
        std::printf("%.2f s | %.2f s | %s | %s | %s | %s\n",d,c,cell(twoRight,two).c_str(),cell(threeRight,three).c_str(),cell(heldRight,held).c_str(),cell(shakyRight,shaky).c_str());
        char at[64];std::snprintf(at,sizeof(at),"first repeat %.2f s, cadence %.2f s",d,c);
        check(twoRight==clicksTold && threeRight==clicksTold,std::string(at)+": the clicks are told apart exactly when the prediction says ("+(clicksTold?"yes":"no")+")");
        check(heldRight && shakyRight,std::string(at)+": the hold is one hold, its repeats exact or 20 ms off");
        toldClicks+=clicksTold;++cells;
    }
    const Reading two=walk(VolumeRepeat,clicks(2,apart)),three=walk(VolumeRepeat,clicks(3,apart)),held=walk(VolumeRepeat,hold(0.5,0.1,2.0,0));
    std::printf("today, unmeasured (any step within %.2f s) | - | %s | %s | %s (a hold whose repeat comes at 0.5 s, then every 0.1 s) | -\n",VolumeRepeatSeconds,
        cell(two.presses==2 && two.holds==0,two).c_str(),cell(three.presses==3 && three.holds==0,three).c_str(),cell(held.holds==1 && held.presses==0,held).c_str());
    check(two.holds==1 && two.presses==0,"today's rule reads two clicks 0.3 s apart as a hold (the departure, until the phone's numbers are in)");
    check(held.holds==1 && held.presses==0,"today's rule reads the hold as a hold");
    std::printf("clicks 0.3 s apart told from a hold in %d of %d timings; a hold told in all\n",toldClicks,cells);
    std::printf("%s\n",failures?(std::to_string(failures)+" checks failed").c_str():"volume timing: all checks passed");
    return failures?1:0;
}
