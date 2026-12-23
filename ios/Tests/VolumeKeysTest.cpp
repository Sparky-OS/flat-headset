// SPDX-License-Identifier: GPL-3.0-or-later
// The volume buttons as the menu's two keys, read from the observed output volume (Sources/VolumeKeys.hpp, row 762i,
// continuation 8): a stream of volume values and times in, presses, holds and the key that cannot be seen out, through the
// menu the app runs. A held button is stood in for by repeated steps (Apple does not document iOS's repeat; the times
// used here are the test's own). The header is new in continuation 8, so 9fe392d8 cannot build this test; its red by
// behaviour on 9fe392d8 is the rig's volume row, and each rule is cut out of the new code in turn. Round 9's cases (12 to
// 18) are red on 02818788 by behaviour, built there through Tests/c9-old-shim.hpp of the lane's evidence (the old classes
// under this round's calls; a timing the old rule cannot take is dropped). Round 10: the default timing is his phone's
// (VolumeRepeat, measured in the try of 19 December); the cases that test a window his phone does not have run under the
// stand-in (StandIn, round 8's 0.75 s) and say so. Round 10's cases (20 to 25) are red on fb02db08 by behaviour where they
// say so, built there the same way (the lane's evidence of round 10). Continuation 12's cases (7 and 26 as changed, 28 to
// 31) are red on 65b5863b by behaviour, built there with the round's shim (the lane's evidence of continuation 12).
// Continuation 13's rows (29 and 30 as changed, 32 and 33) are red on cbb9711b by behaviour. Continuation 14's (30, 32 and 33
// as changed, 34 to 38) are red on ce55dc9a by behaviour. Continuation 16's (18, 25, 39 and 41 as changed, 45 to 52) are red on
// 132315da by behaviour; since then a hold is known by its third step, so the holds of two steps that opened a page in the
// older cases have three, except where the second reaches an end of the range. Continuation 17's rows (53 to 56) follow the app's
// own sentences as the English catalogue has them, and are red on b8317822 by behaviour (55 by the notice it does not have).
#include "../Sources/VolumeKeys.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
using namespace flatheadset;
using namespace flatheadset::osd;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());if(!ok)++failures;}
struct Fake : Screen {
    std::vector<View> shown;int recenters=0,backs=0;double screen=0.5;std::vector<double> set;std::vector<std::string> lines;
    void show(const View& v) override {shown.push_back(v);}
    Recenter recenter() override {++recenters;return {};}
    void goBack() override {++backs;}
    // A phone that gives a set value back only LAG seconds later on CLOCK (continuation 14): until then a read gives the
    // value from before. A value set from outside (SCREEN written by the test) is read at once.
    // HALFWAY (continuation 16): in the second half of LAG a read gives the value between the two.
    const double* clock=nullptr;double lag=0;bool halfway=false;std::vector<std::pair<double,double>> late; // When it was set, the value before.
    double brightness() override {
        if(clock)for(std::size_t i=0;i<late.size();++i)if(late[i].first>*clock-lag) {
            const double before=late[i].second,after=i+1<late.size()?late[i+1].second:screen;
            return halfway && *clock>=late[i].first+lag/2?(before+after)/2:before;
        }
        return screen;
    }
    void setBrightness(double v) override {if(clock)late.emplace_back(*clock,screen);screen=v;set.push_back(v);}
    void log(const std::string& line) override {lines.push_back(line);}
};
constexpr double Step=1.0/16;
constexpr double BrightnessSettleRow=0.6; // The figure as the order gives it, not the code's name for it.
// Round 8's unmeasured rule, kept as the stand-in for a window his phone does not have.
constexpr RepeatTiming StandIn=RepeatTiming::upTo(StandInRepeatSeconds);
// When a lone step is told a press: after the first repeat's window and the delivery margin.
constexpr double Told=VolumeRepeat.firstLatest+DeliveryMargin;
// The app's frames: tick every 1/60 s up to T.
void run(VolumeKeys& v,double& now,double t){while(now+1.0/60<=t){now+=1.0/60;v.tick(now);}now=t;v.tick(now);}
// One press: one step, then nothing.
void press(VolumeKeys& v,double& now,double& volume,int direction){volume+=direction*Step;v.changed(volume,now);run(v,now,now+1.2);}
// A held button: the first step, iOS's repeat FIRST later, then every REPEAT, STEPS steps in all (his phone's numbers by
// default).
void hold(VolumeKeys& v,double& now,double& volume,int direction,int steps=4,double first=MeasuredRepeatDelay,double repeat=MeasuredRepeatCadence) {
    for(int i=0;i<steps;++i){if(i)run(v,now,now+(i==1?first:repeat));volume+=direction*Step;v.changed(volume,now);}
    run(v,now,now+1.2);
}
bool volumeRoom(double volume,int direction){const double next=volume+direction*Step;return next>-1e-9 && next<1+1e-9;}
// The app's own sentence for KEY (Resources/en.lproj beside this file): what a person is told to do is what the rows below do.
std::string sentence(const std::string& key) {
    const std::string here=__FILE__;std::ifstream in(here.substr(0,here.find_last_of('/')+1)+"../Resources/en.lproj/Localizable.strings");
    std::stringstream all;all<<in.rdbuf();const std::string text=all.str(),from="\n\""+key+"\" = \"";
    const auto at=text.find(from);if(at==std::string::npos)return {};
    return text.substr(at+from.size(),text.find("\";",at)-at-from.size());
}
bool tells(const std::string& text,const std::string& part){return text.find(part)!=std::string::npos;}
// "press it 4 times" gives 4; "Two presses" 2; "One press" 1; none 0.
int pressesIn(const std::string& text) {
    int n=0;const auto at=text.find("press it ");if(at!=std::string::npos && std::sscanf(text.c_str()+at,"press it %d times",&n)==1)return n;
    return tells(text,"Two presses")?2:tells(text,"One press")?1:0;
}
bool has(const std::vector<std::string>& lines,const std::string& part){for(const auto& l:lines)if(l.find(part)!=std::string::npos)return true;return false;}
}
int main() {
    // 1. A press: one step up; the menu opens when the first repeat's window and the delivery margin are over, when no
    // repeat came (round 10: 0.462 s after the button on his phone's numbers; 0.80 s under round 8's rule).
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=10,volume=0.5;v.start(volume,now);
        volume+=Step;v.changed(volume,now);run(v,now,now+VolumeRepeat.firstLatest-0.02);
        check(!m.open(),"one step up: not told before "+std::to_string(VolumeRepeat.firstLatest)+" s (a repeat may still come)");
        run(v,now,now+0.02+DeliveryMargin+0.02);
        check(m.open() && m.view().marked==Entry::Recenter,"one step up and no repeat: a press, the menu opens");
        check(has(log,"volume: step up, the first since the volume was read (to 0.5625, at ") && has(log,"volume: a press of up"),"the log has the step and the press");
        // 2. A second press after the first was told: a second press (the mark moves).
        press(v,now,volume,-1);
        check(m.view().marked==Entry::Brightness,"volume down pressed: the mark moves down");
        check(has(log,"volume: step down, ") && has(log," ms after the last (to 0.5000, at "),"the log has the interval since the step before");
    }
    // 3. A held button on his phone's numbers (first repeat 0.362 s, then every 0.062 s): one hold; its further steps do
    // nothing.
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);
        check(m.view().page==Page::Main,"opened");
        hold(v,now,volume,1,5);
        check(s.recenters==1 && !m.open(),"volume up held on recenter: recenter goes once and the menu closes");
        check(std::fabs(volume-(0.5+6*Step))<1e-9,"the phone's volume moved with each of the six steps (iOS's rule)");
    }
    // 4. The hold acts HoldSeconds after the first step when the repeat comes sooner; not before.
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1); // Brightness marked.
        const double first=now;volume+=Step;v.changed(volume,now);run(v,now,now+MeasuredRepeatDelay);volume+=Step;v.changed(volume,now);
        run(v,now,now+MeasuredRepeatCadence);volume+=Step;v.changed(volume,now);
        run(v,now,first+HoldSeconds-0.05);
        check(m.view().page==Page::Main,"repeat at 0.362 s: no hold before "+std::to_string(HoldSeconds)+" s");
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
    // 6. A repeat later than HoldSeconds (and within the window; under the stand-in, as on a phone whose first repeat came
    // late): the hold acts at the repeat.
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr,StandIn);double now=0,volume=0.5;v.start(volume,now);
        volume-=Step;v.changed(volume,now);run(v,now,now+0.65);
        check(!m.open(),"no repeat yet at 0.65 s: nothing told");
        volume-=Step;v.changed(volume,now);
        check(m.open(),"the repeat at 0.65 s: the hold acts at once (a hold of down opens the closed menu)");
    }
    // 7. Round 8's unmeasured rule (the stand-in, any step within 0.75 s is the repeat): two presses closer than that
    // read as one held button. The departure from "single presses" that his phone's numbers end (case 12). Round 10
    // (REVIEW-c9 point 7, finding 3 of the second reading): every key on every page under it. Continuation 12, settled
    // point 6: except on the brightness page, where each step is a click (two of down are two clicks, the page stays).
    {
        auto quick=[](VolumeKeys& v,double& now,double& volume,int direction){
            volume+=direction*Step;v.changed(volume,now);run(v,now,now+0.4);volume+=direction*Step;v.changed(volume,now);run(v,now,now+1.5);};
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr,StandIn);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);
        quick(v,now,volume,1);
        check(s.recenters==1,"two presses of up 0.4 s apart on the main page, recenter marked: read as a hold (recenter)");
        Fake b;Menu mb;mb.attach(&b);VolumeKeys vb(mb,nullptr,StandIn);now=0;volume=0.5;vb.start(volume,now);
        press(vb,now,volume,1);press(vb,now,volume,-1);
        quick(vb,now,volume,1);
        check(mb.view().page==Page::Brightness && b.recenters==0,"two presses of up 0.4 s apart on the main page, brightness marked: read as a hold (its page opens)");
        quick(vb,now,volume,-1);
        check(mb.view().page==Page::Brightness && b.set.size()==2 && std::fabs(b.screen-0.3)<1e-9,
              "two presses of down 0.4 s apart on the brightness page: two clicks (50% to 40% to 30%), the page stays (continuation 12)");
        hold(vb,now,volume,-1);
        check(mb.view().page==Page::Main && std::fabs(b.screen-0.3)<1e-9,"a held down there: back to the main page, the bar as before that touch (30%)");
        quick(vb,now,volume,-1);
        check(!mb.open(),"two presses of down 0.4 s apart on the main page: read as a hold of down (the menu closes)");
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
    // 9. The key that cannot be seen: at the very end, and with less than two steps of room (round 10: of one sixteenth
    // until the phone's step is learned, so from the start).
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=1.0;v.start(volume,now);
        check(v.notice()==Notice::UpNotSeen && m.view().notice==Notice::UpNotSeen,"at the top: volume up is not seen");
        press(v,now,volume,-1);
        check(m.open() && m.view().notice==Notice::UpHoldNotSeen,"down opens the menu; one step below the top a press of up is seen, a hold is not (it needs two steps)");
        check(s.shown.back().notice==Notice::UpHoldNotSeen && describe(m.view()).find("notice: a hold of volume up not seen")!=std::string::npos,"the open menu shows the notice");
        press(v,now,volume,-1);
        check(v.notice()==Notice::None,"two steps below the top: both are seen");
        hold(v,now,volume,1,2);
        check(m.view().page==Page::Brightness && v.notice()==Notice::BarUpNotSeen,"a hold of up seen with its two steps (brightness was marked: its page); at the top again, that page says that a press of up is not seen (continuation 15, settled point 1)");
        check(has(log,"volume: up is not seen at the top of the volume") && has(log,"volume: a hold of up is not seen near the top of the volume, only a press")
              && has(log,"volume: both buttons are seen"),"the log says each change of the notice");
        Fake d;Menu md;md.attach(&d);VolumeKeys vd(md,nullptr);double t=0,vol=0.0;vd.start(vol,t);
        check(vd.notice()==Notice::DownNotSeen,"at the bottom: volume down is not seen");
        Fake u;Menu mu;mu.attach(&u);VolumeKeys vu(mu,nullptr);t=0;vol=1.0-Step;vu.start(vol,t);
        check(vu.notice()==Notice::UpHoldNotSeen,"one sixteenth below the top, before any step is seen: a hold of up is not seen, said from the start (REVIEW-c9 point 3)");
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
        press(v,now,volume,1);const double opened=now-1.2+Told;
        run(v,now,opened+4.6-0.01);volume-=Step;v.changed(volume,now);run(v,now,opened+5.2);
        check(m.open(),"a step 4.6 s after the menu opened: the menu waits for it");
        run(v,now,now+0.5);
        check(m.open() && m.view().marked==Entry::Brightness,"its press moved the mark");
        run(v,now,now+6);
        check(!m.open(),"then five seconds with no key close it");
    }
    // 12. Round 9, settled point 1, on his phone's numbers (round 10): clicks are clicks and a hold is a hold.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);
        volume+=Step;v.changed(volume,now);run(v,now,now+0.3);volume+=Step;v.changed(volume,now);run(v,now,now+1.5);
        check(s.recenters==0 && m.view().marked==Entry::Recenter,"two clicks of up 0.3 s apart: two presses (the mark goes up twice, round to recenter), no recenter");
        check(has(log,"volume: up again 300 ms after the step before, sooner than iOS repeats: a click"),"the log says the second step was a click");
        hold(v,now,volume,1,6);
        check(s.recenters==1 && !m.open(),"a hold of up (repeat at 0.362 s, then every 0.062 s): one hold, recenter");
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
    // 14. Round 9, settled point 2: outside a touch iOS is repeating a change larger than one step is never a key; round
    // 10: the step is one sixteenth until two equal steps teach the phone's, kept across readings (continuation 20); a change that ends
    // at the very top does not teach it (iOS may cut it short there).
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);
        check(m.open() && std::fabs(v.step()-Step)<1e-9 && !v.stepLearned(),"a press: the menu opens; judged against 1/16, not yet learned");
        press(v,now,volume,1);
        check(v.stepLearned() && std::fabs(v.step()-Step)<1e-9 && has(log,"volume: the phone's step is 0.0625"),"a second press of the same size: the phone's step is learned");
        volume-=3*Step;v.changed(volume,now);run(v,now,now+1.5);
        check(m.view().marked==Entry::Brightness && has(log,"more than one step"),"a change of three steps (headphones, a slider): no key, the mark stays");
        v.start(volume,now+=0.1,"the audio route changed, reason 2");
        check(std::fabs(v.step()-Step)<1e-9,"the volume read again: the step stays");
        for(int i=0;i<3;++i){volume-=0.05;v.changed(volume,now);run(v,now,now+1.5);}
        check(v.stepLearned() && std::fabs(v.step()-0.05)<1e-9 && has(log,"volume: the phone's step is 0.0500"),"   until another output shows another (0.05)");
        v.start(volume,now+=0.1,"the audio route changed, reason 2");for(int i=0;i<3;++i){volume+=0.05;v.changed(volume,now);run(v,now,now+1.5);}
        check(std::count_if(log.begin(),log.end(),[](const std::string& l){return l=="volume: the phone's step is 0.0500";})==1 && v.stepLearned(),"   and the same again is not news");
        Fake e;Menu me;me.attach(&e);VolumeKeys ve(me,nullptr);double t=0,vol=0.97;ve.start(vol,t);
        vol=1.0;ve.changed(vol,t);run(ve,t,t+1.5);
        check(me.open() && !ve.stepLearned(),"0.97 to the top: a press of up (the menu opens), nothing learned");
        vol-=Step;ve.changed(vol,t);run(ve,t,t+1.5);vol-=Step;ve.changed(vol,t);run(ve,t,t+1.5);
        check(ve.stepLearned() && std::fabs(ve.step()-Step)<1e-9 && me.view().marked==Entry::Recenter,"then steps of 1/16 are keys and teach the step (two presses of down: round to recenter)");
        // Round 11, step 1 (round 9's cut end-step-does-not-teach stayed green on 55305723: no row had two equal steps
        // whose second ends at an end): such a pair teaches nothing.
        Fake f;Menu mf;mf.attach(&f);VolumeKeys vf(mf,nullptr);double tf=0,top=1.0-2*Step;vf.start(top,tf);
        top+=Step;vf.changed(top,tf);run(vf,tf,tf+1.5);top+=Step;vf.changed(top,tf);run(vf,tf,tf+1.5);
        check(!vf.stepLearned(),"two steps of 1/16, the second ending at the top: nothing learned");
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
        volume+=Step;v.changed(volume,now);run(v,now,now+0.362);volume+=Step;v.changed(volume,now);
        check(has(log,"volume: step up, 362 ms after the last (to 0.6250, at 100.362 s)"),"\"volume: step up, 362 ms after the last\", with the volume and the time");
    }
    // 17. Round 9, settled point 6: a volume touch while the phone's controller works the menu is not taken; round 10
    // (the reader's Q6): it logs no press.
    {
        Fake s;Menu m;m.attach(&s);Controller c(m);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});double now=0,volume=0.5;v.start(volume,now);
        c.state(true,true,false,now);
        volume-=Step;v.changed(volume,now);run(v,now,now+1.2);
        c.state(false,false,false,now);
        check(m.view().page==Page::Main && m.view().marked==Entry::Recenter,"the controller's up held opens the menu; the volume's press of down meanwhile is not taken (the mark stays)");
        check(!has(log,"volume: a press of down"),"the touch not taken logs no press (REVIEW-c9 point 7)");
        press(v,now,volume,-1);
        check(m.view().marked==Entry::Brightness,"the controller's keys up: the volume's press works");
    }
    // 18. Round 9, settled point 1: a step is decided by its own time, not by when it reaches the menu. A repeat stamped
    // 0.40 s after the first step (inside the window) that reaches the main thread after the timer passed 0.43 s is still
    // the repeat: one hold, no press.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=0.5;v.start(volume,now);
        const double first=0.2;run(v,now,first);volume+=Step;v.changed(volume,first);
        run(v,now,first+0.43);
        volume+=Step;v.changed(volume,first+0.40);run(v,now,first+0.462);volume+=Step;v.changed(volume,now);run(v,now,now+1.5); // The third step tells the hold (continuation 16).
        check(m.open() && m.view().page==Page::Main && !has(log,"volume: a press of up") && has(log,"volume: up repeated 400 ms after its first step: a hold"),
              "a repeat stamped inside the window, delivered after the timer passed it: one hold (the menu opens by it), no press");
    }
    // 19. Round 9, settled point 1: a step later than iOS's repeat window, that reaches the menu before the timer ended the
    // touch (inside the delivery margin), is no repeat: the first touch is a press, and this step begins a new touch.
    // A guard of case 18's margin, not a red on 02818788 (that tree already gives two presses here); cutting the rule
    // that a later step ends the touch turns it red.
    {
        const double later=VolumeRepeat.firstLatest+0.025;
        check(later>VolumeRepeat.firstLatest && later<VolumeRepeat.firstLatest+DeliveryMargin,"0.437 s lies after the window and before the timer ends the touch");
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        volume+=Step;v.changed(volume,now);const double first=now;
        run(v,now,first+later);
        volume+=Step;v.changed(volume,now);run(v,now,now+1.5);
        check(m.open() && m.view().page==Page::Main && m.view().marked==Entry::Brightness,
              "a second step of up 0.437 s after the first (later than the window, before the timer ended it): two presses, open then the mark moves");
    }
    // 20. Round 10, REVIEW-c9 point 2 (finding 2): a short first step never becomes the step. The volume left between two
    // marks (0.53 on his phone's twentieths) moves 0.02 to the next mark at the first press; every full press after it is
    // still a key, and his step is learned from two full ones. Red on fb02db08: 0.02 became the step and the full presses
    // were "more than one step".
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=0.53;v.start(volume,now);
        volume=0.55;v.changed(volume,now);run(v,now,now+1.2);
        for(int i=0;i<3;++i){volume+=0.05;v.changed(volume,now);run(v,now,now+1.2);}
        check(m.open() && m.view().marked==Entry::Brightness && !has(log,"more than one step"),"0.53 to 0.55, then three full presses of up: four presses (opened, the mark moved three times), none refused");
        check(v.stepLearned() && std::fabs(v.step()-0.05)<1e-9,"his step, 0.05, learned from two full presses");
    }
    // 21. Round 10, REVIEW-c9 point 3 (findings 7 and 8): before a step is learned, the first change after a start is
    // judged against one sixteenth: a large first change is no key. Red on fb02db08 (any size was a key then).
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=0.5;v.start(volume,now,"the audio route changed, reason 2");
        volume=0.75;v.changed(volume,now);run(v,now,now+1.5);
        check(!m.open() && has(log,"volume: a change of 0.2500 to 0.7500, more than one step (0.0625), is no key"),"a first change of a quarter after a start: no key");
        volume+=0.05;v.changed(volume,now);run(v,now,now+1.5);
        check(m.open(),"then a press of his step (0.05, under 1.5 sixteenths) is a key");
    }
    // 22. Round 10, settled point 2: his phone delivered two steps in one change inside a hold (seven times). Inside a
    // touch iOS is repeating, they are its steps; outside one, still no key.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=1.0;v.start(volume,now);
        press(v,now,volume,-1);press(v,now,volume,-1); // Opened, brightness marked; at 1 - 2/16.
        const double first=now;volume-=Step;v.changed(volume,now);run(v,now,first+0.352);volume-=Step;v.changed(volume,now);
        run(v,now,now+0.04);volume-=2*Step;v.changed(volume,now);run(v,now,now+0.04);volume-=Step;v.changed(volume,now);run(v,now,now+1.5);
        check(!m.open() && !has(log,"is no key") && has(log,"steps delivered together"),"a hold of down with two steps delivered together: one hold (the menu closes), nothing refused");
        volume-=2*Step;v.changed(volume,now);run(v,now,now+1.5);
        check(!m.open() && has(log,"more than one step"),"two steps in one change with no touch going: no key");
    }
    // 23. Round 10: a hold whose repeats stop before HoldSeconds (two steps below the top) still acts, when its touch
    // ends; on his numbers that end can come before HoldSeconds. A guard of this round's end of a touch.
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1); // Opened, brightness marked.
        volume=1.0-2*Step;v.start(volume,now+=0.1,"the audio route changed, reason 2");
        const double first=now;volume+=Step;v.changed(volume,now);run(v,now,first+0.32);volume+=Step;v.changed(volume,now);run(v,now,now+1.5);
        check(m.view().page==Page::Brightness,"a hold of up whose repeat came at 0.32 s and then the top: the hold acted (brightness chosen)");
    }
    // 24. Round 10, the reader's Q6: a volume touch the menu did not take restarts no five seconds. The computer's up is
    // held (its hold opened the menu at 0.5 s) and stays down; a volume step at 2.5 s is not taken; the menu closes 5 s
    // after the hold (point 5), not 5 s after the volume step.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});double now=0,volume=0.5;v.start(volume,now);
        m.keyDown(Way::Computer,Key::Up,now);run(v,now,2.5);
        check(m.open(),"the computer's up held: its hold opened the menu");
        volume+=Step;v.changed(volume,now);
        run(v,now,0.5+CloseSeconds+0.05);
        check(!m.open() && !has(log,"volume: a press of up"),"the volume step meanwhile was not taken: no press logged, and the menu closed 5 s after the hold");
        // The computer's up still down, a volume hold of six steps (past 0.5 s) is not taken either: no hold is logged
        // and the menu stays closed (the exact line: the notice near the top begins the same way).
        hold(v,now,volume,+1,6);
        check(!m.open() && std::find(log.begin(),log.end(),"volume: a hold of up")==log.end() && !has(log,"volume: up repeated"),"a volume hold not taken: no hold logged, the menu stays closed");
    }
    // 25. Round 10, settled point 2: his touches replayed on his phone's numbers, the same way the timing table does
    // (VolumeTimingTest): his two steps of down at 21:41:10 are two presses (a hold until continuation 16), and his two 736 ms apart too.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=1.0;v.start(volume,now);
        v.changed(0.95,now);run(v,now,now+0.373);v.changed(0.90,now);run(v,now,now+1.5);
        check(m.open() && m.view().marked==Entry::Brightness && std::count(log.begin(),log.end(),"volume: a press of down")==2 && has(log,"volume: down twice 373 ms apart and no repeat"),"his two steps of down 373 ms apart, nothing after them: two presses (the menu opens, the mark moves; one hold until continuation 16)");
        v.changed(0.95,now);run(v,now,now+0.736);v.changed(1.00,now);run(v,now,now+1.5);
        check(m.open() && m.view().marked==Entry::Brightness && s.recenters==0,"his two presses of up 736 ms apart: two presses (the mark goes up and round), no recenter");
    }
    // 26. Round 10, REVIEW-c9 point 5: a volume hold whose touch ends about 1 s after the hold acted starts the five
    // seconds again at the touch's end, as a release does. Continuation 12: on the closed menu (a hold opens it and its
    // further steps do nothing).
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,{});double now=0,volume=0.1;v.start(volume,now);
        for(int i=0;i<18;++i){if(i)run(v,now,now+(i==1?MeasuredRepeatDelay:MeasuredRepeatCadence));volume+=Step/2;v.changed(volume,now);}
        const double ended=now+VolumeRepeat.nextLatest+DeliveryMargin;
        run(v,now,ended+CloseSeconds-0.1);
        check(m.open() && m.view().page==Page::Main,"a hold of up that acted at 0.5 s (the menu opened) and ended at 1.5 s: still open 4.9 s after the end");
        run(v,now,ended+CloseSeconds+0.1);
        check(!m.open(),"and closed 5 s after the touch's end");
    }
    // 27. Round 11, the reading's owed point: a phone whose step is coarser than one and a half sixteenths (0.094), here
    // one tenth. Red on 55305723 by behaviour: every change there is "more than one step", so no key is ever taken.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=0.5;v.start(volume,now);
        volume+=0.1;v.changed(volume,now);run(v,now,now+1.2);
        check(!m.open() && !v.stepLearned() && has(log,"more than one step"),"a first change of 0.1, no step learned yet: no key, nothing learned");
        volume+=0.1;v.changed(volume,now);run(v,now,now+1.2);
        check(m.open() && v.stepProvisional() && std::fabs(v.step()-0.1)<1e-6 && has(log,"volume: the phone's step is 0.1000"),
              "a second equal change: the step 0.1 is taken for now (continuation 12, settled point 8) and the change is a press (the menu opens)");
        volume-=0.1;v.changed(volume,now);run(v,now,now+1.2);
        check(m.view().marked==Entry::Brightness,"then one change of 0.1 is a press (the mark moves)");
        for(int i=0;i<3;++i){if(i)run(v,now,now+(i==1?MeasuredRepeatDelay:MeasuredRepeatCadence));volume+=0.1;v.changed(volume,now);}
        run(v,now,now+1.2);
        check(m.view().page==Page::Brightness,"a held up on that phone (steps of 0.1, his repeat): a hold, brightness chosen");
    }
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.3;v.start(volume,now);
        volume+=0.1;v.changed(volume,now);run(v,now,now+1.2);volume+=0.15;v.changed(volume,now);run(v,now,now+1.2);
        check(!m.open() && !v.stepLearned(),"two changes larger than 0.094 of different sizes (0.1, 0.15): nothing learned, no key");
        Fake e;Menu me;me.attach(&e);VolumeKeys ve(me,nullptr);double te=0,vol=0.8;ve.start(vol,te);
        vol+=0.1;ve.changed(vol,te);run(ve,te,te+1.2);vol=1.0;ve.changed(vol,te);run(ve,te,te+1.2);
        check(!me.open() && !ve.stepLearned(),"two equal changes of 0.1, the second ending at the top: nothing learned, no key");
    }
    // 28. Continuation 12, settled point 6 ("inside the brightness sub menu, a bar is shown and clicks adjust it"; "by
    // clicks I mean single presses on volume plus and volume down"): on the brightness page five presses of up at three a
    // second are five clicks, and five of down five clicks, on his phone's numbers.
    {
        Fake s;s.screen=0.47;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);
        check(m.view().page==Page::Brightness && s.set.empty(),"the brightness page, at the screen's 47%");
        const auto three=[&](int direction){for(int i=0;i<5;++i){volume+=direction*Step;v.changed(volume,now);run(v,now,now+1.0/3);}run(v,now,now+1.0);};
        three(+1);
        check(s.set.size()==5 && std::fabs(s.screen-0.9)<1e-9,"five presses of up 333 ms apart: five clicks, 47% to 90% (got "+std::to_string(s.set.size())+" sets, "+std::to_string(s.screen)+")");
        three(-1);
        check(s.set.size()==10 && std::fabs(s.screen-0.4)<1e-9 && m.view().page==Page::Brightness,"five presses of down 333 ms apart: five clicks, 90% to 40%, the page stays (got "
              +std::to_string(s.set.size())+" sets, "+std::to_string(s.screen)+")");
        check(has(log,"volume: a click of up on the brightness page (step 2 of its touch)"),"the log names each click and its place in its touch");
    }
    // 29. Continuation 13, settled point 2 (round 12 made every step of a held up a click): on the brightness page a hold is
    // not clicks, in either direction, as on the Android arm: the first two steps are clicks, the third is the hold, which
    // takes them back; a hold of down then goes back one level, a hold of up stays on the bar, the level as it was.
    {
        Fake s;s.screen=0.47;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);
        press(v,now,volume,1);press(v,now,volume,1);
        check(std::fabs(s.screen-0.6)<1e-9,"two clicks of up: 60%");
        hold(v,now,volume,-1,6);
        check(m.view().page==Page::Main && m.view().marked==Entry::Brightness && std::fabs(s.screen-0.6)<1e-9 && std::fabs(s.set.back()-0.6)<1e-9,
              "a held down (six steps): back to the main page, the screen and the bar at 60% as before that touch (got "+std::to_string(s.screen)+")");
        check(has(log,"the third step of one touch of down on the brightness page, iOS repeating it: a hold, its clicks taken back") && has(s.lines,"menu: the bar back to 60%, as if that hold's clicks had not been"),
              "the log says the hold and the bar");
        hold(v,now,volume,1,3);
        check(m.view().page==Page::Brightness,"its page again");
        volume=0.2;v.start(volume,now,"the test reads the volume again");
        const auto sets=s.set.size();
        hold(v,now,volume,1,6);
        check(m.view().page==Page::Brightness && std::fabs(s.screen-0.6)<1e-9 && std::fabs(m.view().brightness-0.6)<1e-9 && s.set.size()==sets+3,
              "a held up (six steps, his repeat): two clicks taken back at the third step, 60% again, the page stays (got "+std::to_string(s.screen)+", "+std::to_string(s.set.size()-sets)+" sets)");
        check(has(log,"the third step of one touch of up on the brightness page, iOS repeating it: a hold, its clicks taken back"),"the log says the hold of up");
        // His phone delivered two steps in one change inside a hold (round 10): the third step is among them.
        volume=0.5;v.start(volume,now,"the test reads the volume again");
        press(v,now,volume,-1);check(std::fabs(s.screen-0.5)<1e-9,"a click of down: 50%");
        const double first=now;volume+=Step;v.changed(volume,now);run(v,now,first+MeasuredRepeatDelay);volume+=2*Step;v.changed(volume,now);run(v,now,now+1.2);
        check(m.view().page==Page::Brightness && std::fabs(s.screen-0.5)<1e-9,"a held up whose second and third steps came together: a hold, 50% again (got "+std::to_string(s.screen)+")");
        // Its end is a release, as on the other pages: the five seconds start again from it.
        for(int i=0;i<12;++i){if(i)run(v,now,now+(i==1?MeasuredRepeatDelay:MeasuredRepeatCadence));volume-=Step/2;v.changed(volume,now);}
        const double ended=now+VolumeRepeat.nextLatest+DeliveryMargin;
        run(v,now,ended+CloseSeconds-0.1);
        check(m.open(),"a held down of 1.0 s: the menu still open 4.9 s after its release");
        run(v,now,ended+CloseSeconds+0.1);
        check(!m.open(),"and closed 5 s after it");
    }
    // 30. On the brightness page a hold needs three steps of room (continuation 13), so the notice there says it from less than
    // three steps from the bottom, and from less than two elsewhere. Continuation 14, settled point 6: on that page it is a
    // notice of its own, for a hold of down; nothing is said of a hold of up, which does nothing on the bar. Continuation 15,
    // settled point 1: a press that is not seen is said at both ends (the hold that opens the page usually fills the volume).
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);
        check(m.view().page==Page::Brightness,"the brightness page");
        const auto at=[&](double to){volume=to;v.start(volume,now,"the test reads the volume again");run(v,now,now+0.1);return v.notice();};
        check(at(1-2.5*Step)==Notice::None && at(1-Step)==Notice::None,"on the brightness page near the top of the volume, where a press of up is seen: nothing said");
        check(at(1)==Notice::BarUpNotSeen && m.view().notice==Notice::BarUpNotSeen,"at the top of it: volume up is not seen, said on the page");
        check(at(2.5*Step)==Notice::BarHoldNotSeen && at(Step)==Notice::BarHoldNotSeen && m.view().notice==Notice::BarHoldNotSeen,
              "from less than three steps above the bottom: the page's own notice, a hold cannot go back");
        check(at(0)==Notice::BarDownNotSeen && m.view().notice==Notice::BarDownNotSeen,"at the bottom: volume down is not seen, pressed or held, said on the page");
        check(has(log,"volume: up is not seen at the top of the volume, on the brightness page") && has(log,"volume: down is not seen at the bottom of the volume, on the brightness page, so a hold cannot go back"),"the log says both");
        check(has(log,"volume: a hold of down is not seen this near the bottom of the volume on the brightness page, so it cannot go back"),"the log says it");
        check(at(3*Step)==Notice::None,"three steps above it: none");
        at(2*Step);
        m.keyDown(Way::Controller,Key::Down,now);run(v,now,now+0.6);m.keyUp(Way::Controller,Key::Down,now);run(v,now,now+0.1);
        check(m.view().page==Page::Main && v.notice()==Notice::None,"a controller's hold of down goes back from there, as the notice says; on the main page no notice (two steps are enough there)");
        check(at(1-2.5*Step)==Notice::None,"and 2.5 steps below the top there: no notice");
        check(at(1-Step)==Notice::UpHoldNotSeen && at(Step)==Notice::DownHoldNotSeen,"one step from each end there: the hold's notice, as before");
    }
    // 31. Continuation 12, settled point 8: a coarse step is not taught by two-step deliveries. Start at 0.5, two isolated
    // changes of 0.10 (his phone's two steps of 0.05 delivered together), then presses of 0.05: the step ends at 0.05, and
    // no notice says a hold is not seen where it is.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});
        double now=0,volume=0.5;v.start(volume,now);
        for(int i=0;i<2;++i){volume+=0.10;v.changed(volume,now);run(v,now,now+2.0);}
        check(std::fabs(v.step()-0.10)<1e-6 && !v.stepLearned(),"two isolated changes of 0.10: a step of 0.10 for now, not learned");
        for(int i=0;i<3;++i){volume+=0.05;v.changed(volume,now);run(v,now,now+1.2);}
        check(std::fabs(volume-0.85)<1e-9 && std::fabs(v.step()-0.05)<1e-6 && v.stepLearned() && !v.stepProvisional(),"then presses of 0.05: the step is 0.05 (got "+std::to_string(v.step())+")");
        check(v.notice()==Notice::None,"at 0.85, three steps of 0.05 below the top: no notice (a hold of up is seen)");
        check(has(log,"the phone's step is 0.0500, smaller than the one taken for now"),"the log says the finer step");
        volume+=0.05;v.changed(volume,now);run(v,now,now+1.2);
        check(v.notice()==Notice::None,"at 0.90, two steps below the top: no notice");
        volume+=0.05;v.changed(volume,now);run(v,now,now+1.2);
        check(v.notice()==Notice::UpHoldNotSeen,"at 0.95, one step below the top: a hold of up not seen (true)");
        // More isolated changes of the size taken for now confirm nothing: four of 0.10, then presses of 0.05.
        Fake f;Menu mf;mf.attach(&f);VolumeKeys vf(mf,nullptr);double tf=0,vol=0.3;vf.start(vol,tf);
        for(int i=0;i<4;++i){vol+=0.10;vf.changed(vol,tf);run(vf,tf,tf+2.0);}
        check(std::fabs(vf.step()-0.10)<1e-6 && vf.stepProvisional() && !vf.stepLearned(),"four isolated changes of 0.10: still a step of 0.10 for now, never learned from them");
        for(int i=0;i<2;++i){vol+=0.05;vf.changed(vol,tf);run(vf,tf,tf+1.2);}
        check(std::fabs(vol-0.8)<1e-9 && std::fabs(vf.step()-0.05)<1e-6 && vf.stepLearned() && vf.notice()==Notice::None,"then two presses of 0.05: the step is 0.05, no notice at 0.80");
    }
    // 32. Continuation 13, settled point 3 (the reader's example, F4): a hold's clicks are taken back to the screen's own
    // brightness, read just before the touch's first click, not to the value the bar remembered; moved outside the menu
    // during the touch, that value stays and the log says so (continuation 14, settled point 1: also when it came between
    // the two clicks).
    {
        const auto bar=[](Fake& s,Menu& m,VolumeKeys& v,double& now,double& volume){ // The brightness page, the bar at 40%.
            s.screen=0.47;m.attach(&s);v.start(volume,now);press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);press(v,now,volume,-1);
            return m.view().page==Page::Brightness && std::fabs(s.screen-0.4)<1e-9;};
        for(const int direction:{-1,+1}) {
            const std::string name=direction<0?"down":"up";
            Fake s;Menu m;VolumeKeys v(m,nullptr);double now=0,volume=0.5;
            check(bar(s,m,v,now,volume),"the bar at 40%");
            s.screen=0.25; // Control Centre or auto-brightness, before the touch.
            hold(v,now,volume,direction,6);
            check(std::fabs(s.screen-0.25)<1e-9 && m.view().page==(direction<0?Page::Main:Page::Brightness) && (direction<0 || std::fabs(m.view().brightness-0.25)<1e-9),
                  "moved outside the menu from 40% to 25%, then a hold of "+name+": 25% again, not the bar's 40% (got "+std::to_string(s.screen)+")");
            check(has(s.lines,"menu: the bar back to 25%, as if that hold's clicks had not been"),"the log says 25%");
            check(m.ownBrightness() && std::fabs(*m.ownBrightness()-0.25)<1e-9,"and 25% is the brightness given back at the end");
        }
        for(const int direction:{-1,+1}) {
            const std::string name=direction<0?"down":"up";
            Fake s;Menu m;VolumeKeys v(m,nullptr);double now=0,volume=0.5;bar(s,m,v,now,volume);
            volume+=direction*Step;v.changed(volume,now);run(v,now,now+MeasuredRepeatDelay);volume+=direction*Step;v.changed(volume,now);
            s.screen=0.15; // Between the second step and the third (15%: not between two values the menu wrote, case 45).
            run(v,now,now+MeasuredRepeatCadence);volume+=direction*Step;v.changed(volume,now);run(v,now,now+1.2);
            check(std::fabs(s.screen-0.15)<1e-9 && has(s.lines,"menu: the brightness was moved to 15% outside the menu, by the person or the phone"),
                  "moved to 15% after the second click of a hold of "+name+": 15% stays, and the log says so (got "+std::to_string(s.screen)+")");
            check(m.view().page==(direction<0?Page::Main:Page::Brightness) && std::fabs(m.view().brightness-0.15)<1e-9,"the hold still acts, and the bar shows the screen's 15%");
        }
        {
            // The same to 25%, which lies between the hold's two clicks of down (30% and 20%): it cannot be told from a value on the
            // way (continuation 16, settled point 2), so the hold puts back the bar's 40%, and the person's own stays 47%.
            Fake s;Menu m;VolumeKeys v(m,nullptr);double now=0,volume=0.5;bar(s,m,v,now,volume);
            volume-=Step;v.changed(volume,now);run(v,now,now+MeasuredRepeatDelay);volume-=Step;v.changed(volume,now);s.screen=0.25;
            run(v,now,now+MeasuredRepeatCadence);volume-=Step;v.changed(volume,now);run(v,now,now+1.2);
            check(std::fabs(s.screen-0.4)<1e-9 && m.ownBrightness() && std::fabs(*m.ownBrightness()-0.47)<1e-9,"moved to 25% between a hold's clicks of 30% and 20%: not told apart, 40% again and the person's own 47% kept (got "+std::to_string(s.screen)+")");
        }
        {
            Fake s;Menu m;VolumeKeys v(m,nullptr);double now=0,volume=0.5;bar(s,m,v,now,volume);
            volume-=Step;v.changed(volume,now);s.screen=0.25;run(v,now,now+MeasuredRepeatDelay); // Between the first click and the second.
            volume-=Step;v.changed(volume,now);run(v,now,now+MeasuredRepeatCadence);volume-=Step;v.changed(volume,now);run(v,now,now+1.2);
            check(std::fabs(s.screen-0.25)<1e-9 && m.view().page==Page::Main && has(s.lines,"menu: the brightness was moved to 25% outside the menu"),
                  "moved to 25% between the first click and the second: 25% stays, never the menu's own value (continuation 14, F4; got "+std::to_string(s.screen)+")");
        }
        {
            // The touch's first click was not taken (the controller's key is down): the value put back is the one before the
            // first click that was.
            Fake s;Menu m;VolumeKeys v(m,nullptr);double now=0,volume=0.5;bar(s,m,v,now,volume);
            m.keyDown(Way::Controller,Key::Up,now);volume-=Step;v.changed(volume,now);run(v,now,now+0.1);m.keyUp(Way::Controller,Key::Up,now); // Its press: 50%.
            run(v,now,now+MeasuredRepeatDelay-0.1);volume-=Step;v.changed(volume,now);run(v,now,now+MeasuredRepeatCadence);volume-=Step;v.changed(volume,now);run(v,now,now+1.2);
            check(std::fabs(s.screen-0.5)<1e-9 && m.view().page==Page::Main,"the controller's press during the touch's first step stays (50%): only the touch's own click is taken back (got "+std::to_string(s.screen)+")");
        }
    }
    // 33. Continuation 13, settled point 4 (F3): a touch in flight when the session ends does not leave the end screen; only
    // one that begins after it is shown goes back.
    {
        struct End { Fake s;Menu m;std::vector<std::string> log;VolumeKeys v{m,[this](const std::string& l){log.push_back(l);}};double now=0,volume=0.5;
            End(){m.attach(&s);v.start(volume,now);}
            void step(int direction,double wait){volume+=direction*Step;v.changed(volume,now);run(v,now,now+wait);}
            // As Desktop.mm ends a session: the menu suspended, the volume read again.
            void end(){m.suspend(Cause::Ended,"the tracked session ended");v.start(volume,now,"the session ended");}
            void still(double wait){now+=wait;} // The end screen has no menu timer.
            void after(int direction,double wait){volume+=direction*Step;v.changed(volume,now);now+=wait;} };
        {
            End e;press(e.v,e.now,e.volume,1);
            e.step(-1,MeasuredRepeatDelay);e.step(-1,MeasuredRepeatCadence);e.step(-1,0.03);e.end();e.still(0.032);
            for(int i=0;i<4;++i)e.after(-1,MeasuredRepeatCadence);
            check(e.s.backs==0,"volume down held across the session's end (three steps before, four after, at his cadence): the end screen stays");
            check(has(e.log,"goes on from before the session ended: dropped, the end screen stays"),"the log says each dropped step");
            e.still(1.0);e.after(-1,1.0);
            check(e.s.backs==1 && has(e.s.lines,"menu: the session ended: volume down goes back, as Go back does"),"released, then pressed again: goes back");
        }
        {
            End e;e.step(1,0.1);e.end();e.still(MeasuredRepeatDelay-0.1);
            e.after(1,MeasuredRepeatCadence);e.after(1,MeasuredRepeatCadence);e.after(1,1.0);
            check(e.s.backs==0,"volume up pressed 0.1 s before the end and held: iOS's repeats after it do not leave the end screen");
            e.after(1,1.0);check(e.s.backs==1,"a new press then goes back");
        }
        {
            End e;press(e.v,e.now,e.volume,1);press(e.v,e.now,e.volume,-1);hold(e.v,e.now,e.volume,1,3);
            check(e.m.view().page==Page::Brightness,"the bar");
            e.step(-1,1.0/3);e.step(-1,1.0/3);e.step(-1,0.2);e.end();e.still(1.0/3-0.2);
            e.after(-1,1.0/3);
            check(e.s.backs==0,"clicks on the bar at three a second across the end: the first after it is dropped (one touch)");
            e.after(-1,1.0/3);
            check(e.s.backs==1,"the second goes back (continuation 14, settled point 4)");
        }
        {
            End e;e.step(1,0.2);e.step(1,0.1);e.end();e.still(0.1);e.after(1,0.2);const int first=e.s.backs;e.after(1,0.2);
            check(first==0 && e.s.backs==1,"clicks of up at five a second across the end: the first after it is dropped, the second goes back (continuation 15: with the bound of 0.15 s, 0.2 s is no longer a repeat)");
        }
        for(const int direction:{-1,+1}) {
            // The reader's nine presses 0.33 s apart after the end, as a person waiting for the screen to go makes them.
            End e;if(direction<0){e.volume=0.95;e.v.start(e.volume,e.now);}e.step(direction,0.1);e.end();e.still(0.23);int at=0;
            for(int i=1;i<=9 && volumeRoom(e.volume,direction);++i){e.after(direction,0.33);if(e.s.backs && !at)at=i;}
            check(at==2,std::string("presses of ")+(direction<0?"down":"up")+" 0.33 s apart after the end: the second goes back (got "+std::to_string(at)+")");
        }
        {
            // The step that iOS made while the volume was not observed (between the last observation and the reading at the
            // end), and one observed before the reading and delivered after it.
            End e;e.volume+=Step;e.end();e.still(MeasuredRepeatDelay);e.after(1,0.1);
            check(e.s.backs==0,"a button that went down as the session ended, its first step read with the volume: its repeat does not leave the end screen");
            End f;const double before=f.now=1.0;f.now+=0.05;f.volume+=Step;f.end();f.v.changed(f.volume,before);f.now=before+MeasuredRepeatDelay;f.after(1,0.1);
            check(f.s.backs==0,"a step observed before the end, read with the volume and delivered after it: its repeat does not leave the end screen");
            End g;const double seen=g.now=1.0;g.now+=0.05;g.end();g.volume+=Step;g.v.changed(g.volume,seen);g.now=seen+MeasuredRepeatDelay;
            g.after(1,MeasuredRepeatCadence);g.after(1,MeasuredRepeatCadence);g.after(1,0.1);
            check(g.s.backs==0,"the same step not yet in the volume read at the end: nor do its repeats");
        }
        {
            End e;e.step(1,0.1);e.end();e.still(0.1);e.after(-1,1.0);
            check(e.s.backs==1,"volume up before the end, volume down after it: another button, a new touch, goes back");
            End f;press(f.v,f.now,f.volume,1);f.end();f.still(0.05);f.after(1,1.0);
            check(f.s.backs==1,"a press over before the end, a press after it: goes back at its first step");
            f.after(1,1.0);check(f.s.backs==1,"once");
        }
    }
    // 34. Continuation 14, settled point 1 (the second reading's F1): a phone that gives a set brightness back 30 ms late. Steps
    // 2 and 3 of a hold in one change set the brightness and read it in the same call; the answer is the one a phone without
    // the delay gives: the value before the touch, one level back, and no word of anyone moving it.
    for(const double lag:{0.0,0.03}) {
        const std::string phone=lag>0?"read 30 ms late":"read at once";
        const auto bar=[&](Fake& s,Menu& m,VolumeKeys& v,double& now,double& volume){ // The brightness page, the bar at 60%.
            s.screen=0.5;s.clock=&now;s.lag=lag;m.attach(&s);v.start(volume,now);press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);press(v,now,volume,1);
            return m.view().page==Page::Brightness && std::fabs(s.screen-0.6)<1e-9;};
        const auto apart=[&](VolumeKeys& v,double& now,double& volume,int steps,double wait){volume+=steps*Step;v.changed(volume,now);run(v,now,now+wait);};
        for(const int direction:{-1,+1}) {
            Fake s;Menu m;VolumeKeys v(m,nullptr);double now=0,volume=0.5;check(bar(s,m,v,now,volume),phone+": the bar at 60%");
            apart(v,now,volume,direction,MeasuredRepeatDelay);apart(v,now,volume,2*direction,MeasuredRepeatCadence);apart(v,now,volume,direction,1.2);
            check(std::fabs(s.screen-0.6)<1e-9 && m.view().page==(direction<0?Page::Main:Page::Brightness) && !has(s.lines,"outside the menu"),
                  phone+", steps 2 and 3 of a hold of "+(direction<0?"down":"up")+" in one change: 60% again, no \"moved outside\" line (got "+std::to_string(s.screen)+")");
        }
        {
            // The clicks themselves 3 ms apart: each steps from what the menu set.
            Fake s;Menu m;VolumeKeys v(m,nullptr);double now=0,volume=0.5;bar(s,m,v,now,volume);
            press(v,now,volume,-1);m.keyDown(Way::Controller,Key::Down,now);m.keyUp(Way::Controller,Key::Down,now+=0.003);m.keyDown(Way::Controller,Key::Down,now);m.keyUp(Way::Controller,Key::Down,now+=0.003);
            check(std::fabs(s.screen-0.3)<1e-9 && !has(s.lines,"outside the menu"),phone+", three clicks of down, the last two 3 ms apart: 30% (got "+std::to_string(s.screen)+")");
        }
        {
            Fake s;Menu m;VolumeKeys v(m,nullptr);double now=0,volume=0.5;bar(s,m,v,now,volume);
            volume-=Step;v.changed(volume,now);now+=0.01;m.suspend(Cause::Ended,"the tracked session ended");m.giveBack("the tracked session ended");
            check(std::fabs(s.screen-0.5)<1e-9 && has(s.lines,"menu: the brightness is given back to 50% (the tracked session ended)"),
                  phone+", the session ends 10 ms after a click: the person's own 50% is given back (got "+std::to_string(s.screen)+")");
        }
        {
            Fake s;Menu m;VolumeKeys v(m,nullptr);double now=0,volume=0.5;bar(s,m,v,now,volume);
            volume-=Step;v.changed(volume,now);now+=0.01;s.late.clear();s.screen=0.25;m.giveBack("the tracked session ended");
            check(std::fabs(s.screen-0.25)<1e-9 && has(s.lines,"menu: the brightness is left at 25%"),phone+", moved to 25% 10 ms after a click, then the session ends: 25% is left (got "+std::to_string(s.screen)+")");
        }
        {
            // The reader's F10: a controller's click between the touch's two clicks is the controller's.
            Fake s;Menu m;VolumeKeys v(m,nullptr);double now=0,volume=0.5;bar(s,m,v,now,volume);
            apart(v,now,volume,-1,0.1);m.keyDown(Way::Controller,Key::Up,now);run(v,now,now+0.1);m.keyUp(Way::Controller,Key::Up,now);run(v,now,now+MeasuredRepeatDelay-0.2);
            apart(v,now,volume,-1,MeasuredRepeatCadence);apart(v,now,volume,-1,1.2);
            check(std::fabs(s.screen-0.7)<1e-9 && m.view().page==Page::Main,phone+", a controller's click of up between a hold's two clicks: its tenth stays, 60% to 70% (got "+std::to_string(s.screen)+")");
        }
    }
    // 35. Continuation 14, settled point 2 (F2): a click, then a hold that begins at the distance of iOS's first repeat: the click
    // stays and only the hold's own two clicks are taken back; clicks at three a second stay clicks, also before a hold.
    {
        const auto walk=[&](int direction,int clicks,double apart,bool holds,double rate){
            Fake s;s.screen=0.5;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
            press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);press(v,now,volume,1);
            for(int i=0;i<clicks;++i){volume+=direction*Step/2;v.changed(volume,now);run(v,now,now+apart);}
            if(holds)for(int i=0;i<6;++i){if(i)run(v,now,now+(i==1?MeasuredRepeatDelay:rate));volume+=direction*Step/2;v.changed(volume,now);}
            run(v,now,now+1.2);
            return std::pair{s.screen,m.view().page};
        };
        for(const double apart:{0.31,0.32,0.36,0.41}) {
            const auto [down,page]=walk(-1,1,apart,true,MeasuredRepeatCadence);
            check(std::fabs(down-0.5)<1e-9 && page==Page::Main,"from 60%, a click of down, then a hold of down "+std::to_string(static_cast<int>(std::lround(apart*1000)))+" ms later: 50%, one level back (got "+std::to_string(down)+", "+pageName(page)+")");
            const auto [up,bar]=walk(+1,1,apart,true,MeasuredRepeatCadence);
            check(std::fabs(up-0.7)<1e-9 && bar==Page::Brightness,"the same with up: 70%, the bar stays (got "+std::to_string(up)+")");
        }
        const auto [three,page]=walk(-1,3,1.0/3,true,MeasuredRepeatCadence);
        check(std::fabs(three-0.3)<1e-9 && page==Page::Main,"three clicks of down at three a second, then a hold: 60% to 30%, one level back (got "+std::to_string(three)+")");
        const auto [five,stays]=walk(-1,5,1.0/3,false,0);
        check(std::fabs(five-0.1)<1e-9 && stays==Page::Brightness,"five clicks of down at three a second: 60% to 10%, the page stays (got "+std::to_string(five)+")");
        // Settled points 2 and 3 together: the hold after a click with its repeats 130 ms apart (190 ms, round 14's other row, is
        // past the bound since continuation 15: case 42 says what a person sees then).
        for(const double rate:{0.13}) {
            const auto [level,back]=walk(-1,1,0.36,true,rate);
            check(std::fabs(level-0.5)<1e-9 && back==Page::Main,"a click, then a hold 360 ms later whose repeats come "+std::to_string(static_cast<int>(std::lround(rate*1000)))+" ms apart: 50%, one level back (got "+std::to_string(level)+", "+pageName(back)+")");
        }
    }
    // 36. Continuation 14, settled point 3 (F9): a repeat delivered 130 ms after the one before is the same hold, both
    // directions, on the brightness page and on the main page; continuation 15, settled point 3: the bound is 0.15 s, 145 ms is
    // still inside it (outside: case 42).
    for(const double late:{0.13,0.145})for(const int direction:{-1,+1}) {
        const std::string name=std::string(direction<0?"down":"up")+" with a gap of "+std::to_string(static_cast<int>(std::lround(late*1000)))+" ms";
        const auto held=[&](VolumeKeys& v,double& now,double& volume){
            for(const double wait:{0.0,MeasuredRepeatDelay,MeasuredRepeatCadence,MeasuredRepeatCadence,late,MeasuredRepeatCadence,late,MeasuredRepeatCadence}){run(v,now,now+wait);volume+=direction*Step/2;v.changed(volume,now);}
            run(v,now,now+1.2);};
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);press(v,now,volume,1);log.clear();
        held(v,now,volume);
        check(std::count(log.begin(),log.end(),"volume: a click of "+std::string(direction<0?"down":"up")+" on the brightness page (step 1 of its touch)")==1
              && m.view().page==(direction<0?Page::Main:Page::Brightness) && std::fabs(s.screen-0.6)<1e-9,"on the brightness page, a hold of "+name+": one hold (got "+std::to_string(s.screen)+", "+pageName(m.view().page)+")");
        Fake f;Menu mf;mf.attach(&f);std::vector<std::string> lines;VolumeKeys vf(mf,[&](const std::string& l){lines.push_back(l);});now=0;volume=0.5;vf.start(volume,now);
        press(vf,now,volume,1);held(vf,now,volume);
        check(std::count(lines.begin(),lines.end(),std::string("volume: a hold of ")+(direction<0?"down":"up"))==1 && !mf.open() && f.recenters==(direction<0?0:1),
              "on the main page, a hold of "+name+": one hold (the menu closed, "+std::to_string(f.recenters)+" recenter)");
    }
    // 37. Continuation 14, settled point 5 (F8): the first click after an outside change steps from the screen as it is.
    for(const int direction:{-1,+1}) {
        Fake s;s.screen=0.5;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);press(v,now,volume,1);
        s.screen=0.25;press(v,now,volume,direction);
        check(std::fabs(s.screen-(direction<0?0.2:0.3))<1e-9 && std::fabs(m.view().brightness-s.screen)<1e-9,std::string("the bar at 60%, the screen moved to 25%, a press of ")+(direction<0?"down: 20%":"up: 30%")+" (got "+std::to_string(s.screen)+")");
        check(m.ownBrightness() && std::fabs(*m.ownBrightness()-0.25)<1e-9 && has(s.lines,"menu: the brightness was moved to 25% outside the menu"),"25% is the brightness given back at the end, and the log says it");
    }
    // 38. A hold the menu does not take, because the controller's key went down after the touch's first click: its click is still
    // taken back, and nothing else happens (continuation 14, settled point 1).
    {
        Fake s;s.screen=0.5;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);press(v,now,volume,1);
        volume-=Step/2;v.changed(volume,now);run(v,now,now+0.1);m.keyDown(Way::Controller,Key::Up,now);run(v,now,now+MeasuredRepeatDelay-0.1);
        for(int i=0;i<3;++i){volume-=Step/2;v.changed(volume,now);run(v,now,now+MeasuredRepeatCadence);}
        check(m.view().page==Page::Brightness && std::fabs(s.screen-0.6)<1e-9,"a hold of down while the controller's up is down: not taken, its one click taken back (got "+std::to_string(s.screen)+")");
    }
    // 39. The other button ends a touch at once. Two steps at the first repeat's distance are then two presses (continuation 16:
    // no third step told a hold; one hold until then), told in their order before the other button's own.
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);s.lines.clear();
        volume+=Step;v.changed(volume,now);run(v,now,now+0.33);volume+=Step;v.changed(volume,now);run(v,now,now+0.1);
        check(s.recenters==0 && s.lines.empty(),"two steps of up 0.33 s apart, 0.1 s after the second: not told yet");
        volume-=Step;v.changed(volume,now);
        check(s.recenters==0 && s.lines.size()==2 && s.lines[0]=="menu: up (main, brightness marked)" && s.lines[1]=="menu: up (main, recenter marked)","volume down then: two presses of up at once, no recenter");
        run(v,now,now+1.2);check(m.view().marked==Entry::Brightness,"and the press of down after its wait");
    }
    // A person's touches on the phone's numbers: a button held for LENGTH seconds gives its first step, the first repeat
    // MeasuredRepeatDelay later and then one every MeasuredRepeatCadence; at the top or the bottom iOS sends no change.
    const auto step=[](VolumeKeys& v,double now,double& volume,int direction,double size){
        const double next=std::clamp(volume+direction*size,0.0,1.0);if(std::fabs(next-volume)<1e-9)return;volume=next;v.changed(volume,now);};
    const auto heldFor=[&](VolumeKeys& v,double& now,double& volume,int direction,double length,double size=Step){
        const double down=now;step(v,now,volume,direction,size);
        for(double at=MeasuredRepeatDelay;at<=length+1e-9;at+=MeasuredRepeatCadence){run(v,now,down+at);step(v,now,volume,direction,size);}
        run(v,now,std::max(now,down+length));run(v,now,now+0.7);};
    const auto clicked=[&](VolumeKeys& v,double& now,double& volume,int direction,double size=Step){step(v,now,volume,direction,size);run(v,now,now+0.7);};
    // 40. Continuation 15, settled point 1 (R1; the main session's B1 and B2): opening the brightness page with a hold of up
    // fills the volume, and a press of up is then not seen there: the page says so when it shows, wherever that hold began and
    // however long it was. What the sentence tells (hold down, press down four times, open Brightness again; twice until continuation 16, case 48) makes the room.
    for(const double from:{0.3,0.5,0.7})for(const double length:{0.6,0.8,1.0}) {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=from;v.start(volume,now);
        clicked(v,now,volume,1);clicked(v,now,volume,-1);
        bool opened=false,told=true;
        s.shown.clear();heldFor(v,now,volume,1,length);
        for(const auto& w:s.shown)opened=opened || w.page==Page::Brightness;
        const bool top=volume>=1-1e-6;
        if(top)told=m.view().notice==Notice::BarUpNotSeen && v.notice()==Notice::BarUpNotSeen;
        else told=m.view().notice==Notice::None;
        char what[200];std::snprintf(what,sizeof(what),"from %.1f, Brightness opened by a hold of up of %.1f s: the volume at %.4f, the page's notice \"%s\"",from,length,volume,noticeName(m.view().notice));
        check(opened && m.view().page==Page::Brightness && told,what);
        if(!top)continue;
        const double before=s.screen;clicked(v,now,volume,1);
        check(std::fabs(s.screen-before)<1e-9,"   a press of up there is not seen: the bar stays");
        heldFor(v,now,volume,-1,length);const bool back=m.view().page==Page::Main && m.view().marked==Entry::Brightness;
        for(int i=0;i<4;++i)clicked(v,now,volume,-1);
        heldFor(v,now,volume,1,length);
        const bool again=m.view().page==Page::Brightness && v.notice()==Notice::None;clicked(v,now,volume,1);
        check(back && again && std::fabs(s.screen-before-0.1)<1e-9,"   as the notice says: a hold of down back, down four times, Brightness opened again: no notice, and a press of up raises the bar (got "+std::to_string(s.screen)+")");
    }
    {
        // B1: 14/16, up, down, a hold of up of two steps. B2: from 2/16, then clicks of down to the bottom.
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});double now=0,volume=14*Step;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,2);
        check(volume>1-1e-9 && m.view().page==Page::Brightness && m.view().notice==Notice::BarUpNotSeen,std::string("B1, the brightness page reached at the top of the volume: volume up is not seen, said there (got \"")+noticeName(m.view().notice)+"\")");
        Fake f;Menu n;n.attach(&f);VolumeKeys w(n,nullptr);now=0;volume=2*Step;w.start(volume,now);
        press(w,now,volume,1);press(w,now,volume,-1);hold(w,now,volume,1,3);std::string said;
        for(int i=0;i<5;++i){press(w,now,volume,-1);said+=std::string(i?", ":"")+noticeName(n.view().notice);}
        check(volume<1e-9 && n.view().page==Page::Brightness && n.view().notice==Notice::BarDownNotSeen,"B2, clicks of down to the bottom of the volume: volume down is not seen, said there (after each click: "+said+")");
        n.keyDown(Way::Controller,Key::Down,now);run(w,now,now+0.6);n.keyUp(Way::Controller,Key::Down,now);
        check(n.view().page==Page::Main,"and a controller goes back from there, as the notice says");
    }
    // 41. Continuation 15, settled point 4 (the main session's M1 and M3, the menu closed too): a press, then a hold of the same
    // button at the distance of iOS's first repeat: the press is a press and the hold is a hold, on every page. The time each is
    // told is printed: the press's own, and the hold's from its first step.
    for(const double apart:{0.31,0.32,0.36,0.41}) {
        const std::string gap=std::to_string(static_cast<int>(std::lround(apart*1000)))+" ms apart";
        const auto walk=[&](bool open,int before,int direction,Fake& s,Menu& m,std::vector<std::string>& lines){
            m.attach(&s);double now=0,volume=0.5;double began=0;VolumeKeys v(m,[&](const std::string& l){
                if(l=="volume: a press of up" || l=="volume: a press of down" || l=="volume: a hold of up" || l=="volume: a hold of down")
                    lines.push_back(l.substr(8)+" "+std::to_string(static_cast<int>(std::lround((now-began)*1000)))+" ms after the first step");});
            v.start(volume,now);if(open)press(v,now,volume,1);if(before)press(v,now,volume,before);
            lines.clear();s.lines.clear();began=now;
            volume+=direction*Step;v.changed(volume,now);run(v,now,now+apart);
            hold(v,now,volume,direction,6);return lines.empty()?std::string():lines[0]+(lines.size()>1?", "+lines[1]:"");};
        const auto acts=[](const Fake& s){std::string a;for(const auto& l:s.lines)a+=(a.empty()?"":"; ")+l;return a;};
        {
            Fake s;Menu m;std::vector<std::string> lines;const auto when=walk(true,-1,1,s,m,lines);
            check(s.recenters==1 && !m.open() && s.lines.size()==2 && s.lines[0]=="menu: up (main, recenter marked)" && s.lines[1].rfind("menu: recenter chosen",0)==0,
                  "M1, Brightness marked, a press of up, then a hold of up, "+gap+": up, then recenter once, the menu stays closed ("+when+"; "+acts(s)+")");
        }
        {
            Fake s;Menu m;std::vector<std::string> lines;const auto when=walk(true,0,-1,s,m,lines);
            check(!m.open() && s.recenters==0 && s.lines.size()==2 && s.lines[0]=="menu: down (main, brightness marked)" && s.lines[1].rfind("menu: closed with a hold of down",0)==0,
                  "M3, the menu open, a press of down, then a hold of down, "+gap+": the mark moves, the menu closes and stays closed ("+when+"; "+acts(s)+")");
        }
        {
            Fake s;Menu m;std::vector<std::string> lines;const auto when=walk(false,0,1,s,m,lines);
            check(s.recenters==1 && !m.open() && s.lines.size()==2 && s.lines[0].rfind("menu: opened with up",0)==0 && s.lines[1].rfind("menu: recenter chosen",0)==0,
                  "the menu closed, a press of up, then a hold of up, "+gap+": opened, then recenter once ("+when+"; "+acts(s)+")");
        }
    }
    {
        // What stays as it was, and what waiting costs. A held button's third step (62 ms after its second) comes before
        // HoldSeconds, so its hold acts at 0.5 s as before. Two steps and nothing after (a button let go between its first repeat
        // and the next, or two presses 0.36 s apart: the same two steps) are two presses since continuation 16. At an end of the
        // range no third step can come, so there two steps are a hold, at 0.5 s.
        const auto acted=[&](double from,int steps,double apart){
            Fake s;Menu m;m.attach(&s);double now=0,volume=from,at=-1,began=0;VolumeKeys v(m,[&](const std::string& l){if(at<0 && l=="volume: a hold of up")at=now-began;});
            v.start(volume,now);press(v,now,volume,-1);began=now;
            for(int i=0;i<steps;++i){if(i)run(v,now,now+(i==1?apart:MeasuredRepeatCadence));volume+=Step;v.changed(volume,now);}
            run(v,now,now+1.5);return std::pair{at,s.recenters};};
        const auto [three,once]=acted(0.5,3,0.362);
        check(once==1 && three>=HoldSeconds-1e-6 && three<HoldSeconds+0.02,"a hold of three steps: acts "+std::to_string(static_cast<int>(std::lround(three*1000)))+" ms after its first step, as before");
        const auto [two,chosen]=acted(0.5,2,0.362);
        check(chosen==0 && two<0,"two steps 0.362 s apart and nothing after: no hold, nothing recentered (round 14: a hold at 500 ms, round 15: at 830 ms)");
        const auto [top,atTop]=acted(1-Step,2,0.362);
        check(atTop==1 && top>=HoldSeconds-1e-6 && top<HoldSeconds+0.02,"a hold that reaches the top with its second step: "+std::to_string(static_cast<int>(std::lround(top*1000)))+" ms, as before");
        // Three clicks, the third sooner than iOS repeats after the second (0.2 s) and later than a next repeat: three presses.
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);press(v,now,volume,1);
        for(const double wait:{0.0,0.36,0.2}){run(v,now,now+wait);volume-=Step;v.changed(volume,now);}
        run(v,now,now+1.2);
        check(m.open() && m.view().marked==Entry::Brightness && s.recenters==0,"the menu open, three presses of down 0.36 s and 0.20 s apart: three presses, the mark on Brightness");
    }
    // 42. Continuation 15, settled point 3 (R3): the bound of a late repeat is 0.15 s. The reader's four sequences on the bar, and
    // what a hold with a repeat later than the bound does (the bound's cost, kept as a statement).
    {
        const auto bar=[&](int direction,const std::vector<double>& waits,double holdAfter){ // From the bar at 60 %.
            Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
            press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);press(v,now,volume,1);
            step(v,now,volume,direction,Step/2);
            for(const double wait:waits){run(v,now,now+wait);step(v,now,volume,direction,Step/2);}
            if(holdAfter>0){run(v,now,now+holdAfter);for(int i=0;i<6;++i){if(i)run(v,now,now+(i==1?MeasuredRepeatDelay:MeasuredRepeatCadence));step(v,now,volume,direction,Step/2);}}
            run(v,now,now+1.2);return std::pair{s.screen,m.view().page};};
        const auto said=[](std::pair<double,Page> r){return std::to_string(static_cast<int>(std::lround(r.first*100)))+"%, "+pageName(r.second);};
        const auto three=bar(-1,{0.36,0.19},0);
        check(std::fabs(three.first-0.3)<1e-9 && three.second==Page::Brightness,"three clicks of down 0.36 and 0.19 s apart, from 60%: 30%, the page stays (got "+said(three)+")");
        const auto four=bar(-1,{0.25,0.32,0.20},0);
        check(std::fabs(four.first-0.2)<1e-9 && four.second==Page::Brightness,"four clicks of down 0.25, 0.32 and 0.20 s apart: 20%, the page stays (got "+said(four)+")");
        const auto up=bar(+1,{0.33,0.18,0.30},0);
        check(std::fabs(up.first-1.0)<1e-9 && up.second==Page::Brightness,"four clicks of up 0.33, 0.18 and 0.30 s apart: 100% (got "+said(up)+")");
        const auto later=bar(-1,{0.33},0.16);
        check(std::fabs(later.first-0.4)<1e-9 && later.second==Page::Main,"two clicks of down 0.33 s apart, then a hold 0.16 s later: 40%, one level back (got "+said(later)+")");
        // Not separable: a third step 0.15 s after the second is where a held button's late repeat may come (the bound), so the two
        // clicks and the hold's first step are read as one held button. It is said here as it is, not as a person means it.
        const auto at=bar(-1,{0.33},0.15);
        std::printf("STATEMENT: two clicks of down 0.33 s apart, then a hold 0.15 s later (a person means 40%%, one level back): %s\n",said(at).c_str());
        for(const double late:{0.155,0.19})for(const int direction:{-1,+1})for(const bool onBar:{true,false}) {
            Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});double now=0,volume=0.5;v.start(volume,now);
            press(v,now,volume,1);if(onBar){press(v,now,volume,-1);hold(v,now,volume,1,3);press(v,now,volume,1);}
            log.clear();s.lines.clear();
            for(const double wait:{0.0,MeasuredRepeatDelay,MeasuredRepeatCadence,MeasuredRepeatCadence,late,MeasuredRepeatCadence,MeasuredRepeatCadence}){run(v,now,now+wait);step(v,now,volume,direction,Step/2);}
            run(v,now,now+1.2);
            int touches=0;for(const auto& l:log)touches+=l.rfind("volume: a hold of",0)==0 || l.find("a hold, its clicks taken back")!=std::string::npos;
            std::string acts;for(const auto& l:s.lines)acts+=(acts.empty()?"":"; ")+l;
            check(touches==2,std::string("a hold of ")+(direction<0?"down":"up")+(onBar?" on the bar":" on the main page")+" with one repeat "+std::to_string(static_cast<int>(std::lround(late*1000)))
                  +" ms late, past the bound: two touches; a person sees: "+acts);
        }
    }
    // 43. Continuation 15, settled point 5 (R5), as continuation 16 changed it (BrightnessSettle). A value set from outside that equals the
    // one the menu wrote over is the person's 0.5 s after the write; at 0.05 s it may be the phone's late read, and is not.
    {
        const auto bar=[&](Fake& s,Menu& m,VolumeKeys& v,double& now,double& volume){m.attach(&s);v.start(volume,now);press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);press(v,now,volume,1);};
        Fake s;Menu m;VolumeKeys v(m,nullptr);double now=0,volume=0.5;bar(s,m,v,now,volume);
        volume-=Step/2;v.changed(volume,now);run(v,now,now+0.5);s.screen=0.6;run(v,now,now+0.1); // 60% to 50%; then someone sets 60%.
        check(std::fabs(m.view().brightness-0.6)<1e-9 && m.ownBrightness() && std::fabs(*m.ownBrightness()-0.6)<1e-9,"60% set from outside 0.5 s after the menu went from 60% to 50%: the person's (got the bar at "+std::to_string(m.view().brightness)+")");
        m.giveBack("the tracked session ended");check(std::fabs(s.screen-0.6)<1e-9,"and left at the end");
        // The same with no read of the menu's 50% between: 60% is set before the next poll. For BrightnessSettle that read
        // may be a late one, and the person's own stays what it was; then it is the screen's.
        Fake q;Menu o;VolumeKeys u(o,nullptr);now=0;volume=0.5;bar(q,o,u,now,volume);
        volume-=Step/2;u.changed(volume,now);const double set=now;q.screen=0.6;run(u,now,set+0.05);
        check(std::fabs(o.view().brightness-0.5)<1e-9,"60% set from outside at once after the write, read 0.05 s after it: not told from a late read yet, the bar at 50%");
        run(u,now,set+0.7);
        check(std::fabs(o.view().brightness-0.6)<1e-9 && o.ownBrightness() && std::fabs(*o.ownBrightness()-0.6)<1e-9,"0.7 s after it: the person's, the bar at 60% (got "+std::to_string(o.view().brightness)+")");
        Fake l;Menu n;VolumeKeys w(n,nullptr);now=0;volume=0.5;l.clock=&now;l.lag=0.06;bar(l,n,w,now,volume);l.lines.clear();
        volume-=Step/2;w.changed(volume,now);const double wrote=now;run(w,now,wrote+0.05);
        check(std::fabs(l.brightness()-0.6)<1e-9 && std::fabs(n.view().brightness-0.5)<1e-9 && n.ownBrightness() && std::fabs(*n.ownBrightness()-0.5)<1e-9,"a phone that still reads 60% 0.05 s after the menu set 50%: not the person's, the bar at 50%");
        run(w,now,wrote+1.0);check(std::fabs(n.view().brightness-0.5)<1e-9 && !has(l.lines,"outside the menu"),"nor afterwards");
    }
    // 44. Continuation 15, settled point 6 (R6): while the brightness page is shown its number and its bar follow the screen's
    // brightness as it is read; the log says a move once.
    for(const int direction:{-1,+1}) {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);press(v,now,volume,1);s.lines.clear();
        s.screen=0.62;run(v,now,now+1.0/60);
        check(std::fabs(m.view().brightness-0.62)<1e-9 && !s.shown.empty() && std::fabs(s.shown.back().brightness-0.62)<1e-9,"the bar at 60%, the screen moved to 62%: the page says 62% at the next poll (got "+std::to_string(m.view().brightness)+")");
        run(v,now,now+1.0);
        check(std::count_if(s.lines.begin(),s.lines.end(),[](const std::string& l){return l.find("was moved to 62% outside the menu")!=std::string::npos;})==1,"the log says the move once");
        volume+=direction*Step;v.changed(volume,now);
        check(std::fabs(s.screen-(direction<0?0.6:0.7))<1e-9 && std::fabs(m.view().brightness-s.screen)<1e-9,std::string("then a press of ")+(direction<0?"down: 60%":"up: 70%")+" (got "+std::to_string(s.screen)+")");
    }
    {
        // A hold's clicks taken back are seen gone at that step, not at the next poll (which would show the bar too, since the page
        // follows the screen).
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);press(v,now,volume,1);
        for(const double wait:{0.0,MeasuredRepeatDelay,MeasuredRepeatCadence}){run(v,now,now+wait);volume+=Step/2;if(wait==MeasuredRepeatCadence)s.shown.clear();v.changed(volume,now);}
        check(!s.shown.empty() && std::fabs(s.shown.back().brightness-0.6)<1e-9,"a hold of up on the bar: the bar is back at 60% with the hold's third step itself");
    }
    {
        // A slider moved for a second, or automatic brightness: the page follows it, the log has one line for the move, a second
        // move its own; before the menu changed anything the page follows and nothing is logged.
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);s.lines.clear();
        s.screen=0.33;run(v,now,now+0.1);check(std::fabs(m.view().brightness-0.33)<1e-9 && s.lines.empty() && !m.ownBrightness(),"moved before the menu changed anything: the page says 33%, nothing logged");
        press(v,now,volume,1);s.lines.clear();const auto moved=[&]{return std::count_if(s.lines.begin(),s.lines.end(),[](const std::string& l){return l.find("outside the menu")!=std::string::npos;});};
        for(int i=1;i<=60;++i){s.screen=0.4+i*0.005;run(v,now,now+1.0/60);}
        check(std::fabs(m.view().brightness-0.7)<1e-9,"a slider moved from 40% to 70% in a second: the page follows it to 70% (got "+std::to_string(m.view().brightness)+")");
        run(v,now,now+0.5);check(moved()==1,"one line for it (got "+std::to_string(moved())+")");check(has(s.lines,"was moved to 70% outside the menu") && m.ownBrightness() && std::fabs(*m.ownBrightness()-0.7)<1e-9,"with where it ended");
        s.screen=0.2;run(v,now,now+0.5);check(moved()==2 && std::fabs(m.view().brightness-0.2)<1e-9,"a second move: a second line");
    }
    // 45. Continuation 16, settled point 2 (the reader's lag probe): the person's own brightness is what is given back at the end,
    // however late the screen gives a set value back, and with a value half way read meanwhile. Three presses of up from 50%.
    struct Lag { double seconds;bool halfway; };
    for(const Lag lag:{Lag{0.05,false},Lag{0.15,false},Lag{0.3,false},Lag{0.5,false},Lag{0.3,true},Lag{0.5,true}})for(const double pace:{0.25,0.7,1.2})for(const double wait:{0.01,1.2}) {
        Fake s;s.clock=nullptr;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);
        s.clock=&now;s.lag=lag.seconds;s.halfway=lag.halfway;s.lines.clear();
        for(int i=0;i<3;++i){if(i)run(v,now,now+pace);volume+=Step/2;v.changed(volume,now);}
        run(v,now,now+wait);
        char what[200];std::snprintf(what,sizeof(what),"a set value read back %.0f ms late%s, three presses of up %.2f s apart from 50%%, the session ends %.2f s after the last",lag.seconds*1000,lag.halfway?", with one half way":"",pace,wait);
        check(m.view().page==Page::Brightness && std::fabs(m.view().brightness-0.8)<1e-9 && s.set.size()==3 && std::fabs(s.set.back()-0.8)<1e-9,std::string(what)+": 80%, no click lost (got "+std::to_string(m.view().brightness)+")");
        m.giveBack("the tracked session ended");
        check(std::fabs(s.screen-0.5)<1e-9 && !has(s.lines,"outside the menu") && !has(s.lines,"is left at"),"   the person's own 50% is given back, no word of a move outside (got "+std::to_string(s.screen)+")");
        // The log's measurement: one line for each set, and nothing else about it.
        check(std::count_if(s.lines.begin(),s.lines.end(),[](const std::string& l){return l.rfind("menu: brightness set to ",0)==0;})==3,"   one line in the log for each of the three sets");
    }
    {
        // What the line says: the milliseconds to the first read of the value, and each other value read before it.
        for(const bool halfway:{false,true}) {
            Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
            press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);
            s.clock=&now;s.lag=0.3;s.halfway=halfway;s.lines.clear();press(v,now,volume,1);
            std::string line;for(const auto& l:s.lines)if(l.rfind("menu: brightness set to ",0)==0)line=l;
            int read=0;const bool form=std::sscanf(line.c_str(),"menu: brightness set to 60%%: read back after %d ms",&read)==1;
            check(form && read>=300 && read<=320 && line.find(halfway?"; read before that: 50%, 55%":"; read before that: 50%")!=std::string::npos && (halfway || line.find("55%")==std::string::npos),"the log measures the read-back: \""+line+"\"");
        }
        // A screen that never gives it back is said too.
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);s.clock=&now;s.lag=9;s.lines.clear();press(v,now,volume,1);run(v,now,now+1.5);
        check(has(s.lines,"menu: brightness set to 60%: not read back in 2000 ms; read before that: 50%"),"a value not read back in 2 s: said");
    }
    {
        // A real move from outside, on a phone that reads back 0.3 s late: followed at the next poll, the person's own, said once;
        // also while the menu's last value has not been read back yet. And a move to a value on the way cannot be told apart: the
        // person's own stays, and the screen's value is taken when the menu's write is settled (0.6 s).
        for(const double after:{0.1,1.2}) {
            Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
            press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);s.clock=&now;s.lag=0.3;s.lines.clear();
            volume+=Step;v.changed(volume,now);run(v,now,now+after);s.late.clear();s.screen=0.25;run(v,now,now+1.0/60);
            check(std::fabs(m.view().brightness-0.25)<1e-9 && m.ownBrightness() && std::fabs(*m.ownBrightness()-0.25)<1e-9,"moved to 25% from outside "+std::to_string(static_cast<int>(after*1000))+" ms after a click: followed at the next poll, the person's own");
            run(v,now,now+1.0);
            check(std::count_if(s.lines.begin(),s.lines.end(),[](const std::string& l){return l.find("outside the menu")!=std::string::npos;})==1,"   said once");
        }
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);volume+=Step;v.changed(volume,now);const double wrote=now;s.screen=0.55;run(v,now,wrote+0.5);
        check(m.ownBrightness() && std::fabs(*m.ownBrightness()-0.5)<1e-9 && std::fabs(m.view().brightness-0.6)<1e-9,"moved to 55% while the menu goes from 50% to 60%: cannot be told from a value on the way, the person's own stays 50%");
        run(v,now,wrote+0.7);
        check(m.ownBrightness() && std::fabs(*m.ownBrightness()-0.55)<1e-9 && std::fabs(m.view().brightness-0.55)<1e-9,"   still there when the write is settled: followed");
    }
    {
        // The menu's 60% is read only after a move from outside (25%): it is still the menu's and never the person's own.
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);s.lines.clear();
        volume+=Step;v.changed(volume,now);s.screen=0.25;run(v,now,now+0.1);s.screen=0.6;run(v,now,now+0.2);
        check(m.ownBrightness() && std::fabs(*m.ownBrightness()-0.25)<1e-9 && std::fabs(m.view().brightness-0.6)<1e-9,"moved to 25% from outside, then the menu's own 60% read late: the bar at 60%, the person's own stays 25% (got "+std::to_string(m.ownBrightness().value_or(-1))+")");
        m.giveBack("the tracked session ended");check(std::fabs(s.screen-0.25)<1e-9,"   and 25% is given back");
    }
    {
        // A value set just before the page is left is measured all the same.
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);s.clock=&now;s.lag=0.3;s.lines.clear();
        m.keyDown(Way::Controller,Key::Up,now);m.keyUp(Way::Controller,Key::Up,now+0.01);m.suspend(Cause::Picture,"the picture stopped");
        run(v,now,now+0.5);check(!m.open() && has(s.lines,"menu: brightness set to 60%: read back after 3"),"set to 60% and the page closed at once: the line in the log comes all the same");
    }
    {
        // The timer held up (the app's main thread was busy) while three steps came at the first repeat's distance: a step decides by its
        // own time, so a press, then a hold is still that.
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});double volume=0.5;v.start(volume,0);
        for(const double at:{1.0,1.362,1.724,1.786,1.848}){volume+=Step;v.changed(volume,at);}
        double now=1.848;run(v,now,now+1.2);
        check(std::count(log.begin(),log.end(),"volume: a press of up")==1 && std::count(log.begin(),log.end(),"volume: a hold of up")==1 && s.recenters==1,"a press, then a hold 0.362 s later, no tick between the steps: one press, one hold (got "
              +std::to_string(std::count(log.begin(),log.end(),"volume: a press of up"))+" and "+std::to_string(std::count(log.begin(),log.end(),"volume: a hold of up"))+")");
    }
    // What a person did, seen from outside: the page, the mark, the bar, what was recentered.
    enum class From { Closed, Recenter, Brightness, Bar };
    struct Seen { Page page;Entry marked;double bar;int recenters;std::vector<double> holds,presses;double volume; };
    const auto walk=[&](From from,int direction,const std::vector<double>& waits,double start=0.5,double size=Step/2){
        Fake s;Menu m;m.attach(&s);double now=0,volume=0.5,began=0;Seen seen{};bool on=false;
        VolumeKeys v(m,[&](const std::string& l){if(!on)return;
            if(l.rfind("volume: a hold of ",0)==0 && l.find("seen")==std::string::npos)seen.holds.push_back(now-began);
            if(l.rfind("volume: a press of ",0)==0)seen.presses.push_back(now-began);});
        v.start(volume,now);
        if(from!=From::Closed)press(v,now,volume,1);
        if(from==From::Brightness || from==From::Bar)press(v,now,volume,-1);
        if(from==From::Bar){hold(v,now,volume,1,3);press(v,now,volume,1);}
        volume=start;v.start(volume,now,"the test reads the volume again");on=true;began=now;
        for(const double wait:waits){run(v,now,now+wait);volume=std::clamp(volume+direction*size,0.0,1.0);v.changed(volume,now);}
        run(v,now,now+1.2);
        seen.page=m.view().page;seen.marked=m.view().marked;seen.bar=m.view().brightness;seen.recenters=s.recenters;seen.volume=volume;return seen;};
    const auto alike=[](const Seen& a,const Seen& b){return a.page==b.page && a.marked==b.marked && (a.page!=Page::Brightness || std::fabs(a.bar-b.bar)<1e-9) && a.recenters==b.recenters;};
    const auto says=[](const Seen& a){return std::string(pageName(a.page))+(a.page==Page::Main?std::string(", ")+entryName(a.marked)+" marked":a.page==Page::Brightness?", "+std::to_string(static_cast<int>(std::lround(a.bar*100)))+"%":std::string())+", "+std::to_string(a.recenters)+" recentered";};
    const std::pair<From,const char*> places[]={{From::Closed,"the menu closed"},{From::Recenter,"Recenter marked"},{From::Brightness,"Brightness marked"},{From::Bar,"the bar at 60%"}};
    const auto holdSteps=[](int n,double first=MeasuredRepeatDelay){std::vector<double> w{0};for(int i=1;i<n;++i)w.push_back(i==1?first:MeasuredRepeatCadence);return w;};
    // 46. Continuation 16, settled point 3: presses at an even pace are presses. Each row does what the same presses 1.2 s apart
    // do, which select, close and recenter nothing.
    for(const auto& [from,place]:places)for(const int direction:{+1,-1})for(const int n:{2,3,4}) {
        std::vector<double> slow(static_cast<std::size_t>(n),1.2);slow[0]=0;const Seen meant=walk(from,direction,slow);
        check(meant.recenters==0 && meant.page==(from==From::Bar?Page::Brightness:Page::Main) && meant.holds.empty(),std::string(place)+", "+std::to_string(n)+" presses of "+(direction>0?"up":"down")+" 1.2 s apart: "+says(meant));
        for(const double pace:{0.25,0.30,0.33,0.36,0.40,0.43,0.50}) {
            std::vector<double> waits(static_cast<std::size_t>(n),pace);waits[0]=0;const Seen got=walk(from,direction,waits);
            char gap[16];std::snprintf(gap,sizeof(gap),"%.2f",pace);
            check(alike(got,meant) && got.holds.empty(),std::string("   the same ")+gap+" s apart (got "+says(got)+")");
        }
    }
    // 47. A press, then a hold of the same button, at 0.20 to 0.60 s: as with 1.2 s between them.
    for(const auto& [from,place]:places)for(const int direction:{+1,-1}) {
        const auto with=[&,from=from](double apart){auto w=holdSteps(6);w[0]=apart;w.insert(w.begin(),0);return walk(from,direction,w);};
        const Seen meant=with(1.2);
        for(const double apart:{0.20,0.25,0.30,0.32,0.36,0.40,0.43,0.50,0.60}) {
            const Seen got=with(apart);char gap[16];std::snprintf(gap,sizeof(gap),"%.2f",apart);
            check(alike(got,meant),std::string(place)+", a press of "+(direction>0?"up":"down")+", then a hold "+gap+" s later: "+says(meant)+" (got "+says(got)+")");
        }
    }
    // 48. A hold of three steps or more acts 0.5 s after its first step; of two at an end of the range too; a short hold of two
    // steps, then a press 0.16 to 0.25 s later: three steps of which none is a hold's third.
    for(const auto& [from,place]:places) {
        if(from==From::Bar)continue; // There a hold is its third step (case 29).
        for(const int direction:{+1,-1})for(const int n:{3,4,6,10}) {
            const Seen got=walk(from,direction,holdSteps(n));
            check(got.holds.size()==1 && got.presses.empty() && got.holds[0]>=HoldSeconds-1e-6 && got.holds[0]<=HoldSeconds+0.02,std::string(place)+", a hold of "+(direction>0?"up":"down")+" of "+std::to_string(n)+" steps: one hold, 0.5 s after its first step");
        }
        for(const int direction:{+1,-1}) {
            const Seen got=walk(from,direction,holdSteps(2),direction>0?1-Step:Step);
            check(got.holds.size()==1 && got.presses.empty() && got.holds[0]<=HoldSeconds+0.02,std::string(place)+", a hold of "+(direction>0?"up, its second step at the top":"down, its second step at the bottom")+": a hold, as before");
        }
        for(const int direction:{+1,-1})for(const double later:{0.16,0.20,0.25}) {
            const Seen got=walk(from,direction,{0,MeasuredRepeatDelay,later}),meant=walk(from,direction,{0,1.2,1.2});
            char gap[16];std::snprintf(gap,sizeof(gap),"%.2f",later);
            check(alike(got,meant) && got.holds.empty(),std::string(place)+", two steps of "+(direction>0?"up":"down")+" 0.362 s apart, then one "+gap+" s later: three presses (got "+says(got)+")");
        }
    }
    // 49. How late each is told, measured, for his first repeat and the ends of its window.
    {
        const auto at=[](const std::vector<double>& v,std::size_t i){return i<v.size()?static_cast<int>(std::lround(v[i]*1000)):-1;};
        const Seen one=walk(From::Recenter,1,{0});
        check(at(one.presses,0)>=462 && at(one.presses,0)<=480,"TOLD: a single press, "+std::to_string(at(one.presses,0))+" ms after its step");
        for(const double first:{0.312,0.362,0.412}) {
            const int ms=static_cast<int>(std::lround(first*1000));
            const Seen two=walk(From::Recenter,1,{0,first}),three=walk(From::Recenter,1,{0,first,first}),kept=walk(From::Recenter,1,holdSteps(6,first));
            auto late=holdSteps(6,first);late[2]=0.15;const Seen slow=walk(From::Recenter,1,late);
            auto after=holdSteps(6);after[0]=first;after.insert(after.begin(),0);const Seen before=walk(From::Recenter,1,after);
            check(two.presses.size()==2 && at(two.presses,0)<=ms+200+18 && at(two.presses,1)<=ms+462+18,"TOLD: two presses "+std::to_string(ms)+" ms apart: the first "+std::to_string(at(two.presses,0))+" ms after its step, the second "+std::to_string(at(two.presses,1)-ms)+" ms after its own");
            check(three.presses.size()==3 && at(three.presses,0)<=ms+200+18,"TOLD: three presses "+std::to_string(ms)+" ms apart: the first "+std::to_string(at(three.presses,0))+", the second "+std::to_string(at(three.presses,1)-ms)+", the third "+std::to_string(at(three.presses,2)-2*ms)+" ms after its own step");
            check(kept.holds.size()==1 && at(kept.holds,0)<=518,"TOLD: a hold whose first repeat comes after "+std::to_string(ms)+" ms: "+std::to_string(at(kept.holds,0))+" ms after its first step");
            check(slow.holds.size()==1 && at(slow.holds,0)<=std::max(518,ms+150+1),"TOLD: the same, its next repeat as late as the bound (150 ms): "+std::to_string(at(slow.holds,0))+" ms");
            check(before.presses.size()==1 && at(before.presses,0)<=ms+200+18 && before.holds.size()==1 && at(before.holds,0)-ms<=518,"TOLD: a press, then a hold "+std::to_string(ms)+" ms later: the press "+std::to_string(at(before.presses,0))+" ms after its step, the hold "+std::to_string(at(before.holds,0)-ms)+" ms after its own first");
        }
    }
    // 50. Continuation 16, settled point 4 (the reader's top probe): a person who does what the page says at full volume and lets
    // go 0.3 s after each page changes is back on the bar without the notice, with room for two presses of up. Both phones'
    // steps, the presses at any pace.
    const auto heldUntil=[&](VolumeKeys& v,Menu& m,double& now,double& volume,int direction,double size,Page page){
        const double down=now;double release=5; // Seconds after the button went down.
        const auto seen=[&]{if(release==5 && m.view().page==page)release=now-down+0.3;};
        for(double at=0;at<=release;at+=at>0?MeasuredRepeatCadence:MeasuredRepeatDelay) {
            while(now+1.0/60<down+at && now-down<release){run(v,now,now+1.0/60);seen();}
            if(at>release)break;
            run(v,now,down+at);step(v,now,volume,direction,size);seen();
        }
        run(v,now,now+0.7);};
    for(const double size:{0.05,Step})for(const double pace:{0.25,0.33,0.36,0.40,0.50,0.87}) {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        clicked(v,now,volume,1,size);clicked(v,now,volume,-1,size);hold(v,now,volume,1,3);
        volume=1;v.start(volume,now,"the test reads the volume again");
        const bool said=v.notice()==Notice::BarUpNotSeen;
        heldUntil(v,m,now,volume,-1,size,Page::Main);
        for(int i=0;i<4;++i){if(i)run(v,now,now+pace);step(v,now,volume,-1,size);}
        run(v,now,now+0.7);const Entry marked=m.view().marked;
        heldUntil(v,m,now,volume,1,size,Page::Brightness);
        char what[240];std::snprintf(what,sizeof(what),"at full volume (steps of %.4f), what the page says, the four presses %.2f s apart, let go 0.3 s after each page: %s, notice \"%s\", the volume at %.4f",size,pace,pageName(m.view().page),noticeName(v.notice()),volume);
        check(said && marked==Entry::Brightness && m.view().page==Page::Brightness && v.notice()==Notice::None && 1-volume>=2*size-1e-6 && s.recenters==0,what);
        const double bar=s.screen;clicked(v,now,volume,1,size);clicked(v,now,volume,1,size);
        check(std::fabs(s.screen-bar-0.2)<1e-9,"   and two presses of up raise the bar twice");
    }
    {
        // At zero volume on the bar: volume up raises the bar and makes room, a controller works; and with nothing pressed it closes.
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);volume=0;v.start(volume,now,"the test reads the volume again");run(v,now,now+0.1);
        check(v.notice()==Notice::BarDownNotSeen,"the bar at zero volume: its notice");
        clicked(v,now,volume,1);const double raised=s.screen;clicked(v,now,volume,-1);
        check(std::fabs(raised-0.6)<1e-9 && std::fabs(s.screen-0.5)<1e-9,"a press of up raises the bar and makes room: a press of down is seen again");
        for(int i=0;i<3;++i)clicked(v,now,volume,1);
        check(v.notice()==Notice::None,"three presses of up: the hold is seen too, no notice");
        m.keyDown(Way::Controller,Key::Down,now);m.keyUp(Way::Controller,Key::Down,now+=0.1);check(std::fabs(s.screen-0.7)<1e-9,"a controller's press of down works");
        run(v,now,now+CloseSeconds+0.1);check(!m.open(),"nothing pressed for five seconds: closed");
        Fake t;Menu n;n.attach(&t);VolumeKeys w(n,nullptr);now=0;volume=1;w.start(volume,now);press(w,now,volume,-1);const Notice first=n.view().notice;press(w,now,volume,-1);
        check(first==Notice::UpHoldNotSeen && n.view().notice==Notice::None,"the main page at full volume: the first press of down leaves a notice, the second none (what the sentence says)");
    }
    // 51. The delivery margin, from both sides, in seconds of its own (continuation 16, settled point 7): a repeat of the window's
    // end that arrives 45 ms late is still the hold's, and a press is told no later than 0.48 s; the same after a hold's second step.
    {
        Fake s;Menu m;m.attach(&s);std::vector<std::string> log;VolumeKeys v(m,[&](const std::string& l){log.push_back(l);});double now=0,volume=0.5;v.start(volume,now);
        volume+=Step;v.changed(volume,0);run(v,now,0.455);volume+=Step;v.changed(volume,0.41);
        run(v,now,0.605);volume+=Step;v.changed(volume,0.56);run(v,now,now+1.2);
        check(std::count(log.begin(),log.end(),"volume: a hold of up")==1 && !has(log,"volume: a press of up"),"steps of the windows' ends, each delivered 45 ms late: one hold, no press");
        Fake f;Menu n;n.attach(&f);VolumeKeys w(n,nullptr);now=0;volume=0.5;w.start(volume,now);volume+=Step;w.changed(volume,now);run(w,now,0.48);
        check(n.open(),"a press is told 0.48 s after its step at the latest");
        volume+=Step;double at=now=2;run(w,now,at);w.changed(volume,now);run(w,now,at+0.36);volume+=Step;w.changed(volume,now);run(w,now,at+0.36+0.22);
        check(n.view().marked==Entry::Brightness,"the first of two presses 0.36 s apart is told 0.22 s after the second at the latest");
    }
    // 52. The session ends between two steps that may be two presses and the time that tells them: the second step is from before
    // the end and does not leave the end screen.
    {
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);press(v,now,volume,1);
        volume+=Step;v.changed(volume,now);run(v,now,now+0.36);volume+=Step;v.changed(volume,now);m.suspend(Cause::Ended,"the tracked session ended");run(v,now,now+1.2);
        check(s.backs==0,"two steps 0.36 s apart, the session ends right after the second: the end screen stays");
        volume+=Step;v.changed(volume,now);check(s.backs==1,"the next press goes back");
    }
    // Continuation 17, settled point 6: a person who does what a sentence says, for every length of hold, both phones' steps, iOS's
    // first repeat as early and as late as it came or may come, and presses at any pace.
    // held(): the button down for LENGTH, or (none) until PAGE shows and AFTER more.
    const auto held=[&](VolumeKeys& v,Menu& m,double& now,double& volume,int direction,double size,double first,double length,Page page=Page::Closed,double after=0.3){
        const double down=now;double release=length>0?length:99;
        for(double at=0;at<release;at+=at>0?MeasuredStepTime:first) {
            while(now<down+std::min(at,release)-1e-9) {
                run(v,now,std::min(now+1.0/30,down+std::min(at,release)));
                if(length<=0 && release==99 && m.view().page==page)release=now-down+after;
            }
            if(at<release)step(v,now,volume,direction,size);
        }
        run(v,now,std::max(now,down+release));};
    // How long after the bar shows a hold may go on for its last step to leave two presses of up, from two steps above the bottom (as
    // low as the page asks for): continuation 19, a step every 33 ms as his phone's. On his phone 0.32 s; on one of sixteen steps less.
    const auto leaves=[](double size,double first){return std::min(0.3,first+(std::lround(1/size)-2-3)*MeasuredStepTime-(HoldSeconds+1.0/30)-0.005);};
    check(leaves(0.05,MeasuredRepeatDelay)>=0.3-1e-9,"on his phone, from two steps above the bottom, a hold let go 0.3 s after the bar shows leaves two presses of up");
    const auto onTheBar=[&](VolumeKeys& v,double& now,double& volume,double size,double at){
        clicked(v,now,volume,1,size);clicked(v,now,volume,-1,size);hold(v,now,volume,1,3);volume=at;v.start(volume,now,"the test reads the volume again");run(v,now,now+0.1);};
    // 53. The bar's sentence at the top. A hold of down shorter than the third step is no hold; from there to 3 s.
    {
        const std::string top=sentence("osd_bar_up_not_seen"),more=sentence("osd_make_room");
        check(tells(top,"Hold volume down") && tells(top,"open Brightness"),"what the bar says at full volume: \""+top+"\"");
        const int presses=pressesIn(top);const bool until=tells(more,"until this text is gone") || tells(more,"Presses of volume down clear this notice");
        for(const double size:{0.05,Step})for(const double first:{0.312,0.362,0.412})for(const double pace:{0.25,0.36,0.6,1.0}) {
            int runs=0,wrong=0;std::string which;
            for(double length=first+MeasuredStepTime+0.001;length<3.001;length+=0.05) {
                Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
                onTheBar(v,now,volume,size,1);const bool said=v.notice()==Notice::BarUpNotSeen;
                held(v,m,now,volume,-1,size,first,length);run(v,now,now+0.5);
                for(int i=0;i<presses;++i){if(i)run(v,now,now+pace);step(v,now,volume,-1,size);}
                // Under the open menu, then: one press after another for as long as the text stands.
                for(int i=0;until && i<20 && noticeName(m.view().notice)==std::string("too little room to raise the brightness");++i){step(v,now,volume,-1,size);run(v,now,now+pace);}
                run(v,now,now+0.5);const View marked=m.view();
                held(v,m,now,volume,1,size,first,0,Page::Brightness,leaves(size,first));run(v,now,now+0.6);
                const bool bar=m.view().page==Page::Brightness && s.recenters==0 && 1-volume>=2*size-1e-6;const double before=s.screen;
                clicked(v,now,volume,1,size);clicked(v,now,volume,1,size);++runs;
                if(said && bar && std::fabs(s.screen-before-0.2)<1e-9)continue;
                char b[160];std::snprintf(b,sizeof(b)," %.2f s (%s%s, the volume %.2f)",length,s.recenters?"recentered, ":"",describe(marked).c_str(),volume);
                if(++wrong<=3)which+=b;
            }
            char what[240];std::snprintf(what,sizeof(what),"full volume on the bar (steps of %.4f, first repeat %.3f s, presses %.2f s apart), a hold of down of %d lengths to 3 s, then as said: on the bar with room for two presses of up; %d not",size,first,pace,runs,wrong);
            check(!wrong && runs>40,what+(wrong?":"+which:std::string()));
        }
    }
    // 54. The sentences at the bottom of the bar and at both ends of the main page, across the same range.
    {
        const std::string bottom=sentence("osd_bar_down_not_seen");check(tells(bottom,"Volume up raises the bar and makes room"),"what the bar says at zero volume: \""+bottom+"\"");
        for(const double size:{0.05,Step})for(const double first:{0.312,0.362,0.412}) {
            int wrong=0;
            for(const double pace:{0.25,0.36,0.6,1.0})for(int n=2;n<=4;++n) {
                Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);onTheBar(v,now,volume,size,0);
                const bool said=v.notice()==Notice::BarDownNotSeen;
                for(int i=0;i<n;++i){step(v,now,volume,1,size);run(v,now,now+pace);}run(v,now,now+0.5);
                const double up=s.screen;clicked(v,now,volume,-1,size);clicked(v,now,volume,-1,size);
                if(!said || std::fabs(up-0.5-0.1*n)>1e-9 || std::fabs(s.screen-up+0.2)>1e-9 || m.view().page!=Page::Brightness)++wrong;
            }
            for(double length=first+MeasuredStepTime+0.001;length<3.001;length+=0.05) {
                Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);onTheBar(v,now,volume,size,0);
                held(v,m,now,volume,1,size,first,length);run(v,now,now+0.6);
                clicked(v,now,volume,-1,size);clicked(v,now,volume,-1,size);
                if(std::fabs(s.screen-0.3)>1e-9 || m.view().page!=Page::Brightness)++wrong;
            }
            char what[200];std::snprintf(what,sizeof(what),"zero volume on the bar (steps of %.4f, first repeat %.3f s): presses of up raise it, a held up makes room, and two presses of down are seen; %d not",size,first,wrong);check(!wrong,what);
        }
        const struct { const char* key;int direction;Notice end,near; } main[]={{"osd_up_not_seen",-1,Notice::UpNotSeen,Notice::UpHoldNotSeen},{"osd_down_not_seen",1,Notice::DownNotSeen,Notice::DownHoldNotSeen}};
        for(const auto& e:main) {
            const std::string text=sentence(e.key);const int n=pressesIn(text);
            check(n>0 && tells(text,std::string("of volume ")+(e.direction<0?"down":"up")+" clear"),std::string("what the main page says: \"")+text+"\"");
            for(const double size:{0.05,Step})for(const double pace:{0.25,0.33,0.36,0.40,0.6,1.0}) {
                Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);clicked(v,now,volume,1,size);clicked(v,now,volume,1,size);clicked(v,now,volume,-1,size);
                volume=e.direction<0?1:0;v.start(volume,now,"the test reads the volume again");clicked(v,now,volume,e.direction,size);volume=e.direction<0?1:0;v.start(volume,now,"the test reads the volume again");
                const bool open=m.open() && v.notice()==e.end;const Entry marked=m.view().marked;bool before=true;
                // The step is learned before the volume is read again; here it is one sixteenth again, as after any start.
                for(int i=0;i<n;++i){before=before && m.view().notice!=Notice::None;step(v,now,volume,e.direction,size);run(v,now,now+pace);}run(v,now,now+0.5);
                char what[200];std::snprintf(what,sizeof(what),"   %d presses %.2f s apart (steps of %.4f): the notice is gone after them and not before, the menu open, the mark where it was",n,pace,size);
                check(open && before && m.view().notice==Notice::None && m.open() && m.view().marked==marked,std::string(what)+" (got "+describe(m.view())+")");
            }
        }
    }
    // 55. The text under the main page after a hold of down from the full bar: there while an opening hold of up would leave less than
    // two presses of room or the mark is not on Brightness, gone with the press that makes it so, and nowhere else.
    {
        const auto room=[](const Menu& m){return std::string(noticeName(m.view().notice))=="too little room to raise the brightness";};
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);onTheBar(v,now,volume,0.05,1);
        held(v,m,now,volume,-1,0.05,MeasuredRepeatDelay,0.5);run(v,now,now+0.5);
        check(m.view().page==Page::Main && room(m),"a hold of down of 0.5 s from the full bar: the main page says that there is too little room (got "+describe(m.view())+")");
        int pressed=0;for(;room(m) && pressed<20;++pressed){step(v,now,volume,-1,0.05);run(v,now,now+0.3);}
        run(v,now,now+0.5);check(pressed>0 && pressed<=14 && m.view().marked==Entry::Brightness,"pressed until it is gone: "+std::to_string(pressed)+" presses, the mark on Brightness");
        check(volume<=0.1+1e-6 && volume>=0.05-1e-6,"it went 18 steps below the top, as the README says, or one more for the mark (got "+std::to_string(volume)+")");
        clicked(v,now,volume,-1,0.05);check(!room(m) && m.view().marked==Entry::Recenter,"it does not come back when the mark is moved on purpose");
        for(const double length:{1.6,2.5}) {
            Fake t;Menu n;n.attach(&t);VolumeKeys w(n,nullptr);now=0;volume=0.5;w.start(volume,now);onTheBar(w,now,volume,0.05,1);held(w,n,now,volume,-1,0.05,MeasuredRepeatDelay,length);run(w,now,now+0.5);
            check(n.view().page==Page::Main && !room(n),"a long hold made the room: nothing to press (got "+describe(n.view())+")");
        }
        // Elsewhere: back from a bar that was not full, and near the top with the bar never opened, as before.
        Fake f;Menu o;o.attach(&f);VolumeKeys x(o,nullptr);now=0;volume=0.5;x.start(volume,now);onTheBar(x,now,volume,0.05,0.9);held(x,o,now,volume,-1,0.05,MeasuredRepeatDelay,0.5);run(x,now,now+0.5);
        check(o.view().page==Page::Main && !room(o),"back from the bar at 0.90: not said (got "+describe(o.view())+")");
        Fake g;Menu p;p.attach(&g);VolumeKeys y(p,nullptr);now=0;volume=1;y.start(volume,now);clicked(y,now,volume,-1,0.05);
        check(p.view().page==Page::Main && p.view().notice==Notice::UpHoldNotSeen,"the menu opened at the top: its own notice, as before");
        // A click of down on the full bar first: the hold after it still leaves too little, and that is said.
        Fake c;Menu r;r.attach(&c);VolumeKeys u(r,nullptr);now=0;volume=0.5;u.start(volume,now);onTheBar(u,now,volume,0.05,1);clicked(u,now,volume,-1,0.05);
        check(r.view().notice==Notice::None,"a click of down on the full bar: no notice there any more");
        held(u,r,now,volume,-1,0.05,MeasuredRepeatDelay,0.5);run(u,now,now+0.5);check(r.view().page==Page::Main && room(r),"   and after a hold of down of 0.5 s the main page says that there is too little room (got "+describe(r.view())+")");
        // A phone with ten steps in all has no room for that many: the text still goes, two steps above the bottom at the latest.
        Fake d;Menu e;e.attach(&d);VolumeKeys a(e,nullptr);now=0;volume=0.3;a.start(volume,now);
        for(const int way:{1,1,-1}){step(a,now,volume,way,0.1);run(a,now,now+1);} // The first teaches the step, the second opens the menu, the third marks Brightness.
        held(a,e,now,volume,1,0.1,MeasuredRepeatDelay,1);run(a,now,now+0.5);check(e.view().notice==Notice::BarUpNotSeen,"steps of 0.1: the full bar (got "+describe(e.view())+")");
        held(a,e,now,volume,-1,0.1,MeasuredRepeatDelay,0.5);run(a,now,now+0.5);
        const bool said=room(e);int coarse=0;for(;room(e) && coarse<12 && volume>0.05;++coarse){step(a,now,volume,-1,0.1);run(a,now,now+0.6);}
        check(said && !room(e),"steps of 0.1: too little room is said, and it goes after "+std::to_string(coarse)+" presses (got "+describe(e.view())+", the volume at "+std::to_string(volume)+")");
        // And not before, whichever way the mark falls: two steps above the bottom. One lower, the press that marks Brightness could find the end and close the menu.
        for(const double length:{0.5,0.6,0.7}) {
            Fake b;Menu l;l.attach(&b);VolumeKeys y2(l,nullptr);now=0;volume=0.3;y2.start(volume,now);for(const int way:{1,1,-1}){step(y2,now,volume,way,0.1);run(y2,now,now+1);}
            held(y2,l,now,volume,1,0.1,MeasuredRepeatDelay,1);run(y2,now,now+0.5);held(y2,l,now,volume,-1,0.1,MeasuredRepeatDelay,length);run(y2,now,now+0.5);const double from=volume;
            for(int i=0;room(l) && i<12;++i){step(y2,now,volume,-1,0.1);run(y2,now,now+0.6);}
            check(volume<=0.2+1e-6 && (volume>0.1-1e-6 || from<0.1) && !room(l),"steps of 0.1, a hold of down that left the volume at "+std::to_string(from).substr(0,4)+": the text stays to two steps above the bottom, or one for the mark (went at "+std::to_string(volume).substr(0,4)+")");
        }
        // Presses of up while it stands take the volume back to the top: what stands is still the way to the bar, not the top's own notices.
        Fake u2;Menu t2;t2.attach(&u2);VolumeKeys w2(t2,nullptr);now=0;volume=0.5;w2.start(volume,now);onTheBar(w2,now,volume,0.05,1);held(w2,t2,now,volume,-1,0.05,MeasuredRepeatDelay,0.5);run(w2,now,now+0.5);
        bool stood=room(t2);while(volume<1-1e-6){clicked(w2,now,volume,1,0.05);stood=stood && room(t2);}
        check(stood,"presses of up to the top of the volume on that page: the text about the room stands (got "+describe(t2.view())+")");
        // The bar one step under full volume is not the full bar.
        Fake f1;Menu o1;o1.attach(&f1);VolumeKeys x1(o1,nullptr);now=0;volume=0.5;x1.start(volume,now);onTheBar(x1,now,volume,0.05,0.95);held(x1,o1,now,volume,-1,0.05,MeasuredRepeatDelay,0.5);run(x1,now,now+0.5);
        check(o1.view().page==Page::Main && !room(o1),"back from the bar at 0.95, one step under the top: not said (got "+describe(o1.view())+")");
        // A press while the computer's controller works the menu moves no mark: the text is judged by the mark as it stands.
        Fake f2;Menu o2;o2.attach(&f2);VolumeKeys x2(o2,nullptr);now=0;volume=0.5;x2.start(volume,now);onTheBar(x2,now,volume,0.05,1);held(x2,o2,now,volume,-1,0.05,MeasuredRepeatDelay,0.5);run(x2,now,now+0.5);
        while(volume>0.1+0.05+1e-6){step(x2,now,volume,-1,0.05);run(x2,now,now+0.5);}
        if(o2.view().marked!=Entry::Brightness){o2.begin(Way::Computer,Key::Down,now);o2.pressed(Way::Computer,Key::Down,now);run(x2,now,now+0.1);}
        const bool there=room(o2) && o2.view().marked==Entry::Brightness;o2.begin(Way::Computer,Key::Up,now);step(x2,now,volume,-1,0.05);
        check(there && !room(o2),"a press that made the room while the computer's controller holds a key: the text goes at once, no press of the menu is waited for (got "+describe(o2.view())+", the volume at "+std::to_string(volume)+")");
        // Left open, the menu closes and the text goes with it.
        Fake h;Menu q;q.attach(&h);VolumeKeys z(q,nullptr);now=0;volume=0.5;z.start(volume,now);onTheBar(z,now,volume,0.05,1);held(z,q,now,volume,-1,0.05,MeasuredRepeatDelay,0.5);run(z,now,now+6);
        clicked(z,now,volume,-1,0.05);check(q.view().page==Page::Main && !room(q),"closed by itself and opened again: not said (got "+describe(q.view())+")");
    }
    // 56. Continuation 18, settled point 2: "Press volume down until this text is gone" could be read as one hold. The sentence is
    // followed as a person can: presses, one after another; and, where it does not say that they are several, one long hold.
    {
        const std::string more=sentence("osd_make_room");const auto room=[](const Menu& m){return std::string(noticeName(m.view().notice))=="too little room to raise the brightness";};
        const bool several=tells(more,"Presses of volume down");
        for(const bool hold:{false,true})for(const double size:{0.05,Step})for(const double length:{0.45,0.5,0.7}) {
            Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);onTheBar(v,now,volume,size,1);
            held(v,m,now,volume,-1,size,MeasuredRepeatDelay,length);run(v,now,now+0.5);const bool shown=room(m);
            if(hold) { // Down until the text is gone, and let go.
                const double down=now;double next=now;bool first=true;
                while(room(m) && now-down<8){if(now>=next-1e-9){step(v,now,volume,-1,size);next=now+(first?MeasuredRepeatDelay:MeasuredRepeatCadence);first=false;}run(v,now,std::min(now+1.0/60,next));}
            } else for(int i=0;room(m) && i<20;++i){step(v,now,volume,-1,size);run(v,now,now+0.4);}
            run(v,now,now+0.6);const View after=m.view();const double before=volume,shone=s.screen;
            if(after.page==Page::Main && after.marked==Entry::Brightness)held(v,m,now,volume,1,size,MeasuredRepeatDelay,0,Page::Brightness,leaves(size,MeasuredRepeatDelay));
            run(v,now,now+0.6);const double bar=s.screen;clicked(v,now,volume,1,size);clicked(v,now,volume,1,size);
            const bool good=m.view().page==Page::Brightness && std::fabs(s.screen-bar-0.2)<1e-9;
            char what[260];std::snprintf(what,sizeof(what),"\"too little room\" followed as %s (steps of %.4f, after a hold of %.2f s): %s, the volume at %.2f; then two presses of up raise the bar by %.0f points",hold?"one hold until the text is gone":"presses until the text is gone",size,length,describe(after).c_str(),before,(s.screen-bar)*100);
            if(!shown)continue; // That hold made the room.
            if(hold && several){std::printf("NOTE: the reading the sentence rules out, %s\n",what);check((after.page==Page::Closed || after.marked==Entry::Brightness) && s.recenters==0 && std::fabs(shone-0.5)<1e-9,"   it only closes the menu, or ends at the text: nothing is recentered, the brightness is as it was (got "+std::to_string(shone)+")");}
            else check(good,what);
        }
        check(several,"the sentence says that they are presses, several of them: \""+more+"\"");
    }
    // 57. Settled point 3: LetGo from both sides, at the least room the text leaves (its last press), judged by two presses of up. LetGo
    // is his longest logged hold after the bar (0.26 to 0.32 s, both to full volume). A release the room covers raises the bar two tenths; the first it does not leaves the volume at the
    // top or one step under it, and the bar's own sentence says so, there or at the press that fills it.
    {
        double least=9,most=0,his=9;bool told=true;int covered=0,runs=0;
        for(const double size:{0.05,Step})for(const double first:{0.312,0.362,0.412})for(const double phase:{0.0,0.011,0.022}) {
            double fails=0;
            for(double after=0.05;after<0.9 && fails==0;after+=0.01) {
                Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);onTheBar(v,now,volume,size,1);
                held(v,m,now,volume,-1,size,MeasuredRepeatDelay,0.5);run(v,now,now+0.5);
                for(int i=0;i<20 && std::string(noticeName(m.view().notice))=="too little room to raise the brightness";++i){step(v,now,volume,-1,size);run(v,now,now+0.4);}
                run(v,now,now+0.6+phase);held(v,m,now,volume,1,size,first,0,Page::Brightness,after);run(v,now,now+0.6);
                const double bar=s.screen;const bool top=v.notice()==Notice::BarUpNotSeen;bool later=false;
                for(int i=0;i<2;++i){clicked(v,now,volume,1,size);later=later || v.notice()==Notice::BarUpNotSeen;}
                const bool two=std::fabs(s.screen-bar-0.2)<1e-9;
                if(after<leaves(size,first)+1e-9){++runs;covered+=two;}
                if(!two){fails=after;told=told && (top || later);}
            }
            least=std::min(least,fails-leaves(size,first));most=std::max(most,fails-leaves(size,first));if(size<0.06 && first==0.362)his=std::min(his,fails);
        }
        char what[240];std::snprintf(what,sizeof(what),"let go no later than the phone's range leaves (0.3 s on his): two presses of up raise it two tenths (%d of %d)",covered,runs);check(covered==runs && runs>0,what);
        check(his>0.3+1e-9,"on his phone the first release that is not covered comes after 0.3 s (at "+std::to_string(his)+" s)");
        std::snprintf(what,sizeof(what),"   and nowhere later than three steps beyond what the range leaves (%.3f to %.3f s beyond)",least,most);check(least>0 && most<=3*MeasuredStepTime+0.01+1e-9,what);
        check(told,"   and the bar says \"At full volume\" then");
    }
    // 58. BrightnessSettle from both sides: a screen that gives a set value back at exactly 0.6 s, and one 0.05 s later than it.
    for(const double pace:{0.25,0.7}) {
        const auto lagged=[&](double lag,double& own,std::vector<std::string>& lines){
            Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);
            s.clock=&now;s.lag=lag;s.lines.clear();for(int i=0;i<3;++i){if(i)run(v,now,now+pace);volume+=Step/2;v.changed(volume,now);}
            run(v,now,now+2);m.giveBack("the tracked session ended");own=s.screen;lines=s.lines;};
        double own=0;std::vector<std::string> lines;char b[24];std::snprintf(b,sizeof(b),"%.2f",pace);
        lagged(BrightnessSettleRow,own,lines);
        check(std::fabs(own-0.5)<1e-9 && !has(lines,"outside the menu"),std::string("a set value read back after 0.6 s exactly, three presses ")+b+" s apart: the person's own 50% is given back (got "+std::to_string(own)+")");
        lagged(BrightnessSettleRow+0.05,own,lines);
        check(has(lines,"outside the menu"),std::string("read back after 0.65 s, presses ")+b+" s apart: over the figure, so the log says a move from outside (step 8l of the try list measures his phone)");
    }
    {
        // A move that goes on for some polls is said once, where it ended (the count alone; the value is case 44's).
        Fake s;Menu m;m.attach(&s);VolumeKeys v(m,nullptr);double now=0,volume=0.5;v.start(volume,now);
        press(v,now,volume,1);press(v,now,volume,-1);hold(v,now,volume,1,3);press(v,now,volume,1);s.lines.clear();
        for(const double to:{0.62,0.64,0.66,0.68}){s.screen=to;run(v,now,now+1.0/60);}run(v,now,now+0.5);
        const auto lines=std::count_if(s.lines.begin(),s.lines.end(),[](const std::string& l){return l.find("outside the menu")!=std::string::npos;});
        check(lines==1,"a move over four polls: one line (got "+std::to_string(lines)+")");
    }
    std::printf("%s\n",failures?(std::to_string(failures)+" checks failed").c_str():"volume keys: all checks passed");
    return failures?1:0;
}
