// SPDX-License-Identifier: GPL-3.0-or-later
// iStereoVR's on-screen menu (row 762i, continuation 7) against Daniel's words of 2026-12-19: volume up opens it, a press
// moves up, a hold chooses (a sub-menu, or recenter); volume down also opens it, a hold closes it or goes back one level;
// it goes away by itself after 5 seconds; in the brightness sub-menu a bar is shown and single presses of the two keys
// adjust it. Also the game controller's combination (its Menu button with the pad's up or down) as the same two keys,
// and the menu's parts in its box. The header is new in round 7, so the earlier branch cannot build this test; its red is
// shown by cutting each rule out of the new code.
#include "../Sources/OsdMenu.hpp"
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
void press(Menu& m,Key k,double& t){m.keyDown(k,t);t+=0.1;m.tick(t);m.keyUp(k,t);t+=0.3;m.tick(t);}
void hold(Menu& m,Key k,double& t){m.keyDown(k,t);for(int i=0;i<40;++i){t+=0.02;m.tick(t);}m.keyUp(k,t);t+=0.3;m.tick(t);}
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
        m.keyDown(Key::Up,t);m.tick(t+HoldSeconds-0.01);
        check(s.recenters==0 && m.open(),"held for less than "+std::to_string(HoldSeconds)+" s: not yet a hold");
        m.tick(t+HoldSeconds);
        check(s.recenters==1 && !m.open(),"held for "+std::to_string(HoldSeconds)+" s: recenter chosen, while still held, and the menu closes");
        m.keyUp(Key::Up,t+HoldSeconds+0.2);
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
        check(near(s.screen,0.0) && near(s.set.back(),0.0),"it stops at 0%");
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
        press(m,Key::Up,t=200);press(m,Key::Down,t);hold(m,Key::Up,t);
        m.keyDown(Key::Up,t);m.tick(t+8);check(m.open(),"on the brightness page a key held for 8 s keeps it open");
        m.keyUp(Key::Up,t+8);m.tick(t+8+CloseSeconds-0.01);check(m.open(),"released: open until 5 s later");
        m.tick(t+8+CloseSeconds);check(!m.open(),"then closed by itself");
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
        // Continuation 8: the notice's strip under the box, as wide, above the band, the same in both eyes.
        const auto band=inBothEyes(EyeElement::PoseBand,736,414);
        check(left.notice.y>=eyes[0].y+eyes[0].height && left.notice.y+left.notice.height<=band[0].y && near(left.notice.x,eyes[0].x) && near(left.notice.width,eyes[0].width)
            && near(right.notice.x-left.notice.x,368) && near(right.notice.y,left.notice.y),"the notice's strip under the box, above the band, at the same place in both eyes");
    }
    // 10. Continuation 8: a press and a hold told apart by the key's source (the volume buttons), the notice, and a key
    // cancelled when its channel ended.
    {
        Fake s;Menu m;m.attach(&s);
        m.pressed(Key::Down,1);
        check(m.view().page==Page::Main,"pressed(down) on the closed menu opens it");
        m.pressed(Key::Down,1.5);
        check(m.view().marked==Entry::Brightness,"pressed(down) moves the mark");
        m.held(Key::Up,2);
        check(m.view().page==Page::Brightness,"held(up) chooses the marked entry");
        m.setNotice(Notice::UpNotSeen);
        check(s.shown.back().notice==Notice::UpNotSeen && describe(m.view()).find("notice: volume up not seen")!=std::string::npos,"setNotice shows the notice in the open menu");
        m.busy(6.5);m.tick(7.4);
        check(m.open(),"busy restarts the five seconds");
        m.tick(11.6);
        check(!m.open(),"five seconds after the last key or touch: closed");
        View closed=m.view();
        check(describe(closed).find("notice")==std::string::npos,"a closed menu describes no notice");
        // A key down whose release never comes is cancelled: no hold, no press.
        Menu c;Fake cs;c.attach(&cs);double t=20;
        c.keyDown(Key::Up,t);c.cancel(Key::Up);c.tick(t+HoldSeconds+0.1);c.keyUp(Key::Up,t+HoldSeconds+0.2);
        check(!c.open() && cs.recenters==0,"a cancelled key neither holds nor presses");
    }
    // 11. The computer's keys (MENU_KEY) from the pose worker, applied at the screen's frame: down and up, a hold.
    {
        Fake s;Menu m;m.attach(&s);MessageKeys k;double t=30;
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
        m.pressed(Key::Down,t);m.pressed(Key::Down,t+=1);m.held(Key::Up,t+=1);m.pressed(Key::Up,t+=1);m.pressed(Key::Up,t+=1);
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
        m.pressed(Key::Up,t);m.keyDown(Key::Down,t+=0.1);
        m.suspend("the picture stopped");
        check(!m.open() && s.shown.back().page==Page::Closed,"suspended: the open menu closed at once");
        m.tick(t+=HoldSeconds+0.1);m.keyUp(Key::Down,t+=0.1);m.pressed(Key::Up,t+=0.1);m.held(Key::Up,t+=0.1);
        m.keyDown(Key::Up,t+=0.1);m.tick(t+=HoldSeconds+0.1);
        check(!m.open() && s.recenters==0,"keys do nothing while it cannot be shown (the hold that was down is dropped, a key held now neither)");
        m.resume(t+=1);m.keyUp(Key::Up,t+=0.1);m.tick(t+=0.1);
        check(!m.open(),"the picture back: a key that went down while it could not be shown makes no press when it comes up");
        m.pressed(Key::Up,t+=0.1);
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
    std::printf(failures?"osd menu: %d checks failed\n":"osd menu: all checks passed\n",failures);
    return failures?1:0;
}
