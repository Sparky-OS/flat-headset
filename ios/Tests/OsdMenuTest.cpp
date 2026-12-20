// SPDX-License-Identifier: GPL-3.0-or-later
// iStereoVR's on-screen menu (row 762i, continuation 7) against Daniel's words of 2026-12-19: volume up opens it, a press
// moves up, a hold chooses (a sub-menu, or recenter); volume down also opens it, a hold closes it or goes back one level;
// it goes away by itself after 5 seconds; in the brightness sub-menu a bar is shown and single presses of the two keys
// adjust it. Also the game controller's combination (its Menu button with the pad's up or down) as the same two keys,
// and the menu's parts in its box. The header is new in round 7, so the earlier branch cannot build this test; its red is
// shown by cutting each rule out of the new code. Round 9's cases (15 to 19) are red on 02818788 by behaviour, built there
// through Tests/c9-old-shim.hpp of the lane's evidence (the old classes under this round's calls). Round 10's cases (20 to
// 23, and the changed rows of 5, 7, 10 and 17) are red on fb02db08 by behaviour, built there the same way (the lane's evidence of round 10).
#include "../Sources/OsdMenu.hpp"
#include "../Session/Pose.hpp"
#include <algorithm>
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
    std::vector<View> shown;int recenters=0;double screen=0.47;std::vector<double> set;std::vector<std::string> lines;
    void show(const View& v) override {shown.push_back(v);}
    void recenter() override {++recenters;}
    double brightness() override {return screen;}
    void setBrightness(double v) override {screen=v;set.push_back(v);}
    void log(const std::string& line) override {lines.push_back(line);}
};
void press(Menu& m,Key k,double& t,Way w=Way::Controller){m.keyDown(w,k,t);t+=0.1;m.tick(t);m.keyUp(w,k,t);t+=0.3;m.tick(t);}
void hold(Menu& m,Key k,double& t,Way w=Way::Controller){m.keyDown(w,k,t);for(int i=0;i<40;++i){t+=0.02;m.tick(t);}m.keyUp(w,k,t);t+=0.3;m.tick(t);}
// A key told by its source (the volume buttons): a touch begins and is told a press, or a hold that then ends.
void told(Menu& m,Key k,double t){m.begin(Way::Volume,k,t);m.pressed(Way::Volume,k,t);}
void toldHold(Menu& m,Key k,double t){m.begin(Way::Volume,k,t);m.held(Way::Volume,k,t);m.end(Way::Volume,k,t);}
bool logged(const Fake& s,const std::string& part){return std::any_of(s.lines.begin(),s.lines.end(),[&](const std::string& l){return l.find(part)!=std::string::npos;});}
bool near(double a,double b){return std::fabs(a-b)<1e-9;}
}
int main() {
    // 1. Closed, volume up pressed: the main page, recenter marked; nothing else happens with that touch.
    {
        Fake s;Menu m;m.attach(&s);double t=10;
        check(!m.open() && s.shown.size()==1 && s.shown[0].page==Page::Closed,"the menu starts closed and draws nothing");
        press(m,Key::Up,t);
        check(m.view().page==Page::Main && m.view().marked==Entry::Recenter && s.recenters==0,"volume up opens the menu, recenter marked, nothing chosen");
        // 2. A hold of up chooses the marked entry: recenter goes once and the menu closes. The hold acts while held.
        m.keyDown(Way::Controller,Key::Up,t);m.tick(t+HoldSeconds-0.01);
        check(s.recenters==0 && m.open(),"held for less than "+std::to_string(HoldSeconds)+" s: not yet a hold");
        m.tick(t+HoldSeconds);
        check(s.recenters==1 && !m.open(),"held for "+std::to_string(HoldSeconds)+" s: recenter chosen, while still held, and the menu closes");
        m.keyUp(Way::Controller,Key::Up,t+HoldSeconds+0.2);
        check(s.recenters==1 && !m.open(),"the release after a hold does nothing more");
    }
    // 3. Volume down also opens it; on the main page down and up move the mark, going round.
    {
        Fake s;Menu m;m.attach(&s);double t=0;
        press(m,Key::Down,t);
        check(m.view().page==Page::Main && m.view().marked==Entry::Recenter,"volume down also opens the menu");
        press(m,Key::Down,t);check(m.view().marked==Entry::Brightness,"down moves the mark down: brightness");
        press(m,Key::Down,t);check(m.view().marked==Entry::Recenter,"down from the last entry goes round to the first");
        press(m,Key::Up,t);check(m.view().marked==Entry::Brightness,"up from the first entry goes round to the last");
        press(m,Key::Up,t);check(m.view().marked==Entry::Recenter,"up moves the mark up");
        // 4. A hold of down on the main page closes the menu.
        hold(m,Key::Down,t);check(!m.open() && s.recenters==0,"a hold of down on the main page closes it, nothing chosen");
        // A hold of down while closed opens it (either key opens it); its release does nothing more.
        hold(m,Key::Down,t);check(m.view().page==Page::Main,"a hold of either key opens the closed menu");
    }
    // 5. The brightness sub-menu: the bar from the screen's own brightness; single presses step it by tenths.
    {
        Fake s;Menu m;m.attach(&s);double t=0;
        press(m,Key::Up,t);press(m,Key::Down,t);hold(m,Key::Up,t);
        check(m.view().page==Page::Brightness && near(m.view().brightness,0.47) && s.set.empty(),"a hold of up on brightness opens its page, the bar at the screen's 47%, nothing changed yet");
        press(m,Key::Up,t);check(near(s.screen,0.5),"volume up raises it to the next tenth: 50% (got "+std::to_string(s.screen)+")");
        press(m,Key::Up,t);check(near(s.screen,0.6) && near(m.view().brightness,0.6),"and again: 60%, the bar with it");
        press(m,Key::Down,t);press(m,Key::Down,t);check(near(s.screen,0.4),"volume down lowers it a tenth each press: 40%");
        for(int i=0;i<8;++i)press(m,Key::Down,t);
        check(near(s.screen,BrightnessFloor) && near(s.set.back(),BrightnessFloor),"it stops at 1%, the floor of both phones (round 10, REVIEW-c9 point 6)");
        press(m,Key::Up,t);check(near(s.screen,0.1),"from 1% a press of up goes to 10%, as on the Android arm");
        press(m,Key::Down,t);
        for(int i=0;i<14;++i)press(m,Key::Up,t);
        check(near(s.screen,1.0),"it stops at 100%");
        hold(m,Key::Up,t);check(m.view().page==Page::Brightness,"a hold of up on the brightness page does nothing (our choice)");
        // 6. A hold of down goes back one level, then closes.
        hold(m,Key::Down,t);check(m.view().page==Page::Main && m.view().marked==Entry::Brightness,"a hold of down on the brightness page goes back to the main page, brightness still marked");
        hold(m,Key::Down,t);check(!m.open(),"and a second hold closes the menu");
        check(s.recenters==0,"brightness never recenters");
    }
    // 7. Five seconds with no key closes the open menu; a key held is not "no key".
    {
        Fake s;Menu m;m.attach(&s);double t=100;
        press(m,Key::Up,t);const double last=t-0.3;
        m.tick(last+CloseSeconds-0.01);check(m.open(),"open 4.99 s after the last key: still open");
        m.tick(last+CloseSeconds);check(!m.open(),"5 s after the last key: closed by itself");
        check(!s.lines.empty() && s.lines.back().find("closed by itself")!=std::string::npos,"and the log says so: "+(s.lines.empty()?std::string():s.lines.back()));
        // Round 10 (REVIEW-c9 point 5): a key held keeps it open only until its hold acts; then the five seconds run from
        // the hold, the key still down ("as any osd after some 5 sec it also goes away"); its release later does nothing.
        press(m,Key::Up,t=200);press(m,Key::Down,t);hold(m,Key::Up,t);
        m.keyDown(Way::Controller,Key::Up,t);
        for(int i=1;i<=4;++i)m.tick(t+i*0.1);
        check(m.open(),"on the brightness page a key held 0.4 s: open (not yet a hold)");
        for(int i=5;i<=54;++i)m.tick(t+i*0.1);
        check(m.open(),"held on: its hold acted at 0.5 s (nothing to do on this page); open 4.9 s after it");
        m.tick(t+HoldSeconds+CloseSeconds);check(!m.open(),"5 s after the hold, the key still down: closed by itself");
        m.keyUp(Way::Controller,Key::Up,t+8);m.tick(t+8.1);check(!m.open() && s.set.empty(),"released later: nothing happens (no press, no step of the brightness)");
    }
    // 8. The game controller: its Menu button held with the pad's up or down is volume up or down; alone, either does nothing.
    {
        Fake s;Menu m;m.attach(&s);Controller c(m);double t=0;
        c.state(false,true,false,t);c.state(false,false,false,t+=0.1);
        check(!m.open(),"the pad's up alone does nothing");
        c.state(true,false,false,t+=0.1);check(!m.open(),"the Menu button alone does nothing");
        c.state(true,true,false,t+=0.1);c.state(true,false,false,t+=0.1);
        check(m.view().page==Page::Main,"Menu held with a press of up: the menu opens");
        c.state(true,false,true,t+=0.1);c.state(true,false,false,t+=0.1);
        check(m.view().marked==Entry::Brightness,"Menu held with a press of down: the mark moves down");
        c.state(true,true,false,t+=0.1);c.state(true,true,false,t+=HoldSeconds);
        check(m.view().page==Page::Brightness,"Menu held with up held: chosen (the brightness page)");
        c.state(false,true,false,t+=0.1);c.state(false,false,false,t+=0.1);
        check(m.view().page==Page::Brightness,"letting go of Menu first releases the key without another press");
        c.state(true,false,true,t+=0.1);c.state(true,false,true,t+=HoldSeconds);c.state(false,false,false,t+=0.1);
        check(m.view().page==Page::Main,"Menu held with down held: back one level");
    }
    // 9. The parts inside the menu's box, the same in both eyes: two rows inside the box, the bar under the line, filled
    // to the brightness.
    {
        const auto eyes=inBothEyes(EyeElement::Menu,736,414);
        View v;v.page=Page::Brightness;v.brightness=0.6;
        const auto left=parts(v,eyes[0]),right=parts(v,eyes[1]);
        bool inside=true;
        for(const auto& r:left.rows)inside=inside && r.x>=eyes[0].x && r.y>=eyes[0].y && r.x+r.width<=eyes[0].x+eyes[0].width+1e-9 && r.y+r.height<=eyes[0].y+eyes[0].height+1e-9;
        check(inside && left.rows[0].y+left.rows[0].height<left.rows[1].y,"both rows inside the box, one under the other");
        check(near(right.fill.x-left.fill.x,368) && near(right.fill.y,left.fill.y) && near(left.fill.width,0.6*left.track.width),"the bar filled to 60%, at the same place in both eyes");
        check(left.rows[0].height>=44,"each row at least 44 points high on the iPhone 8 Plus ("+std::to_string(left.rows[0].height)+")");
        // Continuation 8: the notice's strip under the box, above the band, the same in both eyes; round 11 (settled point 7,
        // the 12-point floor): as wide as the band, no longer as the box.
        const auto band=inBothEyes(EyeElement::PoseBand,736,414);
        check(left.notice.y>=eyes[0].y+eyes[0].height && left.notice.y+left.notice.height<=band[0].y && near(left.notice.x,band[0].x) && near(left.notice.width,band[0].width)
            && near(right.notice.x-left.notice.x,368) && near(right.notice.y,left.notice.y),"the notice's strip under the box, above the band, as wide as the band, at the same place in both eyes");
        check(near(left.why.x,left.rows[0].x) && near(left.why.width,left.rows[0].width) && left.why.y>=eyes[0].y && left.why.y+left.why.height<=eyes[0].y+eyes[0].height+1e-9,
              "the line why the menu is off: inside the box, within its margins (continuation 11)");
    }
    // 10. Continuation 8: a press and a hold told apart by the key's source (the volume buttons), the notice, and a key
    // cancelled when its channel ended.
    {
        Fake s;Menu m;m.attach(&s);
        told(m,Key::Down,1);
        check(m.view().page==Page::Main,"pressed(down) on the closed menu opens it");
        told(m,Key::Down,1.5);
        check(m.view().marked==Entry::Brightness,"pressed(down) moves the mark");
        toldHold(m,Key::Up,2);
        check(m.view().page==Page::Brightness,"held(up) chooses the marked entry");
        m.setNotice(Notice::UpNotSeen);
        check(s.shown.back().notice==Notice::UpNotSeen && describe(m.view()).find("notice: volume up not seen")!=std::string::npos,"setNotice shows the notice in the open menu");
        m.begin(Way::Volume,Key::Up,6.5);m.tick(11.6);
        check(m.open(),"a volume touch being read keeps it open past the five seconds");
        m.cancel(Way::Volume,Key::Up);m.tick(11.6);
        check(!m.open(),"the touch cancelled: no key counted, five seconds from the last key (2 s) are over: closed (round 10)");
        View closed=m.view();
        check(describe(closed).find("notice")==std::string::npos,"a closed menu describes no notice");
        // A key down whose release never comes is cancelled: no hold, no press.
        Menu c;Fake cs;c.attach(&cs);double t=20;
        c.keyDown(Way::Computer,Key::Up,t);c.cancel(Way::Computer,Key::Up);c.tick(t+HoldSeconds+0.1);c.keyUp(Way::Computer,Key::Up,t+HoldSeconds+0.2);
        check(!c.open() && cs.recenters==0,"a cancelled key neither holds nor presses");
    }
    // 11. The computer's keys (MENU_KEY) from the pose worker, applied at the screen's frame: down and up, a hold.
    {
        Fake s;Menu m;m.attach(&s);double t=30;MessageKeys k([&t]{return t;});
        k.push(Key::Up,true,false);k.push(Key::Up,false,false);k.apply(m,t);
        check(m.view().page==Page::Main,"a pressed and released up in one frame: a press (opens)");
        k.push(Key::Up,true,false);k.apply(m,t+=0.1);k.apply(m,t+=HoldSeconds);
        check(s.recenters==1 && !m.open(),"up pressed and held for "+std::to_string(HoldSeconds)+" s: recenter");
        k.push(Key::Up,false,false);k.apply(m,t+=0.1);
        k.push(Key::Down,true,false);k.apply(m,t+=0.1);k.push(Key::Down,false,true);k.apply(m,t+=2);
        check(!m.open(),"down pressed, then cancelled with its channel: nothing opened");
    }
    // 12. R7-1: the person's own brightness, kept at the menu's first change, given back when the session ends.
    {
        Fake s;s.screen=0.47;Menu m;m.attach(&s);double t=40;
        m.giveBack("the tracked session ended");
        check(s.set.empty(),"nothing changed by the menu: nothing given back");
        told(m,Key::Down,t);told(m,Key::Down,t+=1);toldHold(m,Key::Up,t+=1);told(m,Key::Up,t+=1);told(m,Key::Up,t+=1);
        check(m.ownBrightness() && near(*m.ownBrightness(),0.47) && near(s.screen,0.6),"two presses up from 47%: 50% then 60%, the person's 47% kept");
        m.giveBack("the tracked session ended");
        check(near(s.screen,0.47) && !m.ownBrightness(),"given back: the screen at the person's 47% again");
        check(std::any_of(s.lines.begin(),s.lines.end(),[](const std::string& l){return l.find("given back to 47% (the tracked session ended)")!=std::string::npos;}),"the log says it");
        m.giveBack("the app was left");
        check(s.set.size()==3,"given back once only");
    }
    // 13. R7-2: the picture stops (or a question takes the screen) with the menu open: it closes and takes no key until
    // the picture is back; a key down then is dropped.
    {
        Fake s;Menu m;m.attach(&s);double t=50;
        told(m,Key::Up,t);m.keyDown(Way::Controller,Key::Down,t+=0.1);
        m.suspend(Cause::Picture,"the picture stopped");
        check(!m.open() && s.shown.back().page==Page::Closed,"suspended: the open menu closed at once");
        m.tick(t+=HoldSeconds+0.1);m.keyUp(Way::Controller,Key::Down,t+=0.1);told(m,Key::Up,t+=0.1);toldHold(m,Key::Up,t+=0.1);
        m.keyDown(Way::Controller,Key::Up,t+=0.1);m.tick(t+=HoldSeconds+0.1);
        check(!m.open() && s.recenters==0,"keys do nothing while it cannot be shown (the hold that was down is dropped, a key held now neither)");
        m.resume(Cause::Picture,t+=1);m.keyUp(Way::Controller,Key::Up,t+=0.1);m.tick(t+=0.1);
        check(!m.open(),"the picture back: a key that went down while it could not be shown makes no press when it comes up");
        told(m,Key::Up,t+=0.1);
        check(m.open(),"the picture back: a press opens it again");
    }
    // 14. R7-7: a controller that leaves with a key down makes no press.
    {
        Fake s;Menu m;m.attach(&s);Controller c(m);double t=60;
        c.state(true,true,false,t);c.cancel();c.state(false,false,false,t+=0.1);m.tick(t+=1);
        check(!m.open(),"Menu and up down, the controller gone: no press, no hold");
        c.state(true,true,false,t+=0.1);c.state(false,false,false,t+=0.1);
        check(m.open(),"the next controller's press works");
    }
    // 15. Round 9, settled point 6: each way has its own key state; the way whose key went down first works the menu
    // until its keys are up, and another way's key meanwhile is not taken (the log says so).
    {
        Fake s;Menu m;m.attach(&s);double t=70;
        m.keyDown(Way::Controller,Key::Up,t);
        m.keyDown(Way::Computer,Key::Down,t+=0.1);m.keyUp(Way::Computer,Key::Down,t+=0.1);
        check(!m.open(),"the controller's up is down: the computer's press of down is not taken (nothing opened)");
        check(logged(s,"a key of the computer's controller (down) is not taken"),"the log says the computer's key was not taken");
        m.keyUp(Way::Controller,Key::Up,t+=0.1);
        check(m.view().page==Page::Main && m.view().marked==Entry::Recenter,"the controller's up, released, is its press: the menu opens");
        press(m,Key::Down,t,Way::Computer);
        check(m.view().marked==Entry::Brightness,"its keys up, the computer's press of down is taken (the mark moves)");
        m.keyDown(Way::Computer,Key::Up,t+=0.1);m.cancel(Way::Controller,Key::Up);m.tick(t+=HoldSeconds+0.05);
        check(m.view().page==Page::Brightness,"the computer's up held: a hold (brightness chosen); a cancel of the controller's key did not end it");
        m.keyUp(Way::Computer,Key::Up,t+=0.1);
        m.begin(Way::Volume,Key::Down,t+=0.1);
        m.keyDown(Way::Controller,Key::Up,t+=0.1);m.keyUp(Way::Controller,Key::Up,t+=0.1);
        check(near(s.screen,0.47),"a volume touch being told: the controller's press of up is not taken (the brightness stays at 47%)");
        m.pressed(Way::Volume,Key::Down,t+=0.6);
        check(near(s.screen,0.4),"the volume touch told a press of down: the brightness goes down a tenth, to 40%");
        press(m,Key::Up,t);
        check(near(s.screen,0.5),"the volume touch over: the controller's press works again (50%)");
    }
    // 16. Round 9, settled point 4: the brightness is given back only while the screen still shows what the menu set.
    {
        Fake s;s.screen=0.47;Menu m;m.attach(&s);double t=80;
        told(m,Key::Down,t);told(m,Key::Down,t+=1);toldHold(m,Key::Up,t+=1);told(m,Key::Up,t+=1);
        s.screen=0.3; // The person (Control Centre) or auto-brightness set 30% meanwhile.
        m.giveBack("the tracked session ended");
        check(near(s.screen,0.3) && s.set.size()==1,"the screen changed since the menu set 50%: it stays at 30%, nothing given back");
        check(logged(s,"the brightness is left at 30%, set since the menu's 50% by the person or the phone; 47% is not given back (the tracked session ended)"),"the log says so");
        Fake p;p.screen=0.47;Menu n;n.attach(&p);t=90;
        told(n,Key::Down,t);told(n,Key::Down,t+=1);toldHold(n,Key::Up,t+=1);told(n,Key::Up,t+=1);
        p.screen=0.3;told(n,Key::Up,t+=1);
        check(near(p.screen,0.6) && n.ownBrightness() && near(*n.ownBrightness(),0.3),"the menu's next step after a change outside it: 60%, and 30% is now the one given back");
        check(logged(p,"the brightness was moved to 30% outside the menu, by the person or the phone, since the menu's 50%; 30% is now the brightness given back at the end"),
              "the log says so, without calling it the person's when auto-brightness may have set it (round 10, finding 12)");
        n.giveBack("the app was left");
        check(near(p.screen,0.3),"given back to 30%, the person's latest");
        Fake q;q.screen=0.47;Menu r;r.attach(&q);t=100;
        told(r,Key::Down,t);told(r,Key::Down,t+=1);toldHold(r,Key::Up,t+=1);told(r,Key::Up,t+=1);
        q.screen=0.505;r.giveBack("the tracked session ended");
        check(near(q.screen,0.47),"read back as 50.5% for the menu's 50% (within "+std::to_string(BrightnessSame)+"): given back to 47%");
    }
    // 17. Round 9, settled point 5: the link to the computer lost closes the menu at once; each cause of not being shown
    // is lifted by itself.
    {
        check(pose::linkLost(pose::State::Unavailable,pose::Reason::PeerDisconnected),"PeerDisconnected (the connection dropped, the channel closed, a write failed): the link is lost");
        check(!pose::linkLost(pose::State::Active,pose::Reason::None) && !pose::linkLost(pose::State::Unavailable,pose::Reason::StaleInput)
              && !pose::linkLost(pose::State::Unavailable,pose::Reason::TrackerUnavailable),"tracking working, stale input told by the computer, or no pose receiver: the link stands");
        Fake s;Menu m;m.attach(&s);double t=110;
        told(m,Key::Up,t);
        m.suspend(Cause::Link,"the link to the computer was lost");
        check(!m.open() && logged(s,"closed: the link to the computer was lost"),"the open menu closes at once, and the log says why");
        m.suspend(Cause::Question,"a question holds the screen");
        m.resume(Cause::Question,t+=1);told(m,Key::Up,t+=0.1);
        check(!m.open() && m.suspended(),"the question answered while the link is still lost: not shown, a press does nothing");
        // Round 10 (REVIEW-c9 point 4): a later state (Paused, Active) does not lift the link; only a new session's menu.
        m.resume(Cause::Link,t+=1);told(m,Key::Up,t+=0.1);
        check(!m.open() && m.suspended() && logged(s,"the menu stays off until a new session"),"another state after the link was lost: still suspended, a press does nothing");
        Menu fresh;Fake fs;fresh.attach(&fs);told(fresh,Key::Up,t+=0.1);
        check(fresh.open(),"a new session's menu: a press opens it");
    }
    // 18. Round 9: the computer's keys are timed from each message's arrival (docs/pose-channel-menu-keys.md), not from
    // the menu timer's next pass; two that arrive together are a press.
    {
        Fake s;Menu m;m.attach(&s);double now=120;MessageKeys k([&now]{return now;});
        k.push(Key::Up,true,false);now+=0.3;k.push(Key::Up,false,false);now+=0.05;k.apply(m,now);
        check(m.view().page==Page::Main && s.recenters==0,"up down and up 0.3 s apart by arrival, applied together later: a press (the menu opens)");
        now+=0.2;k.push(Key::Down,true,false);k.push(Key::Down,false,false);now+=0.9;k.apply(m,now);
        check(m.view().page==Page::Main && m.view().marked==Entry::Brightness,"down and up arriving together, applied 0.9 s later: a press (the mark moves; a hold would close)");
        now+=0.2;k.push(Key::Down,true,false);now+=0.6;k.push(Key::Down,false,false);now+=0.02;k.apply(m,now);
        check(!m.open(),"down and up 0.6 s apart by arrival, applied in one late pass: a hold (the menu closes)");
    }
    // 19. Round 9, settled point 3: the notices near the ends name the hold.
    {
        Fake s;Menu m;m.attach(&s);told(m,Key::Up,130);
        m.setNotice(Notice::UpHoldNotSeen);
        check(describe(m.view()).find("notice: a hold of volume up not seen")!=std::string::npos,"near the top: a hold of up not seen, in the menu's description");
        m.setNotice(Notice::DownHoldNotSeen);
        check(describe(m.view()).find("notice: a hold of volume down not seen")!=std::string::npos,"near the bottom: a hold of down not seen");
    }
    // 20. Round 10, REVIEW-c9 point 5: the computer's key held with no release (the channel stays open) keeps the menu
    // only until its hold acted; a release after a hold starts the five seconds again (the Android arm's bc6a6b6).
    {
        Fake s;Menu m;m.attach(&s);double t=140;
        press(m,Key::Up,t,Way::Computer);press(m,Key::Down,t,Way::Computer); // Open, brightness marked.
        const double down=t;m.keyDown(Way::Computer,Key::Up,down);
        for(double x=down;x<=down+HoldSeconds+CloseSeconds-0.05;x+=0.05)m.tick(x);
        check(m.view().page==Page::Brightness,"held: brightness chosen at 0.5 s; its page still up 4.95 s later, the key still down");
        m.tick(down+HoldSeconds+CloseSeconds+0.01);
        check(!m.open(),"5 s after the hold, no release: closed by itself");
        Fake r;Menu n;n.attach(&r);t=200;
        press(n,Key::Up,t,Way::Controller);press(n,Key::Down,t,Way::Controller);hold(n,Key::Up,t,Way::Controller); // The brightness page.
        const double d=t;n.keyDown(Way::Controller,Key::Up,d);n.tick(d+HoldSeconds);n.keyUp(Way::Controller,Key::Up,d+3);
        n.tick(d+HoldSeconds+CloseSeconds+0.1);
        check(n.open(),"a hold of up released 2.5 s after it acted: the five seconds start again at the release");
        n.tick(d+3+CloseSeconds);
        check(!n.open(),"and end 5 s after it");
    }
    // 21. Round 10, REVIEW-c9 point 6 (a): a cancelled key makes no action and leaves the menu where it is, its five
    // seconds as they were before the key went down (the Android arm's previousExpiry).
    {
        Fake s;Menu m;m.attach(&s);double t=230;
        press(m,Key::Up,t,Way::Computer);const double last=t-0.3;
        m.keyDown(Way::Computer,Key::Down,last+4.0);m.cancel(Way::Computer,Key::Down);
        m.tick(last+4.5);
        check(m.open() && m.view().marked==Entry::Recenter,"a key cancelled 4 s after the last: no action, the menu where it was");
        m.tick(last+CloseSeconds);
        check(!m.open(),"and it closes 5 s after the last key, as if the cancelled key had never gone down");
    }
    // 22. Round 10, REVIEW-c9 point 6 (b): a second key of the same way while one is down is not taken (the Android
    // arm's ViewerInputs); the first key goes on.
    {
        Fake s;Menu m;m.attach(&s);double t=250;
        press(m,Key::Up,t,Way::Controller); // Open, recenter marked.
        m.keyDown(Way::Controller,Key::Up,t);m.keyDown(Way::Controller,Key::Down,t+0.1);m.keyUp(Way::Controller,Key::Down,t+0.2);
        check(m.view().marked==Entry::Recenter && logged(s,"a second key of the phone's game controller (down) is not taken: its other key is down"),
              "the controller's down pressed while its up is down: not taken (the mark stays), and the log says so");
        m.keyUp(Way::Controller,Key::Up,t+0.3);
        check(m.view().marked==Entry::Brightness,"the up released before its hold: its press (the mark moves)");
    }
    // 24. Row 762i, continuation 11, settled point 4: once the link is lost the menu stays off until the next Catch, and a
    // press meanwhile shows, in the menu's place in both eyes, the line that says so and what to do, for the menu's usual
    // 5 s; the log has it. Only describe() and the log are read, so the same rows built on 55305723 are red by behaviour.
    {
        Fake s;Menu m;m.attach(&s);
        const auto now=[&]{return s.shown.empty()?std::string():describe(s.shown.back());};
        m.suspend(Cause::Link,"the pose channel closed, head tracking stopped");
        check(now().find("off until the next Catch")!=std::string::npos,"the link lost: the view says the menu is off until the next Catch, for the band's line ("+now()+")");
        const std::size_t before=s.shown.size();
        check(!m.begin(Way::Volume,Key::Up,260),"a volume press while the menu is off: not taken");
        check(now().find("the line why the menu is off shown")!=std::string::npos && s.shown.size()==before+1,"the press shows the line why, once, in the menu's place ("+now()+")");
        check(logged(s,"menu: off until the next Catch") && logged(s,"up of the volume buttons shows why for 5 s"),"the log has the press and why");
        m.tick(264.9);
        check(now().find("the line why")!=std::string::npos,"still shown 4.9 s after the press");
        m.begin(Way::Volume,Key::Down,264.95);
        check(logged(s,"down of the volume buttons shows why for 5 s (again)") && s.shown.size()==before+1,"a second press while it is shown: logged again, the line stays");
        m.tick(269.85);
        check(now().find("the line why")!=std::string::npos,"the second press starts the 5 s again: shown 4.9 s after it");
        m.tick(269.95);
        check(now().find("the line why")==std::string::npos && now().find("off until the next Catch")!=std::string::npos && logged(s,"the line why the menu is off went after 5 s"),
              "5 s after the last press the line goes, and the menu stays off ("+now()+")");
        Controller c(m);c.state(true,true,false,276);
        check(now().find("the line why")!=std::string::npos && logged(s,"up of the phone's game controller shows why"),"the phone's game controller's key shows it as well");
    }
    {
        Fake s;Menu m;m.attach(&s);
        m.suspend(Cause::Picture,"the picture stopped");m.begin(Way::Volume,Key::Up,270);
        check(s.shown.size()==1 && !logged(s,"shows why"),"the picture stopped, no lost link: a press shows no line (that screen says its own)");
    }
    // 25. Round 11, step 1: round 9's cut refused-touch-silent stayed green on 55305723, because the volume keys tell no
    // press for a touch the menu did not take (round 10) before the menu's own guard. The guard's own row: a touch refused
    // at begin() and told a press and a hold anyway does nothing.
    {
        Fake s;Menu m;m.attach(&s);
        m.keyDown(Way::Controller,Key::Up,280);
        check(!m.begin(Way::Volume,Key::Down,280.1),"the controller's key is down: the volume's touch is not taken");
        m.pressed(Way::Volume,Key::Down,280.2);m.held(Way::Volume,Key::Down,280.3);
        check(!m.open() && s.shown.size()==1,"told a press and a hold anyway: nothing happens, the menu stays closed");
    }
    std::printf(failures?"osd menu: %d checks failed\n":"osd menu: all checks passed\n",failures);
    return failures?1:0;
}
