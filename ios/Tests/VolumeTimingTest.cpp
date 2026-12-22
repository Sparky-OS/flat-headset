// SPDX-License-Identifier: GPL-3.0-or-later
// Round 10 (row 762i, continuation 10; REVIEW-c9 point 1, finding 6 of the second reading): the press-or-hold rule
// (Sources/VolumeKeys.hpp: gap() over VolumeRepeat) on walks a person makes and on the touches of Daniel's own try of
// 2026-12-19. Each row's prediction is what the person did (a click is a press, a hold is a hold), written from his
// phone's numbers and not from the code's rule. Since continuation 16 two clicks his first repeat apart are two clicks: a
// hold is known by its third step. Round 9's table walked
// hypothetical delays and predicted with gap()'s own inequality, so it could only show the code follows itself; it is
// replaced, not extended, for that reason.
// His phone (read from his log in round 10 of the lane): first repeat 352, 362 and 373 ms; then
// steps logged 17 to 99 ms apart, with a change of two steps inside some of those gaps; his own presses in the try came
// 0.87 s apart and slower. Clicks within 0.11 s (his cadence with RepeatTolerance) read as a hold: said in the header line.
#include "../Sources/VolumeKeys.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>
using namespace flatheadset;
using namespace flatheadset::osd;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());if(!ok)++failures;}
struct Null : Screen {
    void show(const View&) override {}
    Recenter recenter() override {return {};}
    void goBack() override {}
    double brightness() override {return 0.5;}
    void setBrightness(double) override {}
    void log(const std::string&) override {}
};
struct Reading { int presses=0,holds=0; };
// A walk: the volume read FROM at 10 s, then each (seconds after 10, volume) observed, the app's timer running at 30 Hz
// meanwhile and for 2 s after. The presses and holds the rule told are counted from its log's own lines.
Reading walk(const RepeatTiming& timing,double from,const std::vector<std::pair<double,double>>& changes) {
    Null screen;Menu menu;menu.attach(&screen);Reading r;
    VolumeKeys keys(menu,[&r](const std::string& line){
        if(line=="volume: a press of up" || line=="volume: a press of down")++r.presses;
        if(line=="volume: a hold of up" || line=="volume: a hold of down")++r.holds;
    },timing);
    double now=10;keys.start(from,now);
    auto runTo=[&](double t){while(now+1.0/30<=t){now+=1.0/30;keys.tick(now);}now=t;keys.tick(now);};
    for(const auto& [at,volume]:changes){runTo(10+at);keys.changed(volume,now);}
    runTo(now+2);
    return r;
}
// Steps of one twentieth (his phone's) from FROM in direction DIR at each time of TIMES, stopping at the ends.
std::vector<std::pair<double,double>> steps(double from,int dir,const std::vector<double>& times) {
    std::vector<std::pair<double,double>> v;double volume=from;
    for(const double t:times){const double next=std::round((volume+dir*0.05)*20)/20;if(next<-1e-9 || next>1+1e-9)break;volume=next;v.emplace_back(t,volume);}
    return v;
}
// A hold of LENGTH seconds beginning at BEGIN, with his phone's numbers: the first step, the first repeat
// MeasuredRepeatDelay later, then one every MeasuredRepeatCadence.
std::vector<double> holdTimes(double begin,double length) {
    std::vector<double> v{begin};
    for(double t=MeasuredRepeatDelay;t<=length+1e-9;t+=MeasuredRepeatCadence)v.push_back(begin+t);
    return v;
}
std::vector<double> clickTimes(int n,double apart){std::vector<double> v;for(int i=0;i<n;++i)v.push_back(i*apart);return v;}
std::vector<double> join(std::vector<double> a,const std::vector<double>& b){a.insert(a.end(),b.begin(),b.end());return a;}
std::string reading(const Reading& r) {
    std::string s;
    if(r.presses)s=std::to_string(r.presses)+(r.presses==1?" press":" presses");
    if(r.holds)s+=(s.empty()?"":" and ")+std::to_string(r.holds)+(r.holds==1?" hold":" holds");
    return s.empty()?"nothing":s;
}
struct Row { std::string walk; double from; std::vector<std::pair<double,double>> changes; Reading predicted; std::string why; };
}
int main() {
    std::printf("Press or hold on his phone's numbers: first repeat %.0f ms, then every %.0f ms; a step %.0f to %.0f ms after the first is the repeat;"
                " a third step within %.2f s of it tells the hold; clicks within %.2f s (steps delivered together) read as a hold\n",MeasuredRepeatDelay*1000,MeasuredRepeatCadence*1000,
                VolumeRepeat.firstEarliest*1000,VolumeRepeat.firstLatest*1000,VolumeRepeat.nextLatest,VolumeRepeat.together);
    std::vector<Row> rows{
        {"one click",0.5,steps(0.5,1,{0}),{1,0},"a click"},
        {"two clicks 0.10 s apart (quicker than a person presses twice)",0.5,steps(0.5,1,clickTimes(2,0.10)),{0,1},"the same as iOS delivering two steps together: cannot be told, a hold"},
        {"two clicks 0.25 s apart (a quick person)",0.5,steps(0.5,1,clickTimes(2,0.25)),{2,0},"two clicks"},
        {"two clicks 0.30 s apart",0.5,steps(0.5,1,clickTimes(2,0.30)),{2,0},"two clicks"},
        {"two clicks 0.362 s apart (his first repeat)",0.5,steps(0.5,1,clickTimes(2,0.362)),{2,0},"no third step at the cadence: two clicks (continuation 16)"},
        {"two clicks 0.33 s apart",0.5,steps(0.5,1,clickTimes(2,0.33)),{2,0},"two clicks"},
        {"four clicks 0.40 s apart",0.3,steps(0.3,1,clickTimes(4,0.40)),{4,0},"four clicks"},
        {"two clicks 0.45 s apart",0.5,steps(0.5,1,clickTimes(2,0.45)),{2,0},"two clicks"},
        {"three clicks 0.50 s apart",0.3,steps(0.3,1,clickTimes(3,0.50)),{3,0},"three clicks"},
        {"two clicks 0.87 s apart (his own pace in the try)",0.5,steps(0.5,-1,clickTimes(2,0.871)),{2,0},"two clicks"},
        {"a hold of 1 s",0.2,steps(0.2,1,holdTimes(0,1.0)),{0,1},"a hold"},
        {"a hold let go just before its first repeat (one step)",0.5,steps(0.5,1,{0}),{1,0},"iOS gave one step: a press"},
        {"a click, then a hold from 0.25 s",0.1,steps(0.1,1,join({0},holdTimes(0.25,0.8))),{1,1},"a click, then a hold"},
        {"a click, then a hold from 0.50 s",0.1,steps(0.1,1,join({0},holdTimes(0.50,0.8))),{1,1},"a click, then a hold"},
        {"a click, then a hold from 1.0 s",0.1,steps(0.1,1,join({0},holdTimes(1.0,0.8))),{1,1},"a click, then a hold"},
        // Continuation 14, settled point 3: a repeat delivered later than any of his (99 ms) is still the hold's.
        {"a hold with one gap of 130 ms",0.2,steps(0.2,1,{0,0.362,0.424,0.486,0.616,0.678}),{0,1},"a hold, one repeat late"},
        // Continuation 15, settled point 3: the bound is 0.15 s (round 14's 0.2 s read three quick clicks as a hold); a row each side.
        {"a hold with one gap of 145 ms",0.2,steps(0.2,1,{0,0.362,0.424,0.486,0.631,0.693}),{0,1},"a hold, one repeat late"},
        {"a hold with one gap of 155 ms",0.2,steps(0.2,1,{0,0.362,0.424,0.486,0.641,0.703}),{0,2},"later than the bound: the hold is split in two (its cost)"},
        {"a hold with one gap of 190 ms",0.2,steps(0.2,1,{0,0.362,0.424,0.486,0.676,0.738}),{0,2},"later than the bound: the hold is split in two (its cost)"},
        // Continuation 15, settled point 4: a click, then a hold at the distance of the first repeat.
        {"a click, then a hold from 0.36 s",0.1,steps(0.1,1,join({0},holdTimes(0.36,0.8))),{1,1},"a click, then a hold"},
        {"three clicks 0.36 s apart",0.3,steps(0.3,1,clickTimes(3,0.36)),{3,0},"three clicks (continuation 16)"},
        {"three clicks 0.36 and 0.20 s apart",0.3,steps(0.3,1,{0,0.36,0.56}),{3,0},"the third is sooner than a first repeat: three clicks"},
        // His touches, as his log has them (iphone-build13-flat-headset.log; times from the first step). A change of two
        // steps is logged without its time; it is placed halfway between the steps around it.
        {"his hold of down, 21:38:33 (352 ms, two steps together four times)",1.0,{{0,0.95},{0.352,0.90},{0.3935,0.80},{0.435,0.75},{0.468,0.70},{0.518,0.65},{0.560,0.55},
            {0.602,0.50},{0.635,0.45},{0.702,0.40},{0.7425,0.30},{0.783,0.25},{0.800,0.20},{0.869,0.15},{0.9095,0.05},{0.950,0.00}},{0,1},"he held down"},
        {"his hold of up, 21:38:42 (from 0.15; two steps 3 ms apart, two steps together three times)",0.15,{{0,0.20},{0.003,0.25},{0.066,0.30},{0.1085,0.40},{0.151,0.45},
            {0.173,0.50},{0.237,0.55},{0.2695,0.65},{0.302,0.70},{0.356,0.75},{0.389,0.80},{0.4315,0.90},{0.474,0.95},{0.573,1.00}},{0,1},"he held up"},
        {"his two steps of down, 21:41:10 (373 ms)",1.0,{{0,0.95},{0.373,0.90}},{2,0},"two steps with room to go on and no third: two presses (continuation 16; a hold until then)"},
        {"his hold of up, 21:41:12 (362 ms)",0.90,{{0,0.95},{0.362,1.00}},{0,1},"two steps, the second at the top, where no third can come: a hold"},
        {"his two presses of up, 21:38:26, 736 ms apart",0.70,{{0,0.75},{0.736,0.80}},{2,0},"two presses (the 0.75 s rule took them for a hold)"},
    };
    std::printf("walk | predicted (why) | told under his numbers | told under round 8's 0.75 s\n");
    const auto standIn=RepeatTiming::upTo(StandInRepeatSeconds);
    for(const auto& row:rows) {
        const Reading got=walk(VolumeRepeat,row.from,row.changes),old=walk(standIn,row.from,row.changes);
        std::printf("%s | %s (%s) | %s | %s\n",row.walk.c_str(),reading(row.predicted).c_str(),row.why.c_str(),reading(got).c_str(),reading(old).c_str());
        check(got.presses==row.predicted.presses && got.holds==row.predicted.holds,row.walk+": "+reading(got)+", as predicted");
    }
    // The stand-in's departure, kept visible: under 0.75 s two clicks 0.45 s apart were one hold.
    const Reading old=walk(standIn,0.5,steps(0.5,1,clickTimes(2,0.45)));
    check(old.holds==1 && old.presses==0,"round 8's 0.75 s read two clicks 0.45 s apart as one hold (the departure his numbers end)");
    check(VolumeRepeat.firstLatest<0.75,"his first repeat comes sooner than 0.75 s (the second reading's finding 5 does not arise)");
    std::printf("%s\n",failures?(std::to_string(failures)+" checks failed").c_str():"volume timing: all checks passed");
    return failures?1:0;
}
