// SPDX-License-Identifier: GPL-3.0-or-later
// The phone's volume kept and given back (Sources/VolumeKeeper.hpp, row 762i, continuations 19 and 20), against a phone of our
// own: it steps, repeats a held button, takes a setting late and delivers changes late or together, with the times Daniel's
// phone logged (builds 13 and 16). What iOS itself does with a setting only a phone can show.
#include "../Sources/VolumeKeeper.hpp"
#include <cstdio>
#include <deque>
#include <functional>
#include <string>
#include <vector>
using namespace flatheadset::osd;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());if(!ok)++failures;}
struct Fake : Screen {
    double screen=0.5;int backs=0,recenters=0;Notice notice=Notice::None;std::vector<Notice> notices;
    void show(const View& v) override {notice=v.notice;if(notices.empty() || notices.back()!=v.notice)notices.push_back(v.notice);}
    Recenter recenter() override {++recenters;return {};}
    void goBack() override {++backs;}
    double brightness() override {return screen;}
    void setBrightness(double v) override {screen=v;}
    void log(const std::string&) override {}
};
// SNAPS: a press goes to the next of its own steps; otherwise it adds one. ROUNDS: a set value goes to the nearest of its steps.
struct Kind { bool snaps=false,rounds=false;double lag=0.02,delivery=0.01;const char* name="keeps a set value, a press adds"; };
struct Phone : VolumeHands {
    Fake screen;Menu menu;std::vector<std::string> log;Kind way;
    double value,step=0.05,now=0;bool control=true,takes=true,shown=true,together=false;int sets=0,skips=0;
    VolumeKeys keys;VolumeKeeper keeper;
    struct Later { double at,value; };std::deque<Later> settings,deliveries;std::vector<double> asked;
    Phone(double own,Kind w):menu(),way(w),value(own),keys(menu,[this](const std::string& l){log.push_back(l);}),keeper(keys,*this,[this](const std::string& l){log.push_back(l);}) {menu.attach(&screen);}
    bool ready() override {return shown;}
    bool set(double v) override {if(!control)return false;++sets;asked.push_back(v);if(skips>0)--skips;else if(takes)settings.push_back({now+way.lag,v});return true;}
    double read() override {return value;}
    void open(){keeper.start(value,now,"the desktop screen opened",true);run(0.5);}
    void become(double v) {
        if(std::fabs(v-value)<1e-12)return;
        value=v;if(together && !deliveries.empty()){deliveries.back().value=v;return;}
        deliveries.push_back({now+way.delivery,v});
    }
    void button(int d) {
        double next=value+d*step;
        if(way.snaps){const double at=value/step;next=step*(d>0?std::floor(at+1e-6)+1:std::ceil(at-1e-6)-1);}
        become(std::clamp(next,0.0,1.0));
    }
    void run(double seconds) {
        const double end=now+seconds;
        while(now<end-1e-9) {
            now+=0.001;
            while(!settings.empty() && settings.front().at<=now+1e-9){const double v=settings.front().value;settings.pop_front();become(way.rounds?step*std::round(v/step):v);}
            while(!deliveries.empty() && deliveries.front().at<=now+1e-9){const double v=deliveries.front().value;deliveries.pop_front();keeper.changed(v,now);}
            if(static_cast<long>(std::lround(now*1000))%33==0)keeper.tick(now);
        }
    }
    void press(int d,double after=1.0){button(d);run(after);}
    // His phone's: the first repeat after 0.362 s, then a step every 0.033 s.
    void hold(int d,double seconds,double after=1.0) {
        button(d);double at=0.362;double done=0;
        while(at<=seconds){run(at-done);done=at;button(d);at+=0.033;}
        run(seconds-done);run(after);
    }
    int count(const std::string& part) const {int n=0;for(const auto& l:log)if(l.find(part)!=std::string::npos)++n;return n;}
    int presses(const char* d) const {return count(std::string("volume: a press of ")+d);}
    int holds(const char* d) const {const auto line=std::string("volume: a hold of ")+d;return static_cast<int>(std::count(log.begin(),log.end(),line));} // The whole line: a notice begins the same.
    bool near(double v) const {return std::fabs(value-v)<0.002;}
};
const Kind Ways[]={{false,false,0.02,0.01,"keeps a set value, a press adds"},{true,false,0.02,0.01,"keeps a set value, a press goes to its next step"},
    {true,true,0.02,0.01,"rounds a set value"},{false,false,0.099,0.001,"takes a setting after 99 ms"},{true,true,0.099,0.001,"rounds, and takes a setting after 99 ms"},{false,false,0.001,0.099,"delivers a change after 99 ms"}};
}
int main() {
    for(const Kind& w:Ways) {
        const std::string on=std::string(" [a phone that ")+w.name+"]";
        {   // Rule 1: read when the session begins, set back after each press, given back on leaving, both values in the log.
            Phone p(0.45,w);p.open();for(int i=0;i<12;++i)p.press(i%3?1:-1);
            check(p.presses("up")==8 && p.presses("down")==4,"twelve presses, twelve seen: up "+std::to_string(p.presses("up"))+", down "+std::to_string(p.presses("down"))+on);
            check(p.near(0.45),"   the volume stands where it was"+on);
            p.press(1);const int sets=p.sets;p.keeper.giveBack("the desktop screen was left");p.keeper.pause("the app is not active");check(p.sets<=sets+1,"he leaves, told twice before it took hold: given back once"+on);p.run(0.5);
            check(std::fabs(p.value-0.45)<1e-9 && p.sets<=sets+1,"he leaves: his own volume, exactly"+on);
            p.keeper.giveBack("again");p.keeper.pause("again");check(p.sets<=sets+1,"   once"+on);
        }
        {   // Rule 2: near an end the kept value is inside; his own is what he gets back.
            for(const double own:{1.0,0.95,0.0,0.05}) {
                Phone p(own,w);p.open();for(int i=0;i<6;++i)p.press(own>0.5?1:-1);
                check((own>0.5?p.presses("up"):p.presses("down"))==6,"his own is "+std::to_string(own)+": six presses towards that end, six seen"+on);
                check(own>0.5?p.value<=0.8+0.002:p.value>=0.2-0.002,"   kept inside the end: "+std::to_string(p.value)+on);
                const double kept=p.value;p.keeper.giveBack("the app was left");p.run(0.5);
                char both[80];std::snprintf(both,sizeof(both),"his own %.4f is given back, it was at %.4f",own,kept);
                check(std::fabs(p.value-own)<1e-9 && p.count(both)==1,"   his own back, both values in the log once"+on);
            }
            // Three steps in one delivery, from full volume, are steps and not the end.
            Phone p(1.0,w);p.open();p.hold(1,0.9);
            check(p.holds("up")==1 && p.presses("up")==0,"full volume, a hold of up: seen as a hold"+on);
        }
        {   // Rule 4: a hold whose repeats outrun the setting, both ways; nothing of the setting is a key.
            for(const int d:{1,-1}) {
                Phone p(0.45,w);p.open();p.press(1);const int ups=p.presses("up"),downs=p.presses("down");p.hold(d,1.0,1.5);
                check(p.holds(d>0?"up":"down")==1 && p.presses("up")==ups && p.presses("down")==downs && p.holds(d>0?"down":"up")==0,
                    std::string("a hold of ")+(d>0?"up":"down")+" for a second: one hold, no press, and its settings are no keys"+on);
                check(p.near(0.45),"   the volume is where it was"+on);
            }
        }
        for(const double soon:{0.45,0.2}) { // Rule 4: a press between the asking and the echo, or just after.
            Phone p(0.45,w);p.open();p.button(1);p.run(soon);p.button(-1);p.run(soon);p.button(-1);p.run(1.2);
            check(p.presses("up")==1 && p.presses("down")==2,"up, down and down again, "+std::to_string(soon)+" s apart: three presses"+on);
        }
        {   // Rule 3: Control Centre (the app is not active meanwhile).
            Phone p(0.95,w);p.open();p.press(-1);p.keeper.pause("the app is not active");p.run(0.3);check(std::fabs(p.value-0.95)<1e-9,"the app is not active: his own volume is what Control Centre shows"+on);
            p.become(0.35);p.run(0.3);const int seen=p.presses("up")+p.presses("down");p.keeper.start(p.value,p.now,"the app is active again",true);p.run(0.5);p.press(1);
            check(p.near(0.35) && p.presses("up")+p.presses("down")==seen+1,"   changed there: that is his own now, and kept"+on);
            p.keeper.giveBack("left");p.run(0.3);check(std::fabs(p.value-0.35)<1e-9,"   and what he gets back"+on);
        }
        {   // Rule 3: a jump of more than one delivery's steps, with the app active.
            Phone p(0.45,w);p.open();p.become(0.9);p.run(0.5);
            check(p.presses("up")==0 && p.count("0.9000 is the phone's own now")==1 && p.value<=0.8+0.002,"a jump to 0.90: no key, his own from now on, kept inside the end"+on);
            p.keeper.giveBack("left");p.run(0.3);check(std::fabs(p.value-0.9)<1e-9,"   and what he gets back"+on);
        }
        {   // Rule 3 undone: read again while kept (a route change that left the volume), his own does not become the kept one.
            Phone p(1.0,w);p.open();p.keeper.start(p.value,p.now,"the audio route changed",true);p.run(0.5);p.keeper.giveBack("left");p.run(0.3);
            check(std::fabs(p.value-1.0)<1e-9,"read again while it is kept inside the end: his own is still full volume"+on);
            Phone q(1.0,w);q.open();q.keeper.pause("the app is not active");q.keeper.start(q.value,q.now,"the app is active again",true);q.run(0.5);q.keeper.giveBack("left");q.run(0.3);
            check(std::fabs(q.value-1.0)<1e-9,"   nor when it is read before his own came back"+on);
        }
        {   // Two steps in the first delivery are no key; what they moved is set back, and his own stays.
            Phone p(0.45,w);p.open();p.become(p.value+0.1);p.run(0.6);p.keeper.giveBack("left");p.run(0.3);
            check(std::fabs(p.value-0.45)<1e-9 && p.presses("up")==0,"two steps delivered at once, first of all: no key, set back"+on);
        }
        {   // The end screen: the giving back is no press there, before or after it is read; one press goes back.
            Phone p(1.0,w);p.open();p.press(-1);p.keeper.giveBack("the tracked session ended");p.menu.suspend(Cause::Ended,"ended");p.menu.giveBack("ended");
            p.keeper.start(p.value,p.now,"the session ended",false);p.run(1.0);
            check(p.screen.backs==0 && std::fabs(p.value-1.0)<1e-9,"the session ends at full volume: his own comes back and the end screen stays"+on);
            p.press(-1);check(p.screen.backs==1 && p.near(0.95),"   a press of down goes back, and is not set back"+on);
        }
        {   // His hold of 19:25:21Z (build 16) with a release as he makes it, 0.32 s after the bar: two presses of up still raise it.
            Phone p(0.45,w);p.open();p.press(1);p.press(-1); // Opens; the mark goes on to Brightness.
            check(p.menu.view().marked==Entry::Brightness,"two presses: the menu is open, Brightness marked"+on);
            p.hold(1,0.5+0.033+0.32);check(p.menu.view().page==Page::Brightness && p.screen.notice==Notice::None,"held until 0.32 s after the bar: the bar is there, and no notice"+on);
            const double before=p.screen.screen;p.press(1);p.press(1);check(std::fabs(p.screen.screen-before-0.2)<1e-6,"   two presses of up: 20 % brighter"+on);
        }
    }
    {   // Changes that come together: the setting and the press after it as one.
        Kind w;w.lag=0.05;w.delivery=0.08;Phone p(0.45,w);p.together=true;p.open();
        for(const int d:{1,1,-1,-1,1}){p.button(d);p.run(0.06);p.run(0.5);}
        for(int i=0;i<8;++i){p.button(1);p.run(0.14);p.button(1);p.run(1.0);} // Eight in turn: every mark an asking can carry.
        check(p.presses("up")==19 && p.presses("down")==2,"a setting delivered with the press after it: the press is seen (up "+std::to_string(p.presses("up"))+", down "+std::to_string(p.presses("down"))+")");
    }
    {   // Told by the mark: the other button within the setting's own delay lands where the asking will.
        Kind w;w.lag=0.099;w.delivery=0.001;Phone p(0.45,w);p.open();p.button(1);p.run(0.05);p.button(-1);p.run(1.2);
        check(p.presses("up")==1 && p.presses("down")==1,"a phone that keeps a set value: down 50 ms after up, before the asking arrived, is a press");
        w.rounds=w.snaps=true;Phone q(0.45,w);q.open();q.button(1);q.run(0.05);q.button(-1);q.run(1.2);
        std::printf("NOTE: the same on a phone that rounds: %s (nothing in the value tells it from the app's setting; his quickest change of button was 442 ms)\n",q.presses("down")==1?"a press":"taken for the app's own setting");
        Phone r(0.45,w);r.open();r.button(1);r.run(0.16);r.button(-1);r.run(1.2);
        check(r.presses("down")==1,"   there, 160 ms after up it is a press");
    }
    {   // An own volume between two of the phone's steps.
        for(const double own:{0.43,0.46,0.48}){Kind w;w.snaps=true;Phone p(own,w);p.open();for(const int d:{1,-1,-1,1,1,-1})p.press(d);p.hold(1,0.9);
        check(p.presses("up")==3 && p.presses("down")==3 && p.holds("up")==1,"his own is "+std::to_string(own)+", between two steps: every press and the hold are seen");}
    }
    const auto old=[](Phone& p){return p.screen.notice;};
    for(const bool there:{false,true}) { // Rule 5: no control, or one that does not take.
        const std::string how=there?" (it reads back as another value)":" (no control to set)";
        Phone p(0.9,Kind{});p.control=there;p.takes=!there;p.open();
        check(!p.keeper.kept() && p.count("volume cannot be kept; each press")==1 && p.keys.notice()==Notice::NotKept,"it cannot be set: told after the second time"+how);
        check(there?p.sets==2:p.sets==0,"   asked twice, no more"+how);
        p.press(-1);check(p.menu.view().page==Page::Main && old(p)==Notice::NotKept,"   the menu that opens says it"+how);
        p.run(6);check(p.menu.view().page==Page::Closed && p.keys.notice()==Notice::None,"   and once: it is gone with that menu"+how);
        for(int i=0;i<3;++i)p.press(1);
        p.run(6);check(p.keys.notice()==Notice::UpNotSeen && p.near(1.0),"   then the notices stand as before, and each press moves the volume"+how);
        p.keeper.giveBack("left");p.run(0.3);check(p.near(1.0) && p.sets<=2,"   nothing is given back that was never taken"+how);
    }
    // Continuation 20, settled point 1: his own volume survives readings that come close together. Every way is played; one row each.
    const auto lost=[](const char* what,int ways,const std::string& bad){check(ways>0 && bad.empty(),std::string(what)+": "+std::to_string(ways)+" ways, his own back after each, no press made up"+(bad.empty()?"":"; not:"+bad));};
    struct Answers { const char* name;Kind way; };std::vector<Answers> phones;
    for(const double lag:{0.02,0.099,0.2}){phones.push_back({"keeps",{false,false,lag,0.001,""}});phones.push_back({"rounds",{true,true,lag,0.001,""}});}
    phones.push_back({"delivers late",{false,false,0.02,0.078,""}});
    const double Owns[]={0.0,0.05,0.5,1.0};
    const auto each=[&](const std::vector<double>& gaps,const std::function<void(Phone&,double)>& way,const char* what,int pressed=0,bool gone=false) {
        int ways=0;std::string bad;
        for(const auto& a:phones)for(const double own:Owns)for(const double g:gaps) {
            Phone p(own,a.way);way(p,g);++ways;p.run(1.5);
            const int seen=p.presses("up")+p.presses("down")+p.holds("up")+p.holds("down")+p.count("a click of");const bool kept=gone || p.keeper.kept() || p.menu.waitsToGoBack();
            p.keeper.giveBack("left");p.run(0.7);
            if(std::fabs(p.value-own)>1e-9 || seen>pressed || p.screen.backs || !kept){char b[90];std::snprintf(b,sizeof(b)," [%s after %.0f ms, own %.2f, %.0f ms: %.4f, seen %d]",a.name,a.way.lag*1000,own,g*1000,p.value,seen);bad+=b;}
        }
        lost(what,ways,bad);
    };
    const auto end=[](Phone& p){p.menu.suspend(Cause::Ended,"ended");p.menu.giveBack("ended");p.keeper.giveBack("the tracked session ended");p.keeper.start(p.value,p.now,"the session ended",false);};
    each({0,0.005,0.015,0.05,0.09},[](Phone& p,double g){p.open();p.keeper.pause("an interruption began");p.run(0.5);p.keeper.start(p.value,p.now,"the app is active again",true);p.run(g);p.keeper.start(p.value,p.now,"an interruption ended",true);},"read twice after an interruption, 0 to 90 ms apart");
    each({0,0.005,0.015,0.05},[](Phone& p,double g){p.keeper.start(p.value,p.now,"the desktop screen opened",true);p.run(g);p.keeper.start(p.value,p.now,"the audio route changed, reason 3",true);},"opened, and the audio route changes 0 to 50 ms later");
    each({0,0.005,0.05,0.3,0.6,0.9},[](Phone& p,double g){p.open();p.keeper.pause("the app is not active");p.run(g);p.keeper.start(p.value,p.now,"the app is active again",true);},"inactive and back within a second (his log, lines 1417 to 1425)");
    each({0.002,0.015,0.05,0.1,0.15},[&](Phone& p,double g){p.open();p.button(1);p.run(g);end(p);},"the session ends 2 to 150 ms after a press of up",1);
    each({0.002,0.015,0.05,0.1,0.15},[&](Phone& p,double g){p.open();p.button(-1);p.run(g);end(p);},"the session ends 2 to 150 ms after a press of down",1);
    for(const int d:{1,-1})each({0.1,0.2,0.4},[&](Phone& p,double g){p.open();p.button(d);p.run(0.362);for(int i=0;i<static_cast<int>(g/0.033);++i){p.button(d);p.run(0.033);}end(p);},d>0?"the session ends in the middle of a hold of up":"the session ends in the middle of a hold of down",1);
    each({0.002,0.015,0.05,0.15},[](Phone& p,double g){p.open();p.button(1);p.run(g);p.keeper.pause("the app is not active");p.keeper.giveBack("the app was left");},"the app is left 2 to 150 ms after a press of up",1,true);
    {   // A mark tells an echo however late it comes, across a reading.
        Phone p(1.0,{false,false,2.0,0.001,""});p.keeper.start(p.value,p.now,"the desktop screen opened",true);p.now=0.01;p.keeper.start(p.value,p.now,"again",false);p.run(4);
        check(p.presses("down")==0 && p.count("is the app's own setting")==1 && p.screen.backs==0,"a setting that takes two seconds: its echo is still the app's own");
    }
    {   // Settled point 2: a phone that rounds keeps the volume; a press may be lost there, none is ever made up.
        Kind w;w.snaps=w.rounds=true;
        for(const double own:{0.0,0.95,1.0}) {
            Phone p(own,w);p.open();for(int i=0;i<4;++i)p.press(own>0.5?1:-1);for(int i=0;i<4;++i)p.press(own>0.5?-1:1);
            bool any=false;for(const auto n:p.screen.notices)any=any || n!=Notice::None;
            check(p.keeper.kept() && p.presses("up")==4 && p.presses("down")==4 && !any && p.count("the phone rounds the value it is given")==1,"a phone that rounds, his own is "+std::to_string(own)+": kept, eight presses are eight, no notice, and the log says that it rounds");
        }
        for(const double lag:{0.45,0.6})for(const double own:Owns) {
            w.lag=lag;Phone p(own,w);p.open();p.run(3);
            check(p.presses("up")+p.presses("down")+p.holds("up")+p.holds("down")==0 && p.menu.view().page==Page::Closed && std::fabs(p.value-own)<1e-9 && p.keeper.kept()==(own==0.5),"a phone that rounds and takes "+std::to_string(static_cast<int>(lag*1000))+" ms, his own is "+std::to_string(own)+": what comes late opens no menu, and his own is back");
        }
        Phone k(0.5,Kind{});k.open();check(k.count("the phone keeps the value it is given")==1 && k.count("rounds")==0,"a phone that keeps a set value: the log says that");
        int ways=0,few=0,held=0;std::string more,quick;
        for(const auto& a:phones)for(const double own:Owns)for(const int first:{1,-1})for(double g=0.005;g<0.7;g=g<0.05?g+0.015:g<0.4?g+0.05:g<0.442?0.442:g+0.1) {
            Phone p(own,a.way);p.open();p.button(first);p.run(g);p.button(-first);p.run(g);p.button(first);p.run(1.2);++ways;
            const int same=p.presses(first>0?"up":"down"),other=p.presses(first>0?"down":"up");const bool all=same==2 && other==1;
            char b[90];std::snprintf(b,sizeof(b)," [%s after %.0f ms, own %.2f, %s first, every %.0f ms: %d and %d]",a.name,a.way.lag*1000,own,first>0?"up":"down",g*1000,same,other);
            if(same>2 || other>1)more+=b;
            if(p.holds("up")+p.holds("down")){++held;if(!a.way.rounds || 2*g>VolumeRepeat.together)more+=b+std::string(" and a hold");}
            if(!all){++few;if(g>=0.4419 || !a.way.rounds)quick+=b;}
        }
        check(more.empty(),"the other button, 5 to 700 ms after a press: "+std::to_string(ways)+" ways, never a press more than were made"+more);
        std::printf("NOTE: in %d of those ways, on a phone that rounds, the other button came and went within 112 ms: it is lost, and the two presses around it are a hold, as two presses so quick are on any phone\n",held);
        check(quick.empty() && few>0,"   all three seen at his quickest change of button (442 ms) and later, and at any time on a phone that keeps a set value; in "+std::to_string(few)+" quicker ways a rounding phone loses some"+quick);
    }
    {   // The setting takes hold too late: his own is given back first, and only the plain sentence is said.
        for(const double own:{0.0,1.0}) {
            Phone p(own,{false,false,0.4,0.001,""});p.open();p.run(1);
            check(!p.keeper.kept() && p.keys.notice()==Notice::NotKept && p.count("may have changed")==0,"it takes hold after 0.4 s: not kept, said once");
            check(std::fabs(p.value-own)<1e-9 && p.count("is given back")==1,"   what the app had moved is undone (at "+std::to_string(p.value)+")");
            p.press(own>0.5?-1:1);p.keeper.giveBack("left");p.run(1);check(std::fabs(p.value-(own>0.5?0.95:0.05))<1e-6,"   from then on the volume is his to move");
        }
        // It took hold, then the control is gone: his own cannot be shown to be back.
        Phone q(1.0,Kind{});q.open();q.control=false;q.press(-1);
        check(!q.keeper.kept() && q.keys.notice()==Notice::NotKeptMoved && std::fabs(q.value-1.0)>0.1,"kept near full, then the control is gone: said that the volume may have changed");
        q.control=true;q.keeper.giveBack("left");q.run(0.3);check(std::fabs(q.value-q.keeper.own())<1e-9,"   he pressed since: where he left it is his own now");
        Phone s(1.0,Kind{});s.open();s.takes=false;s.press(-1,0.4);s.takes=true;s.run(1.5);const auto n=s.keys.notice();
        check(!s.keeper.kept() && n==Notice::NotKeptMoved && s.count("is not seen to be back")==1,"   set and never taken: the same, once it had its time");
        s.run(4);s.press(-1);s.run(6);s.press(1);check(s.count("that the volume cannot be kept and may have changed is said")==1,"   and once: it goes with the menu that showed it");
    }
    {   // Settled point 8: the control goes while the volume is kept near full, he turns it down, the control returns.
        for(const double down:{0.2495,0.7,0.65}) {
            Phone p(1.0,Kind{});p.open();p.control=false;p.press(1);p.become(down);p.run(1);p.control=true;p.run(1);p.keeper.giveBack("left");p.run(0.7);
            check(std::fabs(p.value-down)<1e-9,"the control is gone, he turns the volume to "+std::to_string(down)+", the control returns: his later value wins (at "+std::to_string(p.value)+")");
            Phone q(1.0,Kind{});q.open();q.control=false;q.press(1);q.become(down);q.run(1);q.control=true;q.keeper.start(q.value,q.now,"the app is active again",true);q.run(1);q.keeper.giveBack("left");q.run(0.7);
            check(std::fabs(q.value-down)<1e-9,"   and across the next reading");
        }
    }
    {   // Settled point 3: the step the phone showed is kept across readings. What he hears near an end, before and after.
        for(const int steps:{16,20})for(const bool rounds:{false,true})for(const double own:{0.0,1.0}) {
            Kind w;w.snaps=w.rounds=rounds;Phone p(own,w);p.step=1.0/steps;p.open();const double before=p.value;
            p.press(1);p.press(own>0.5?1:-1);p.press(-1);p.press(own>0.5?-1:1);const double after=p.value;
            p.keeper.pause("the app is not active");p.run(0.5);p.keeper.start(p.value,p.now,"the app is active again",true);p.run(0.5);const double again=p.value;
            const double first=own>0.5?0.75:0.25,then=own>0.5?1-4.0/steps:4.0/steps;char b[200];
            std::snprintf(b,sizeof(b),"a phone of %d steps that %s a set value, his own %s: heard at %.2f until its step is known, then at %.2f, also after the volume is read again",steps,rounds?"rounds":"keeps",own>0.5?"full":"zero",first,then);
            check(std::fabs(before-first)<0.001 && std::fabs(after-then)<0.001 && std::fabs(again-then)<0.001,std::string(b)+" (got "+std::to_string(before)+", "+std::to_string(after)+", "+std::to_string(again)+")");
        }
    }
    {   // One failure between two that took hold is no reason to give up.
        Phone p(0.45,Kind{});p.open();p.takes=false;p.press(1,0.1);p.takes=true;p.run(1);check(p.keeper.kept() && p.near(0.45),"not taken once: asked again, and kept");
        Phone q(0.9,Kind{});q.shown=false;q.open();q.run(2);check(q.keeper.kept() && q.sets==0,"the screen is not up yet: nothing is asked, nothing has failed");q.shown=true;q.run(0.5);check(q.value<0.81,"   it is up: kept");
        // While it is kept no notice of an end shows, whatever a slow setting lets the volume reach.
        Kind w;w.lag=0.099;w.delivery=0.001;Phone r(0.9,w);r.open();r.press(1);r.press(-1);r.hold(1,2.0,0.2);bool any=false;for(const auto n:r.screen.notices)any=any || n!=Notice::None;check(!any,"kept: no notice shows, through a hold of two seconds");
    }
    {   // Continuation 21, settled point 7: a row for each line the second reader took away with every row green. SKIPS: settings iOS drops.
        Kind rounding;rounding.snaps=rounding.rounds=true;
        {   Phone p(0.45,Kind{});p.open();p.press(1,0.032);const double echo=p.value;p.button(1);const double there=p.value;p.keeper.start(there,p.now,"the session ended",false);
            p.keeper.changed(echo,p.now-0.002);p.deliveries.clear();p.button(-1);p.run(1.2);check(std::fabs(echo-0.45)<0.001 && p.count("is the app's own setting")>=2 && p.count("volume: step down, ")==1,"the echo of a setting from before the last reading: the next press is counted from the reading");
        }
        {   Phone p(0.45,Kind{});p.open();p.keeper.changed(0.95,p.now-5);p.run(0.5);p.keeper.giveBack("left");p.run(0.5);check(std::fabs(p.value-0.45)<1e-9 && p.keeper.own()==0.45,"a change from before the last reading is not his volume, however far it is");}
        {   Phone p(0.96,rounding);p.open();p.skips=9;for(int k=0;k<9 && p.value<0.949;++k)p.press(1,0.05);p.skips=2;p.run(3);
            check(std::fabs(p.value-0.95)<1e-9 && !p.keeper.kept() && p.count("is given back")==1 && p.count("is not seen to be back")==0,"it cannot be kept, and his presses had put it on the step next to his own already: nothing says that it may have changed");
        }
        {   Phone p(0.96,rounding);p.open();const double kept=p.value;p.skips=2;p.press(-1,2.0);
            check(kept<0.8 && !p.keeper.kept() && std::fabs(p.value-0.95)<1e-9 && p.count("is not seen to be back")==0 && p.keys.notice()==Notice::NotKept,"it cannot be kept, a phone that rounds, his own between two of its steps: the step next to it is his own back, and nothing says that it may have changed");
        }
        {   Phone p(0.5,Kind{});p.takes=false;p.open();p.press(1);check(!p.keeper.kept(),"the phone took no setting");p.takes=true;p.keeper.giveBack("left");p.run(0.5);check(std::fabs(p.value-0.55)<1e-9,"   where his press put it is his own: left so");}
        {   Phone p(0.45,rounding);p.open();p.skips=2;p.press(-1,0.2);p.become(0.7);p.run(0.6);const int first=p.count("not set: ");p.skips=1;p.press(1);
            check(first==1 && p.count("not set: ")==2 && p.keeper.kept(),"a setting dropped, one that stands where it was asked, one dropped: not twice in a row, so still kept");
        }
        {   Phone p(0.45,Kind{});p.open();p.skips=2;p.button(1);while(!p.count("not set: ") && p.now<3)p.run(0.001);const int first=p.count("not set: ");p.skips=1;p.keeper.start(p.value,p.now,"an interruption ended",true);p.run(1);
            check(first==1 && p.count("not set: ")==2 && p.keeper.kept(),"a setting dropped before the volume is read again and one after it: still kept");
        }
        {   Kind w;w.lag=0.1;Phone p(1.0,w);p.open();p.keeper.giveBack("an interruption began");p.run(0.02);p.become(0.4);p.run(1);check(std::fabs(p.value-0.4)<1e-9,"he sets another volume while his own is on its way back: his later one stays (at "+std::to_string(p.value)+")");}
    }
    // Rule 6: the figures, written out (his logs: 99 steps in 3.290 s; held on at least 0.260 s and at most 0.317 s after the bar).
    check(std::fabs(MeasuredStepTime-3.290/99)<0.0005,"the time of a step is his phone's: 33 ms");
    check(LetGo>=0.317 && LetGo<0.35,"let go no sooner than his longest logged hold after the bar");
    check(RoomSteps==20,"the room that gives, where the volume cannot be kept: 20 steps, his whole range (RoomSteps is "+std::to_string(RoomSteps)+")");
    check(StepsInOneDelivery==3 && std::fabs(LongestDelivery-0.099)<1e-9,"three steps in one delivery, 99 ms between two: his log's");
    std::printf(failures?"%d volume keeper checks failed\n":"volume keeper: all checks passed\n",failures);return failures?1:0;
}
