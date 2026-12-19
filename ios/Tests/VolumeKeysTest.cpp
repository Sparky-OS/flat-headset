// SPDX-License-Identifier: GPL-3.0-or-later
// The volume buttons as the menu's two keys, read from the observed output volume (Sources/VolumeKeys.hpp, row 762i,
// continuation 8): a stream of volume values and times in, presses, holds and the key that cannot be seen out, through the
// menu the app runs. A held button is stood in for by repeated steps (Apple does not document iOS's repeat; the times
// used here are the test's own). The header is new in continuation 8, so 9fe392d8 cannot build this test; its red by
// behaviour on 9fe392d8 is the rig's volume row, and each rule is cut out of the new code in turn. Round 9's cases (12 to
// 18) are red on 02818788 by behaviour, built there through Tests/c9-old-shim.hpp of the lane's evidence (the old classes
// under this round's calls; a timing the old rule cannot take is dropped).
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
    // 1. A press: one step up; the menu opens VolumeRepeatSeconds (and the delivery margin) later, when no repeat came.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=10,volume=0.5;v.start(volume,now);
        volume+=Step;v.changed(volume,now);run(v,now,now+VolumeRepeatSeconds-0.05);
        check(!m.open(),"one step up: not told before "+std::to_string(VolumeRepeatSeconds)+" s (a repeat may still come)");
        run(v,now,now+0.05+DeliveryMargin+0.02);
        check(m.open() && m.view().marked==Entry::Recenter,"one step up and no repeat: a press, the menu opens");
        check(has(log,"volume: step up, the first since the volume was read (to 0.5625, at ") && has(log,"volume: a press of up"),"the log has the step and the press");
        // 2. A second press after the first was told, more than VolumeRepeatSeconds later: a second press (the mark moves).
        press(v,now,volume,-1);
        check(m.view().marked==Entry::Brightness,"volume down pressed: the mark moves down");
        check(has(log,"volume: step down, ") && has(log," ms after the last (to 0.5000, at "),"the log has the interval since the step before");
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
    // 7. Today's unmeasured rule (VolumeRepeat, any step within 0.75 s is the repeat): two presses closer than that read
    // as one held button. The departure from "single presses" that the phone's numbers end (case 12).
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
        check(m.open() && m.view().notice==Notice::UpHoldNotSeen,"down opens the menu; one step below the top a press of up is seen, a hold is not (it needs two steps)");
        check(s.shown.back().notice==Notice::UpHoldNotSeen && describe(m.view()).find("notice: a hold of volume up not seen")!=std::string::npos,"the open menu shows the notice");
        press(v,now,volume,-1);
        check(v.notice()==Notice::None,"two steps below the top: both are seen");
        hold(v,now,volume,1,2,0.5);
        check(m.view().page==Page::Brightness && v.notice()==Notice::UpNotSeen,"a hold of up seen with its two steps (brightness was marked: its page); at the top again, the notice is back");
        check(has(log,"volume: up is not seen at the top of the volume") && has(log,"volume: a hold of up is not seen near the top of the volume, only a press")
              && has(log,"volume: both buttons are seen"),"the log says each change of the notice");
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
    // 12. Round 9, settled point 1: with the phone's measured repeat (a stand-in here: first repeat 0.5 s, then every
    // 0.1 s), clicks are clicks and a hold is a hold.
    {
        const auto timing=RepeatTiming::measured(0.5,0.1,RepeatTolerance);
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);},timing);
        double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);
        volume+=Step;v.changed(volume,now);run(v,now,now+0.3);volume+=Step;v.changed(volume,now);run(v,now,now+1.5);
        check(s.recenters==0 && m.view().marked==Entry::Recenter,"two clicks of up 0.3 s apart: two presses (the mark goes up twice, round to recenter), no recenter");
        check(has(log,"volume: up again 300 ms after the step before, sooner than iOS repeats: a click"),"the log says the second step was a click");
        hold(v,now,volume,1,6,0.5,0.1);
        check(s.recenters==1 && !m.open(),"a hold of up (repeat at 0.5 s, then every 0.1 s): one hold, recenter");
    }
    // 13. Round 9, settled point 2: a change counts only while the app is active; when it is active again the volume is
    // read as the new starting point and nothing acts; a change observed before that, delivered late, is no key.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=0.5;v.start(volume,now);
        volume+=Step;v.changed(volume,now);run(v,now,now+0.2);
        v.pause("the app is not active");run(v,now,now+1.5);
        check(!m.open() && has(log,"volume: a touch of up not yet told is dropped (the app is not active)"),"a touch not yet told when the app stops being active: dropped, no press");
        for(int i=0;i<4;++i){volume-=Step/2;v.changed(volume,now);run(v,now,now+0.2);}
        run(v,now,now+1.5);
        check(!m.open() && has(log,"while the app is not active is no key"),"the volume changed while the app is not active (Control Centre's slider): no key");
        const double late=now;now+=0.05;v.start(volume,now,"the app is active again");
        v.changed(volume+Step,late);run(v,now,now+1.5);
        check(!m.open() && has(log,"observed before the volume was read again is no key"),"a change observed before the volume was read again, delivered after: no key");
        volume+=Step;v.changed(volume,now);run(v,now,now+1.5);
        check(m.open(),"active again: the next press works");
    }
    // 14. Round 9, settled point 2: a change larger than one step is never a key; the step is forgotten at each start; a
    // change that ends at the very top does not teach the step (iOS may cut it short there).
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);
        check(m.open() && std::fabs(v.step()-Step)<1e-9,"a press: the menu opens, the step is 1/16");
        volume-=3*Step;v.changed(volume,now);run(v,now,now+1.5);
        check(m.view().marked==Entry::Recenter && has(log,"more than one step"),"a change of three steps (headphones, a slider): no key, the mark stays");
        v.start(volume,now+=0.1,"the audio route changed, reason 2");
        check(v.step()==0,"the volume read again: the step is forgotten");
        Fake e;Menu me;me.attach(&e);VolumeKeys ve(me,nullptr);double t=0,vol=0.97;ve.start(vol,t);
        vol=1.0;ve.changed(vol,t);run(ve,t,t+1.5);
        check(me.open() && ve.step()==0,"0.97 to the top: a press of up (the menu opens), the step still unknown");
        vol-=Step;ve.changed(vol,t);run(ve,t,t+1.5);vol-=Step;ve.changed(vol,t);run(ve,t,t+1.5);
        check(std::fabs(ve.step()-Step)<1e-9 && me.view().marked==Entry::Recenter,"then steps of 1/16 are keys and teach the step (two presses of down: round to recenter)");
    }
    // 15. Round 9, settled point 3: the ends said truthfully, from the bottom: down is not seen at 0, its hold is not seen
    // one step above, both are seen from two steps.
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.0;v.start(volume,now);
        check(v.notice()==Notice::DownNotSeen,"at the bottom: volume down is not seen");
        press(v,now,volume,1);
        check(v.notice()==Notice::DownHoldNotSeen && m.view().notice==Notice::DownHoldNotSeen,"one step above it: a press of down is seen, a hold is not");
        press(v,now,volume,1);
        check(v.notice()==Notice::None,"two steps above: both are seen");
        press(v,now,volume,-1);
        const Entry marked=m.view().marked;
        volume-=Step;v.changed(volume,now);run(v,now,now+1.5);
        check(m.open() && m.view().marked!=marked,"a hold of down one step above the bottom is seen as a press (its repeat cannot change the volume): the mark moves, the menu stays");
    }
    // 16. Round 9, settled point 1: each step is logged with its time and the time since the step before, in a form a
    // person copies from the log.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=100,volume=0.5;v.start(volume,now);
        volume+=Step;v.changed(volume,now);run(v,now,now+0.412);volume+=Step;v.changed(volume,now);
        check(has(log,"volume: step up, 412 ms after the last (to 0.6250, at 100.412 s)"),"\"volume: step up, 412 ms after the last\", with the volume and the time");
    }
    // 17. Round 9, settled point 6: a volume touch while the phone's controller works the menu is not taken.
    {
        Fake s;Menu m;m.attach(&s);Controller c(m);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        c.state(true,true,false,now);
        volume-=Step;v.changed(volume,now);run(v,now,now+1.2);
        c.state(false,false,false,now);
        check(m.view().page==Page::Main && m.view().marked==Entry::Recenter,"the controller's up held opens the menu; the volume's press of down meanwhile is not taken (the mark stays)");
        press(v,now,volume,-1);
        check(m.view().marked==Entry::Brightness,"the controller's keys up: the volume's press works");
    }
    // 18. Round 9, settled point 1: a step is decided by its own time, not by when it reaches the menu. A repeat stamped
    // 0.74 s after the first step (inside today's window) that reaches the main thread after the timer passed 0.77 s is
    // still the repeat: one hold, no press.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=0.5;v.start(volume,now);
        const double first=0.2;run(v,now,first);volume+=Step;v.changed(volume,first);
        run(v,now,first+0.77);
        volume+=Step;v.changed(volume,first+0.74);run(v,now,now+1.5);
        check(m.open() && m.view().page==Page::Main && !has(log,"volume: a press of up") && has(log,"volume: up repeated 740 ms after its first step: a hold"),
              "a repeat stamped inside the window, delivered after the timer passed it: one hold (the menu opens by it), no press");
    }
    // 19. Round 9, settled point 1: a step later than iOS's repeat window, that reaches the menu before the timer ended the
    // touch (inside the delivery margin), is no repeat: the first touch is a press, and this step begins a new touch.
    // A guard of case 18's margin, not a red on 02818788 (that tree already gives two presses here); cutting the rule
    // that a later step ends the touch turns it red.
    {
        const double later=0.775;
        check(later>VolumeRepeat.firstLatest && later<VolumeRepeat.firstLatest+DeliveryMargin,"0.775 s lies after the window and before the timer ends the touch");
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        volume+=Step;v.changed(volume,now);const double first=now;
        run(v,now,first+later);
        volume+=Step;v.changed(volume,now);run(v,now,now+1.5);
        check(m.open() && m.view().page==Page::Main && m.view().marked==Entry::Brightness,
              "a second step of up 0.775 s after the first (later than the window, before the timer ended it): two presses, open then the mark moves");
    }
    std::printf("%s\n",failures?(std::to_string(failures)+" checks failed").c_str():"volume keys: all checks passed");
    return failures?1:0;
}
