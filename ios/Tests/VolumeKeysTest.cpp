// SPDX-License-Identifier: GPL-3.0-or-later
// The volume buttons as the menu's two keys, read from the observed output volume (Sources/VolumeKeys.hpp, row 762i,
// continuation 8): a stream of volume values and times in, presses, holds and the key that cannot be seen out, through the
// menu the app runs. A held button is stood in for by repeated steps (Apple does not document iOS's repeat; the times
// used here are the test's own). The header is new in continuation 8, so 9fe392d8 cannot build this test; its red by
// behaviour on 9fe392d8 is the rig's volume row, and each rule is cut out of the new code in turn.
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
struct Fake : Screen {
    std::vector<View> shown;int recenters=0;double screen=0.5;std::vector<double> set;std::vector<std::string> lines;
    void show(const View& v) override {shown.push_back(v);}
    void recenter() override {++recenters;}
    double brightness() override {return screen;}
    void setBrightness(double v) override {screen=v;set.push_back(v);}
    void log(const std::string& line) override {lines.push_back(line);}
};
constexpr double Step=1.0/16;
// The app's frames: tick every 1/60 s up to T.
void run(VolumeKeys& v,double& now,double t){while(now+1.0/60<=t){now+=1.0/60;v.tick(now);}now=t;v.tick(now);}
// One press: one step, then nothing.
void press(VolumeKeys& v,double& now,double& volume,int direction){volume+=direction*Step;v.changed(volume,now);run(v,now,now+1.2);}
// A held button: the first step, iOS's repeat FIRST later, then every REPEAT, STEPS steps in all.
void hold(VolumeKeys& v,double& now,double& volume,int direction,int steps=4,double first=0.5,double repeat=0.1) {
    for(int i=0;i<steps;++i){if(i)run(v,now,now+(i==1?first:repeat));volume+=direction*Step;v.changed(volume,now);}
    run(v,now,now+1.2);
}
bool has(const std::vector<std::string>& lines,const std::string& part){for(const auto& l:lines)if(l.find(part)!=std::string::npos)return true;return false;}
}
int main() {
    // 1. A press: one step up; the menu opens VolumeRepeatSeconds later, when no repeat came.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=10,volume=0.5;v.start(volume,now);
        volume+=Step;v.changed(volume,now);run(v,now,now+VolumeRepeatSeconds-0.05);
        check(!m.open(),"one step up: not told before "+std::to_string(VolumeRepeatSeconds)+" s (a repeat may still come)");
        run(v,now,now+0.1);
        check(m.open() && m.view().marked==Entry::Recenter,"one step up and no repeat: a press, the menu opens");
        check(has(log,"volume: step up to 0.5625") && has(log,"volume: a press of up"),"the log has the step and the press");
        // 2. A second press after the first was told, more than VolumeRepeatSeconds later: a second press (the mark moves).
        press(v,now,volume,-1);
        check(m.view().marked==Entry::Brightness,"volume down pressed: the mark moves down");
        check(has(log,"after "),"the log has the interval between two observed steps");
    }
    // 3. A held button whose repeat comes at 0.5 s: a hold at the repeat; its further steps do nothing.
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);
        check(m.view().page==Page::Main,"opened");
        hold(v,now,volume,1,5,0.5,0.1);
        check(s.recenters==1 && !m.open(),"volume up held on recenter: recenter goes once and the menu closes");
        check(std::fabs(volume-(0.5+6*Step))<1e-9,"the phone's volume moved with each of the six steps (iOS's rule)");
    }
    // 4. The hold acts HoldSeconds after the first step when the repeat comes sooner; not before.
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1); // Brightness marked.
        const double first=now;volume+=Step;v.changed(volume,now);run(v,now,now+0.3);volume+=Step;v.changed(volume,now);
        run(v,now,first+HoldSeconds-0.05);
        check(m.view().page==Page::Main,"repeat at 0.3 s: no hold before "+std::to_string(HoldSeconds)+" s");
        run(v,now,first+HoldSeconds+0.02);
        check(m.view().page==Page::Brightness && std::fabs(m.view().brightness-0.5)<1e-9,"the hold acts at "+std::to_string(HoldSeconds)+" s: the brightness page, at the screen's 50%");
        run(v,now,now+1.5);
        check(s.set.empty(),"the touch's steps after the hold did not move the brightness");
        // 5. On the brightness page: single presses step it; a hold of down goes back; a hold of down closes.
        press(v,now,volume,1);press(v,now,volume,1);press(v,now,volume,-1);
        check(s.set.size()==3 && std::fabs(s.set[0]-0.6)<1e-9 && std::fabs(s.set[1]-0.7)<1e-9 && std::fabs(s.set[2]-0.6)<1e-9,"presses step the brightness 0.6, 0.7, 0.6");
        hold(v,now,volume,-1);
        check(m.view().page==Page::Main && m.view().marked==Entry::Brightness,"a hold of down goes back to the main page");
        hold(v,now,volume,-1);
        check(!m.open(),"a hold of down closes the menu");
    }
    // 6. A repeat later than HoldSeconds (and within VolumeRepeatSeconds): the hold acts at the repeat.
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        volume-=Step;v.changed(volume,now);run(v,now,now+0.65);
        check(!m.open(),"no repeat yet at 0.65 s: nothing told");
        volume-=Step;v.changed(volume,now);
        check(m.open(),"the repeat at 0.65 s: the hold acts at once (a hold of down opens the closed menu)");
    }
    // 7. Two presses closer than VolumeRepeatSeconds read as one held button (the constant's trade-off, to try).
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);
        volume+=Step;v.changed(volume,now);run(v,now,now+0.4);volume+=Step;v.changed(volume,now);run(v,now,now+1.5);
        check(s.recenters==1,"two presses of up 0.4 s apart on the main page: read as a hold (recenter)");
    }
    // 8. A step the other way ends the touch: the first is told as a press at once.
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);
        volume+=Step;v.changed(volume,now);run(v,now,now+0.2);volume-=Step;v.changed(volume,now);
        check(m.view().marked==Entry::Brightness,"up then down 0.2 s later: the up is a press at once (the mark goes round to brightness)");
        run(v,now,now+1.0);
        check(m.view().marked==Entry::Recenter,"and the down is a press after its wait");
    }
    // 9. The key that cannot be seen. Before any step is seen only the very end counts; then two steps of room are needed.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=1.0;v.start(volume,now);
        check(v.notice()==Notice::UpNotSeen && m.view().notice==Notice::UpNotSeen,"at the top: volume up is not seen");
        press(v,now,volume,-1);
        check(m.open() && m.view().notice==Notice::UpNotSeen,"down opens the menu; one step below the top up is still not seen (a hold needs two)");
        check(s.shown.back().notice==Notice::UpNotSeen && describe(m.view()).find("notice: volume up not seen")!=std::string::npos,"the open menu shows the notice");
        press(v,now,volume,-1);
        check(v.notice()==Notice::None,"two steps below the top: both are seen");
        hold(v,now,volume,1,2,0.5);
        check(m.view().page==Page::Brightness && v.notice()==Notice::UpNotSeen,"a hold of up seen with its two steps (brightness was marked: its page); at the top again, the notice is back");
        check(has(log,"volume: up is not seen near the top of the volume") && has(log,"volume: both buttons are seen"),"the log says each change of the notice");
        Fake d;Menu md;md.attach(&d);VolumeKeys vd(md,nullptr);double t=0,vol=0.0;vd.start(vol,t);
        check(vd.notice()==Notice::DownNotSeen,"at the bottom: volume down is not seen");
        Fake u;Menu mu;mu.attach(&u);VolumeKeys vu(mu,nullptr);t=0;vol=1.0-Step;vu.start(vol,t);
        check(vu.notice()==Notice::None,"one step below the top before any step is seen: the step is unknown, nothing said");
    }
    // 10. An observation with no change is logged and is no key; a restart drops a touch cut by the app's absence.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=0.5;v.start(volume,now);
        v.changed(volume,now+0.1);run(v,now,now+1.5);
        check(!m.open() && has(log,"no change"),"an observation with no change: logged, no key");
        volume+=Step;v.changed(volume,now);v.start(volume,now+0.1);run(v,now,now+1.5);
        check(!m.open(),"observation started again during a touch: the touch is dropped");
    }
    // 11. A touch being read keeps the menu open: a press at 4.6 s is told after the five seconds and still lands.
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);const double opened=now-1.2+VolumeRepeatSeconds;
        run(v,now,opened+4.6-0.01);volume-=Step;v.changed(volume,now);run(v,now,opened+5.2);
        check(m.open(),"a step 4.6 s after the menu opened: the menu waits for it");
        run(v,now,now+0.5);
        check(m.open() && m.view().marked==Entry::Brightness,"its press moved the mark");
        run(v,now,now+6);
        check(!m.open(),"then five seconds with no key close it");
    }
    std::printf("%s\n",failures?(std::to_string(failures)+" checks failed").c_str():"volume keys: all checks passed");
    return failures?1:0;
}
