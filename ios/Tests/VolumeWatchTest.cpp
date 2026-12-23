// SPDX-License-Identifier: GPL-3.0-or-later
// When the phone's volume is read, kept, given back and let go (Sources/VolumeWatch.hpp, row 762i, continuation 20, settled point
// 4): each thing iOS tells the desktop's screen, in each state that screen can be in. Setting and hearing take no time here; how
// they are kept apart when they do is VolumeKeeperTest's.
#include "../Sources/VolumeWatch.hpp"
#include <cstdio>
#include <string>
#include <vector>
using namespace flatheadset::osd;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());if(!ok)++failures;}
struct Fake : Screen {
    int backs=0;
    void show(const View&) override {}
    Recenter recenter() override {return {};}
    void goBack() override {++backs;}
    double brightness() override {return 0.5;}
    void setBrightness(double) override {}
    void log(const std::string&) override {}
};
struct Phone : VolumeHands, VolumeEars {
    Fake screen;Menu menu;std::vector<std::string> log;double value,now=100;std::string refuses;bool hears=false;
    int listens=0,ignored=0;std::vector<bool> told;std::vector<double> pending;VolumeWatch watch;
    explicit Phone(double own):value(own),watch(menu,*this,*this,[this](const std::string& l){log.push_back(l);}){menu.attach(&screen);}
    bool ready() override {return true;}
    bool set(double v) override {value=v;pending.push_back(v);return true;}
    double read() override {return value;}
    std::string listen() override {++listens;if(!refuses.empty())return refuses;hears=true;return {};}
    void ignore() override {++ignored;hears=false;}
    void readable(bool h) override {told.push_back(h);}
    void run(double seconds=1){for(double end=now+seconds;now<end;now+=0.02){for(;!pending.empty();){const double v=pending.front();pending.erase(pending.begin());if(hears)watch.changed(v,now);}watch.tick(now);}}
    void move(double v){value=v;pending.push_back(v);run();}
    void press(int d){move(value+d*0.05);}
    int count(const std::string& part) const {int n=0;for(const auto& l:log)if(l.find(part)!=std::string::npos)++n;return n;}
    int reads(const std::string& why) const {return count("("+why+")");}
    int presses() const {return count("volume: a press of ");}
    bool is(double v) const {return std::fabs(value-v)<1e-9;}
    void open(){watch.opened(now);run();}
    void ended(){menu.suspend(Cause::Ended,"ended");menu.giveBack("ended");watch.closed("the tracked session ended");}
};
constexpr Front Here{true,true},Away{true,false},Covered{false,true};
}
int main() {
    {
        Phone p(1.0);p.open();
        check(p.watch.listening() && p.watch.kept() && p.hears && p.told==std::vector<bool>{true} && !p.is(1.0) && p.reads("the desktop screen opened")==1,"the desktop opens: the volume is read, heard and kept inside the end");
        p.press(1);check(p.presses()==1,"   a press is a press");
        p.watch.appLeft();p.run();check(p.is(1.0) && !p.hears && !p.watch.listening() && !p.watch.kept(),"the app is left: his own back, and nothing is heard any more");
        p.watch.becameActive(Here,p.now);p.run();check(p.hears && p.watch.kept() && p.watch.keeper().own()==1.0,"   back: heard and kept again, his own is still full volume");
    }
    {   // Control Centre, an alert, the app switcher.
        Phone p(1.0);p.open();p.watch.resignedActive();p.run();check(p.is(1.0) && p.hears,"not active: his own is back at once, and still heard");
        p.move(0.4);p.watch.becameActive(Covered,p.now);p.run();check(!p.watch.kept() && p.is(0.4),"active again with another page on top: not read");
        p.watch.becameActive(Here,p.now);p.run();check(p.watch.kept() && p.watch.keeper().own()==0.4 && p.presses()==0 && p.reads("the app is active again")==1,"   with the desktop shown: read, and what he set meanwhile is his own");
    }
    {   // An interruption, whose end may come before or after the app is active.
        Phone p(1.0);p.open();p.watch.interruptionBegan();p.run();check(p.is(1.0) && p.watch.keys().paused(),"an interruption begins: his own back, no change is a key");
        p.watch.interruptionEnded(Away,p.now);p.run();check(!p.watch.kept() && p.reads("an interruption ended")==0,"   it ends while the app is not active: not read then");
        p.watch.interruptionEnded(Covered,p.now);p.run();check(!p.watch.kept(),"   nor with another page on top");
        p.watch.interruptionEnded(Here,p.now);p.watch.becameActive(Here,p.now);p.run();
        check(p.watch.kept() && p.reads("an interruption ended")==1 && p.reads("the app is active again")==1 && p.watch.keeper().own()==1.0 && p.presses()==0,"   it ends with the app active, and that is told too: read twice, his own is still full volume");
        p.watch.appLeft();const int lines=static_cast<int>(p.log.size());p.watch.interruptionBegan();p.watch.interruptionEnded(Here,p.now);check(static_cast<int>(p.log.size())==lines && !p.hears,"   the app was left: neither says anything");
    }
    {   // Headphones.
        Phone p(1.0);p.open();p.value=0.3;p.pending.clear();p.watch.routeChanged(2,p.now);p.run();
        check(p.watch.keeper().own()==0.3 && p.watch.kept() && p.reads("the audio route changed, reason 2")==1 && p.listens==1,"the audio route changes: the volume there is his own, kept from there");
        p.watch.resignedActive();p.watch.routeChanged(1,p.now);p.run();check(!p.watch.kept() && p.reads("the audio route changed, reason 1")==0,"   while the app is not active: not read, that comes as it is active again");
        p.watch.appLeft();p.watch.routeChanged(1,p.now);check(!p.watch.kept(),"   nor after it was left");
    }
    {   // The end screen: read, never kept.
        Phone p(1.0);p.open();p.press(-1);p.ended();const int listens=p.listens;p.watch.endScreen(Here,p.now);p.run();
        check(p.is(1.0) && p.screen.backs==0 && p.hears && p.listens==listens+1 && !p.watch.kept() && p.reads("the session ended")==1 && p.count("cannot be kept")==0,"the session ends: his own is back, the end screen stays and hears the buttons; that it cannot be kept is not said");
        const double at=p.value;p.watch.resignedActive();p.watch.becameActive(Here,p.now);p.run();check(p.is(at) && !p.watch.kept(),"   Control Centre over it and gone: read again, not kept");
        p.press(-1);check(p.screen.backs==1 && p.is(0.95),"   a press goes back, and the volume stays where he put it");
        Phone q(1.0);q.open();q.ended();q.watch.endScreen(Away,q.now);q.run();check(!q.hears,"it ends while the app is not active: not read then");
        q.watch.becameActive(Here,q.now);q.run();check(q.hears && !q.watch.kept() && q.is(1.0),"   read as it is active again, not kept");
        Phone r(1.0);r.open();r.ended();r.watch.endScreen(Covered,r.now);r.run();check(!r.hears,"it ends with another page on top: not read");
    }
    {   // The screen goes: nothing is read any more, whatever is told.
        Phone p(1.0);p.open();p.watch.closed("the desktop screen was left");p.run();const int listens=p.listens;
        p.watch.becameActive(Here,p.now);p.watch.interruptionEnded(Here,p.now);p.watch.routeChanged(2,p.now);p.run();
        check(p.is(1.0) && !p.hears && p.listens==listens && p.ignored==1,"the desktop's screen goes: his own back, nothing is read again");
    }
    {   // The buttons cannot be read.
        Phone p(0.5);p.refuses="no";p.open();check(!p.watch.listening() && !p.watch.kept() && p.told==std::vector<bool>{false} && p.count("menu: the volume buttons cannot be read: no")==1 && p.is(0.5),"iOS refuses the audio session: told, and logged with its reason; the volume is not touched");
        const auto lines=p.log.size();p.value=0.3;p.watch.routeChanged(1,p.now);p.watch.routeChanged(3,p.now);p.run();check(p.log.size()==lines && p.is(0.3),"   an audio route change meanwhile: nothing is read, nothing is said");p.value=0.5;
        p.refuses.clear();p.watch.becameActive(Here,p.now);p.run();check(p.watch.kept() && p.told==std::vector<bool>({false,true}),"   the next time it does not: heard, kept, and told");
        p.watch.changed(0.9,p.now);p.watch.appLeft();p.watch.changed(0.2,p.now);check(p.watch.keeper().own()!=0.2,"   a change that arrives after it was let go changes nothing");
    }
    std::printf(failures?"%d volume watch checks failed\n":"volume watch: all checks passed\n",failures);return failures?1:0;
}
