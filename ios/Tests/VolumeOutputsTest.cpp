// SPDX-License-Identifier: GPL-3.0-or-later
// The phone's volume per audio output, across the screens of the app and across the app's end (Sources/VolumeKeeper.hpp, VolumeWatch.hpp and
// VolumeMemory.hpp), on a phone of our own with a speaker and headphones, each with a
// volume. iOS tells a new output twice, as another volume and as a route change; Apple gives neither the order nor the time between
// them, so each row runs both orders, 1, 10 and 60 ms apart, with iOS naming the output never, with the volume, and with the notice.
#include "../Sources/VolumeWatch.hpp"
#include <cstdio>
#include <deque>
#include <memory>
#include <string>
#include <vector>
using namespace flatheadset::osd;
#if __has_include("../Sources/VolumeMemory.hpp")
#define MEMORY(m) ,&(m)
#define RAISED(w) (w).raised()
#define SINCE21 override
#else // The same rows on code without VolumeMemory.hpp, where they are red.
namespace {struct VolumeMemory { double step=0;VolumeMemory()=default;VolumeMemory(const std::string&,std::function<void(const std::string&)>){} void look(const std::string&,double,const VolumeKeys::Log&){} };}
#define MEMORY(m)
#define RAISED(w) 0.0
#define SINCE21
#endif
#if __has_include("../Sources/VolumeHome.hpp")
#include "../Sources/VolumeHome.hpp"
#define TIMED(text,save,clock) (text),(save),(clock)
#define WRITTEN(seconds) (seconds)
#else // The same rows on code without VolumeHome.hpp, where they are red: no class for the other pages, no time in a stored pair.
namespace {struct VolumeHomeHands : VolumeHands { virtual void later(double)=0; };
struct VolumeHome { template<class... T> explicit VolumeHome(T&&...){} void routeChanged(const std::string&,bool){} void becameActive(){} void settled(bool){} };}
#define TIMED(text,save,clock) (text),(save)
#define WRITTEN(seconds) -1.0
#endif
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());if(!ok)++failures;}
struct Fake : Screen {
    int backs=0;double bright=0.5;
    void show(const View&) override {}
    Recenter recenter() override {return {};}
    void goBack() override {++backs;}
    double brightness() override {return bright;}
    void setBrightness(double v) override {bright=v;}
    void log(const std::string&) override {}
};
struct Kind { bool rounds=false;double lag=0.02,delivery=0.007;const char* name="keeps a set value";double busy=0;bool snaps=false; }; // SNAPS: a press goes to the next whole step, and a set value stays as it is. BUSY: how late the app comes to what iOS told it.
const Kind Ways[]={{},{false,0.099,0.003,"keeps it, set after 99 ms"},{false,0.02,0.08,"keeps it, heard after 80 ms"},{true,0.02,0.007,"rounds it"},{true,0.099,0.003,"rounds it, set after 99 ms"},{true,0.02,0.08,"rounds it, heard after 80 ms"}};
enum { Speaker, Headphones };
enum Names { Never, WithTheVolume, WithTheNotice };
struct Phone : VolumeHands, VolumeEars {
    Kind way;double step,volume[2],own[2];int in=Speaker,told=Speaker;Names names=Never;double still=-1;double now=100; // STILL: iOS shows this volume yet, the output's own comes later.
    bool hears=false,takes=true,control=true,deaf=false; // DEAF: the next change is not told.
    std::vector<std::string> log;std::vector<double> lags; // LAGS: of the first settings, else WAY's.
    struct Later { double at;int what;double value,seen; };std::deque<Later> later; // A setting; a change delivered; look(); a route notice.
    Fake screen;Menu menu;VolumeMemory own_;VolumeMemory& memory;std::unique_ptr<VolumeWatch> watch;int sets=0,above=0;
    explicit Phone(double speaker,double headphones=0.6,Kind w={},double s=0.05,VolumeMemory* m=nullptr):way(w),step(s),volume{speaker,headphones},own{speaker,headphones},memory(m?*m:own_){
        if(w.rounds)for(int i=0;i<2;++i)own[i]=volume[i]=s*std::round(volume[i]/s);
        menu.attach(&screen);made();
    }
    // The desktop's screen is made anew: another watch, the app's memory.
    void made(){watch=std::make_unique<VolumeWatch>(menu,*this,*this,[this](const std::string& l){log.push_back(l);} MEMORY(memory));}
    bool ready() override {return true;}
    bool set(double v) override {
        if(!control)return false;
        const double lag=static_cast<std::size_t>(sets)<lags.size()?lags[sets]:way.lag;++sets;
        if(takes)later.push_back({now+lag,0,v,0});
        return true;
    }
    double read() override {return still>=0?still:volume[in];}
    std::string output() SINCE21 {return names==Never?std::string():(names==WithTheVolume?in:told)==Speaker?"Speaker|s":"Headphones|h";}
    std::string listen() override {hears=true;return {};}
    void ignore() override {hears=false;}
    void readable(bool) override {}
    void lookLater(double seconds) SINCE21 {later.push_back({now+seconds,2,0,0});}
    void become(double v){v=std::clamp(v,0.0,1.0);if(std::fabs(v-volume[in])<1e-9)return;volume[in]=v;later.push_back({now+way.delivery+way.busy,1,v,now+way.delivery});}
    // Every page of the app: what gives an output its own back when it is in use again (VolumeHome), as VolumeWatch.mm holds it.
    struct Home : VolumeHomeHands { Phone& p;VolumeHome home;explicit Home(Phone& q):p(q),home(q.memory,*this,[&q](const std::string& l){q.log.push_back(l);}){}
        bool ready() override {return true;} bool set(double v) override {++sets;return p.set(v);} double read() override {return p.read();} std::string output() SINCE21 {return p.output();}
        void later(double seconds) override {p.later.push_back({p.now+seconds,3,0,0});} int sets=0; };
    std::unique_ptr<Home> pages;bool active=true;
    void withPages(){pages=std::make_unique<Home>(*this);}
    void glance(double away=0.5,double then=1.1){watch->resignedActive();run(away);watch->becameActive({true,true},now);run(then);}
    void run(double seconds) {
        const double end=now+seconds;
        while(now<end-1e-9) {
            now+=0.001;
            if(in==Headphones && volume[in]>std::max(own[in],0.25)+0.002)++above;
            for(std::size_t i=0;i<later.size();)if(later[i].at<=now+1e-9) {
                const Later l=later[i];later.erase(later.begin()+static_cast<long>(i));
                if(l.what==0)become(way.rounds?step*std::round(l.value/step):l.value);
                else if(l.what==1){if(deaf)deaf=false;else if(hears)watch->changed(l.value,l.seen);}
                else if(l.what==3)pages->home.settled(active);
                else memory.look(output(),volume[in],[this](const std::string& s){log.push_back(s);});
            } else ++i;
            if(std::lround(now*1000)%33==0)watch->tick(now);
        }
    }
    void press(int d,double after=1.2) {
        const double at=volume[in]/step;become(way.rounds || way.snaps?step*(d>0?std::floor(at+1e-6)+1:std::ceil(at-1e-6)-1):volume[in]+d*step);run(after);
    }
    // The sound goes to TO: another volume (none if it stands the same there), and the notice, GAP apart.
    void plug(int to,int noticeFirst,double gap,double after=1.5) { // NOTICEFIRST 2: and until the volume comes the old output's is read.
        const std::string before=output();const double was=volume[in];in=to;const unsigned long why=to==Headphones?1:2;
        const auto heard=[&]{told=noticeFirst!=0?to:told;if(std::fabs(volume[in]-was)>1e-9)later.push_back({now+way.delivery+way.busy,1,volume[in],now+way.delivery});};
        const auto notice=[&]{told=to;if(noticeFirst==2)still=was;if(pages && active)pages->home.routeChanged(before,active);watch->routeChanged(why,now);};
        if(noticeFirst){notice();run(gap);still=-1;heard();}else{heard();run(way.delivery+gap);notice();}
        run(after);
    }
    void open(){watch->opened(now);run(0.6);}
    void quit(){watch->closed("the desktop is left");run(1.6);}
    void leave(){watch->resignedActive();run(0.02);watch->appLeft();run(1.6);}
    int count(const std::string& part) const {int n=0;for(const auto& l:log)if(l.find(part)!=std::string::npos)++n;return n;}
    int presses() const {return count("volume: a press of ")+count("volume: a hold of ");}
    double off() const {return volume[in]-own[in];}
    bool his() const {return std::fabs(off())<1e-6;}
};
std::string number(double v){char b[16];std::snprintf(b,sizeof(b),"%.4f",v);return b;}
// One row over all phones, names, orders, gaps and pairs of volumes. ACT plays it and says how many presses are his.
template<class Act> void outputs(const std::string& what,const std::vector<std::pair<double,double>>& owns,Act act) {
    for(const bool noticeFirst:{false,true})for(const double gap:{0.001,0.010,0.060}) {
        int ways=0,wrong=0,louder=0,made=0,lower=0,above=0;double most=0;std::string first;
        for(const Kind& w:Ways)for(const Names n:{Never,WithTheVolume,WithTheNotice})for(const double step:{0.05,1/16.0})for(const auto& o:owns) {
            Phone p(o.first,o.second,w,step);p.names=n;const int his=act(p,noticeFirst,gap);p.leave();
            ++ways;const bool l=p.off()>1e-6,m=p.presses()>his || p.screen.backs,below=p.off()<-1e-6;
            louder+=l;made+=m;above=std::max(above,p.above);
            // Where the phone rounds and iOS does not name the output at once, a step just before the notice can be his press or the output's
            // own: the lower of the two is given back (the named limit).
            if(below && w.rounds){++lower;most=std::max(most,-p.off()/step);}
            else if(!p.his())++wrong;
            if(first.empty() && (l || m || (below && !w.rounds)))first=std::string(w.name)+", names "+std::to_string(n)+", his "+number(p.own[p.in])+", left at "+number(p.volume[p.in])+", presses "+std::to_string(p.presses())+" of "+std::to_string(his);
        }
        char row[300];std::snprintf(row,sizeof(row),"%s; the %s first, %.0f ms apart: %d ways, louder than its own %d, not his own %d, presses made up %d; quieter on a phone that rounds %d (by at most %.0f steps); above its own for at most %d ms",
            what.c_str(),noticeFirst?"notice":"volume",gap*1000,ways,louder,wrong,made,lower,most,above);
        check(!louder && !wrong && !made && lower<=ways/8 && most<2.01 && above<=300,std::string(row)+(first.empty()?"":" ["+first+"]"));
    }
}
}
int main() {
    // Each output has its own volume. The pairs: full volume with headphones at 60 %, those a step from what the app keeps, and those at the same.
    const std::vector<std::pair<double,double>> pairs={{1.0,0.6},{1.0,0.8},{0.5,0.8},{0.5,0.55},{0.5,0.3},{0.05,0.6},{0.0,0.3},{0.5,0.5},{0.75,0.75}};
    outputs("headphones in, no press, he leaves while on them",pairs,[](Phone& p,bool n,double g){p.open();p.plug(Headphones,n,g);return 0;});
    outputs("headphones in 10 ms after a press, he leaves while on them",pairs,[](Phone& p,bool n,double g){p.open();p.press(1);p.press(-1,0.01);p.plug(Headphones,n,g);return 2;});
    outputs("headphones in, a press on them, he leaves while on them",pairs,[](Phone& p,bool n,double g){p.open();p.plug(Headphones,n,g);p.press(1);p.press(-1);return 2;});
    outputs("headphones in and out",pairs,[](Phone& p,bool n,double g){p.open();p.press(1);p.plug(Headphones,n,g);p.press(1);p.plug(Speaker,n,g);p.press(-1);return 3;});
    outputs("the phone silent, headphones in and out",{{0.0,0.0},{0.0,0.6},{0.0,1.0}},[](Phone& p,bool n,double g){p.open();p.plug(Headphones,n,g);p.plug(Speaker,n,g);return 0;});
    outputs("the phone silent, presses before, on the headphones and after",{{0.0,0.0},{0.0,0.6},{0.05,0.6}},[](Phone& p,bool n,double g){
        p.open();p.press(1);p.press(-1,0.01);p.plug(Headphones,n,g);p.press(1);p.press(-1);p.plug(Speaker,n,g);p.press(1);p.press(-1);return 6;});
    for(const Kind& w:Ways)for(const auto& o:pairs) { // iOS names the headphones and shows the speaker's volume yet; theirs is there and not told as he leaves.
        Phone p(o.first,o.second,w);p.names=WithTheNotice;p.open();p.still=p.volume[Speaker];p.in=p.told=Headphones;p.watch->routeChanged(1,p.now);p.run(0.005);p.still=-1;p.leave();
        check(p.his(),std::string("he leaves before the headphones' volume is told [a phone that ")+w.name+", his "+number(p.own[Speaker])+" and "+number(p.own[Headphones])+"]: nothing but their own is left on them (at "+number(p.volume[Headphones])+")");
    }
    for(const bool noticeFirst:{false,true}) { // A click of the brightness page that was the headphones.
        Phone p(0.5,0.55);p.names=WithTheNotice;p.open();p.press(1);p.press(-1);p.press(1,0.362);for(int i=0;i<8;++i)p.press(1,0.033);p.run(1.2);
        const bool page=p.menu.view().page==Page::Brightness;const double bright=p.screen.bright;p.plug(Headphones,noticeFirst,0.01);
        check(page && std::fabs(p.screen.bright-bright)<1e-9,std::string("the brightness page is open, headphones in, the ")+(noticeFirst?"notice":"volume")+" first: the brightness stays (at "+number(p.screen.bright)+", was "+number(bright)+")");
    }
    for(const bool noticeFirst:{false,true}) { // What was left on the output he is not on.
        Phone p(1.0);p.names=WithTheNotice;p.open();p.plug(Headphones,noticeFirst,0.01);p.leave();const double left=p.volume[Speaker];
        p.in=p.told=Speaker;p.made();p.open();p.leave();
        check(left<0.8 && p.his() && p.volume[Headphones]==0.6,std::string("he leaves while on the headphones, the ")+(noticeFirst?"notice":"volume")+" first: nothing is set on the speaker, which stands at "+number(left)+"; at the next opening there his full volume comes back at leaving (at "+number(p.volume[Speaker])+")");
    }
    for(const unsigned long reason:{0UL,3UL,4UL,6UL,7UL,8UL}) {
        Phone p(1.0);p.open();const int sets=p.sets;p.watch->routeChanged(reason,p.now);p.run(1.5);
        check(p.sets==sets && p.watch->keeper().own()==1.0 && p.watch->kept() && p.count("no device came or went")==1,"a route notice of reason "+std::to_string(reason)+": no device came or went, nothing of what is kept changes");
        p.press(1);p.leave();check(p.his() && p.presses()==1,"   a press after it is a press, and his own comes back");
    }
    {   // iOS says so of the same output.
        Phone p(1.0);p.names=WithTheVolume;p.open();p.watch->routeChanged(1,p.now);p.run(1.5);check(p.watch->keeper().own()==1.0 && p.count("the output is the same")==1,"a device came and the sound stays on the speaker: his own there is still full volume");
        p.leave();check(p.his(),"   and comes back");
    }
    {   // On the end screen a new output is no press either.
        for(const bool noticeFirst:{false,true}) {
            Phone p(1.0,0.9);p.names=WithTheVolume;p.open();p.menu.suspend(Cause::Ended,"ended");p.menu.giveBack("ended");p.watch->closed("the tracked session ended");p.watch->endScreen({true,true},p.now);p.run(1.5);
            p.plug(Headphones,noticeFirst,0.01);check(!p.screen.backs && p.his(),std::string("the end screen, headphones in, the ")+(noticeFirst?"notice":"volume")+" first: it stays, and sets nothing");
        }
    }
    // Only the setting whose echo came is forgotten.
    for(const bool rounds:{false,true})for(const double late:{0.3,0.7}) {
        Phone p(0.5,0.6,Kind{rounds,0.02,0.007,""});p.lags={0.02,late};p.open();p.press(1,0.05);p.press(1,2);const int seen=p.presses();p.leave();
        check(seen<=2 && p.his(),std::string("a setting that lands after a later one (")+number(late)+" s, a phone that "+(rounds?"rounds":"keeps")+" a set value): no press is made up (2 made, "+std::to_string(seen)+" seen), his own back (at "+number(p.volume[Speaker])+")");
    }
    for(const double late:{0.3,0.7}) { // The late one is his first press's, the volume near an end.
        Phone p(0.05);p.lags={0.02,late};p.open();p.press(1,0.9);p.press(-1);p.press(1,2.5);const int seen=p.presses();p.leave();
        check(seen==3 && p.his(),"a setting after a press lands "+number(late)+" s late, one after it is long there: no press is made up (3 made, "+std::to_string(seen)+" seen), his own back");
    }
    {   // The named limit: past InFlight a setting that lands where a press would is a press where the phone rounds.
        Phone p(0.5,0.6,Kind{});p.lags={0.02,3.0};p.open();p.press(1,0.05);p.press(1,5);check(p.presses()<=2,"a setting that answers after 3 s, a phone that keeps it: no press is made up ("+std::to_string(p.presses())+" seen of 2)");
    }
    // A step on its way as he leaves.
    for(const Kind& w:Ways)for(const double before:{0.001,0.005,0.03})for(const int d:{1,-1}) {
        Phone p(0.5,0.6,w);p.open();p.press(-d);p.press(d,before);p.leave();
        const int given=p.count("is given back"),back=p.count("his own 0.5000 is back"),has=p.count("the phone has its own");
        check(p.his() && given==1 && back==1 && !has,std::string("he presses ")+(d>0?"up ":"down ")+number(before*1000).substr(0,2)+" ms before he leaves [a phone that "+w.name+"]: his own is back (at "+number(p.volume[Speaker])+"), given back "+std::to_string(given)+" and told as back "+std::to_string(back)+" time(s)");
    }
    {
        Phone p(1.0);p.open();p.takes=false;p.leave();check(p.count("his own 1.0000 is given back")==1 && p.count("is back (")==0 && p.count("is not back")==1,"iOS does not take his own as he leaves: the log says that it was asked for and that it is not back, never that it is");
        p.takes=true;p.made();p.open();p.leave();check(p.his() && p.count("his own 1.0000 is back")==1,"   the next opening takes it up, and his own is back at leaving");
    }
    // The app ends while it keeps the volume.
    for(const bool rounds:{false,true})for(const double own:{1.0,0.0,0.05,0.5}) {
        std::string stored;const auto save=[&](const std::string& t){stored=t;};const Kind w{rounds,0.02,0.007,""};double kept=0;const std::string on=" [his own "+number(own)+", a phone that "+(rounds?"rounds":"keeps")+" a set value]";
        const auto killed=[&](Phone& p){p.names=WithTheVolume;p.open();p.press(1);p.press(-1);kept=p.volume[Speaker];};
        const auto reopened=[&](VolumeMemory& m,double volume,int in){auto p=std::make_unique<Phone>(volume,0.6,w,0.05,&m);p->names=WithTheVolume;p->in=p->told=in;p->own[Speaker]=own;return p;};
        {VolumeMemory m("",save);Phone p(own,0.6,w,0.05,&m);killed(p);}
        {   std::string after=stored;VolumeMemory m(after,save);auto p=reopened(m,kept,Speaker);p->open();p->press(1);p->press(-1);p->leave();
            check(p->his() && p->presses()==2 && (std::fabs(kept-own)<1e-3 || p->count("an earlier opening left")==1),"the app was ended while it kept "+number(kept)+": the next leaving gives his own back (at "+number(p->volume[Speaker])+")"+on);
            check(stored.empty(),"   and once: nothing is stored any more"+on);
            p->become(0.4);p->own[Speaker]=p->volume[Speaker];p->run(0.1);p->made();p->open();p->leave();check(p->his(),"   the next one keeps what he set since");
        }
        {VolumeMemory m("",save);Phone p(own,0.6,w,0.05,&m);killed(p);}
        {   VolumeMemory m(stored,save);auto p=reopened(m,0.65,Speaker);p->own[Speaker]=p->volume[Speaker];p->open();p->leave();
            check(p->his() && stored.empty(),"   moved since the app was ended: left so (at "+number(p->volume[Speaker])+")"+on);
        }
        {VolumeMemory m("",save);Phone p(own,0.6,w,0.05,&m);killed(p);}
        {   VolumeMemory m(stored,save);auto p=reopened(m,kept,Headphones);p->open();p->leave();const bool there=p->his() && p->volume[Speaker]==kept;
            p->in=p->told=Speaker;p->made();p->open();p->leave();
            check(there && p->his(),"   opened with headphones in: they keep their own, the speaker is not touched; opened on the speaker: his own back there (at "+number(p->volume[Speaker])+")"+on);
        }
    }
    {   // What is stored: nothing that names no output, and nothing at all once his own was seen back; text of another kind is passed over.
        std::string stored="-";VolumeMemory m("",[&](const std::string& t){stored=t;});
        {Phone p(1.0,0.6,{},0.05,&m);p.open();check(stored=="","an output iOS does not name is not stored");}
        Phone q(1.0,0.6,{},0.05,&m);q.names=WithTheVolume;q.open();check(stored.rfind("Speaker|s\t1.000000\t0.74",0)==0,"while it is kept: the output, his own and the app's are stored");q.leave();check(stored.empty(),"   his own was read back: nothing is stored");
        for(const char* text:{"Speaker|s","Speaker|s\t2\t0.75\t0.75\t0.01\n","Speaker|s\tnan\t0.75\t0.75\t0.01\n","Speaker|s\t1\t0.75\n","Speaker|s\t1\t0.75\t0.75\t0.01\tx\n","\t1\t0.75\t0.75\t0.01\n","\n\n"}) {
            VolumeMemory bad(text,nullptr);Phone p(0.75,0.6,{},0.05,&bad);p.names=WithTheVolume;p.open();check(p.watch->keeper().own()==0.75 && p.count("an earlier opening left")==0,"   stored text that is not ours: the volume is his");
        }
        check(q.count("|s")==0 && q.count("|h")==0,"the log names an output's kind, never its ID");
    }
    // The step the phone showed lasts as long as the app.
    for(const int steps:{16,20})for(const bool rounds:{false,true})for(const double own:{0.0,1.0}) {
        VolumeMemory app;Phone p(own,0.6,Kind{rounds,0.02,0.007,""},1.0/steps,&app);p.open();const double one=p.volume[Speaker];
        p.press(own>0.5?-1:1);p.press(own>0.5?1:-1);p.press(own>0.5?-1:1);p.leave();const double between=p.volume[Speaker];
        p.made();p.open();const double two=p.volume[Speaker];p.leave();
        const double first=own>0.5?0.75:0.25,then=own>0.5?1-4.0/steps:4.0/steps;char b[240];
        std::snprintf(b,sizeof(b),"a phone of %d steps that %s a set value, his own %s: heard at %.2f in the first opening, at %.2f from the second on (got %.4f, %.4f; his own between them %.2f)",steps,rounds?"rounds":"keeps",own>0.5?"full":"zero",first,then,one,two,between);
        check(std::fabs(one-first)<0.001 && std::fabs(two-then)<0.001 && between==own && p.his(),b);
    }
    // When the volume was raised, for the sentence.
    for(const auto& [own,raised]:std::vector<std::pair<double,double>>{{0.0,0.25},{0.05,0.25},{0.2,0.25},{0.3,0},{0.5,0},{1.0,0}}) {
        Phone p(own);p.open();const double now=RAISED(*p.watch);p.watch->resignedActive();const double off=RAISED(*p.watch);
        check(std::fabs(now-raised)<1e-9 && off==0,"his own is "+number(own)+": raised to "+number(now)+" while it is kept, "+number(off)+" once it is not");
    }
    {
        Phone p(0.0);p.takes=false;p.open();p.run(2);check(!p.watch->kept() && RAISED(*p.watch)==0,"a phone that takes no setting: nothing was raised");
        {   // The app was ended with the volume raised, and iOS shows no control to set it now: it is not the app that holds it there.
            VolumeMemory m("Speaker|s\t0.0\t0.25\t0.25\t0.0001\n",nullptr);Phone r(0.25,0.6,{},0.05,&m);r.names=WithTheVolume;r.control=false;r.open();r.run(1);check(!r.watch->kept() && RAISED(*r.watch)==0,"nothing can be set and nothing is kept: the raised sentence is not said");
        }
        Phone q(0.0,0.6);q.names=WithTheVolume;q.open();q.plug(Headphones,true,0.01);check(RAISED(*q.watch)==0,"silent, headphones in at 0.60: nothing is raised there");q.plug(Speaker,true,0.01);check(std::fabs(RAISED(*q.watch)-0.25)<1e-9,"   back on the silent speaker: raised");
    }

    // A press near a change of output belongs to the output it was made on. HIS is what the person has
    // there when he leaves; a volume above it is a fault, one below it is counted, and never more than the steps the row allows.
    struct Near { int ways=0,louder=0,quieter=0;double most=0,least=0;std::string first; };
    const auto judge=[](Near& n,Phone& p,double his,const std::string& how){
        ++n.ways;const double off=p.volume[p.in]-his;
#ifdef TRACE
        if(std::fabs(off)>1e-6 && (off>0 || off<-TRACE*p.step) && n.first.empty()){std::printf("TRACE %s, at %.4f, his %.4f\n",how.c_str(),p.volume[p.in],his);for(const auto& l:p.log)std::printf("   %s\n",l.c_str());n.first="t";}
#endif
if(off>1e-6){++n.louder;n.most=std::max(n.most,off);if(n.first.empty())n.first=how+": at "+number(p.volume[p.in])+", his "+number(his);}
        else if(off<-1e-6){++n.quieter;n.least=std::max(n.least,-off/p.step);}
    };
    const auto told=[](const std::string& what,const Near& n,int quieter,double steps,int louder=0){char b[420];
        std::snprintf(b,sizeof(b),"%s: %d ways, louder than his own %d (by at most %.4f), quieter %d (by at most %.2f steps)%s%s",what.c_str(),n.ways,n.louder,n.most,n.quieter,n.least,n.first.empty()?"":"; ",n.first.c_str());
        check(n.louder<=louder && n.quieter<=quieter && n.least<=steps+1e-3,b);};
    const std::vector<std::pair<double,double>> low={{0.5,0.0},{0.5,0.05},{1.0,0.2},{0.0,0.3},{0.0,0.6}};
    const auto ways=[&](auto act){for(const Kind& w:Ways)for(const Names n:{WithTheVolume,WithTheNotice})for(const double step:{0.05,1/16.0})for(const bool first:{false,true})for(const double gap:{0.001,0.010,0.060})for(const auto& o:low)
        act(w,n,step,first,gap,o,std::string(w.name)+", names "+std::to_string(n)+", step "+number(step)+(first?", notice first ":", volume first ")+number(gap)+", own "+number(o.first)+"/"+number(o.second));};
    for(const int between:{0,1,2}) {
        Near n;ways([&](const Kind& w,Names names,double step,bool first,double gap,std::pair<double,double> o,const std::string& how){
            for(const double before:{0.003,0.03,0.1,0.3})for(const int d:{1,-1}) {
                Phone p(o.first,o.second,w,step);p.names=names;p.open();p.plug(Headphones,first,gap);p.press(d,before);p.plug(Speaker,first,gap);
                if(between==1)p.glance();else if(between==2){p.leave();p.made();p.open();p.run(1);}
                p.plug(Headphones,first,gap);p.leave();judge(n,p,p.own[Headphones],how+(d>0?", up ":", down ")+number(before)+" before");
            }});
        told(std::string("a press on the headphones just before they come out")+(between==0?"":between==1?", a look at Control Centre":", the desktop left and opened again")+", in again",n,n.ways/20,1);
    }
    for(const int look:{0,1}) { // This press is on the speaker as it comes back, within the time the notices take: it moves his own there.
        Near n;ways([&](const Kind& w,Names names,double step,bool first,double gap,std::pair<double,double> o,const std::string& how){
            for(const double after:{0.1,0.3,0.6})for(const int d:{1,-1}) {
                Phone p(o.first,o.second,w,step);p.names=names;p.open();p.plug(Headphones,first,gap);if(look)p.glance();
                p.plug(Speaker,first,gap,after);const double his=std::clamp(p.own[Speaker]+d*step,0.0,1.0);p.press(d,1.6);p.leave();judge(n,p,his,how+(d>0?", up ":", down ")+number(after)+" after");
            }});
        told(std::string("headphones in")+(look?", a look at Control Centre":"")+", out again and a press on the speaker within a second",n,n.ways/2,1.01);
    }
    {   // What he sets in Control Centre within that time is his, and is not added to.
        Near n;ways([&](const Kind& w,Names names,double step,bool first,double gap,std::pair<double,double> o,const std::string& how){
            for(const int set:{0,1,2,5,9}) {
                Phone p(o.first,o.second,w,step);p.names=names;p.open();p.plug(Headphones,first,gap);p.plug(Speaker,first,gap,0.4);
                p.watch->resignedActive();p.run(0.3);const double his=set*step;p.become(his);p.run(0.3);p.watch->becameActive({true,true},p.now);p.run(1.2);p.leave();judge(n,p,his,how+", set to "+number(his));
            }});
        told("headphones in and out, and Control Centre opened at once, where he sets the speaker's volume (quieter only where he sets the very step the app had there)",n,n.ways/40,5);
    }
    {   // Silent headphones, a press on them just before they come out, a look, and a press on the speaker just before they go in again.
        Near n;ways([&](const Kind& w,Names names,double step,bool first,double gap,std::pair<double,double> o,const std::string& how){
            for(const double before:{0.02,0.08})for(const int d:{1,-1})for(const double last:{0.003,0.01}) {
                Phone p(1-o.first/2,0,w,step);p.names=names;p.open();p.plug(Headphones,first,gap);p.press(d,before);p.plug(Speaker,first,gap);p.glance();p.press(-1,last);p.plug(Headphones,first,gap);p.leave();
                judge(n,p,0,how);
            }});
        told("silent headphones, a press as they come out, a look at Control Centre, a press as they go in again",n,0,0);
    }
    {   // The same orders where iOS names no output, or where the app is 30 ms late with what it is told, on phones that keep a set value.
        const std::vector<std::pair<double,double>> pairs22={{0.0,0.0},{0.0,0.6},{0.5,0.0},{0.5,0.45},{1.0,0.2},{0.05,0.05}};
        const Kind busy{false,0.02,0.007,"keeps it, the app 30 ms late",0.03};
        const auto all=[&](auto act){for(const Kind& w:{Ways[0],Ways[1],busy})for(const Names n:{Never,WithTheVolume,WithTheNotice})for(const double step:{0.05,1/16.0})for(const int first:{0,1,2})for(const double gap:{0.001,0.010,0.060})for(const auto& o:pairs22)
            act(w,n,step,first,gap,o,std::string(w.name)+", names "+std::to_string(n)+", step "+number(step)+(first?first==2?", notice first, old volume read, ":", notice first ":", volume first ")+number(gap)+", own "+number(o.first)+"/"+number(o.second));};
        Near still,presses,twice,quick,unnamed;
        all([&](const Kind& w,Names names,double step,int first,double gap,std::pair<double,double> o,const std::string& how){
            {Phone p(o.first,o.second,w,step);p.names=names;p.open();p.plug(Headphones,first,gap,1.1);p.plug(Speaker,first,gap,1.1);p.leave();judge(still,p,p.own[p.in],how);}
            {Phone p(o.first,o.second,w,step);p.names=names;p.open();p.press(1);p.press(-1);p.plug(Headphones,first,gap);p.press(1);p.press(-1);p.plug(Speaker,first,gap);p.press(1);p.press(-1);p.leave();judge(presses,p,p.own[p.in],how);}
            for(const double before:{0.003,0.03,0.1,0.3})for(const int d:{1,-1}){Phone p(o.first,o.second,w,step);p.names=names;p.open();p.plug(Headphones,first,gap);p.press(d,before);p.plug(Speaker,first,gap);p.plug(Headphones,first,gap);p.leave();judge(names==Never?unnamed:twice,p,p.own[p.in],how+(d>0?", up ":", down ")+number(before));}
            for(const double stays:{0.1,0.3,0.7}){Phone p(o.first,o.second,w,step);p.names=names;p.open();p.plug(Headphones,first,gap);p.plug(Speaker,first,gap,stays);p.plug(Headphones,first,gap,stays);p.plug(Speaker,first,gap);p.leave();judge(names==Never?unnamed:quick,p,p.own[p.in],how+", "+number(stays)+" each");}
        });
        told("headphones in and out, named or not",still,0,0);
        told("the same with presses before, on them and after",presses,0,0);
        told("a press just before they come out, and in again",twice,0,0);
        told("in, out, in and out again within a second each",quick,0,0);
        told("those two where iOS names no output, and only the volume tells it (the named limit: counted)",unnamed,100,1,100);
        {   // On a phone that rounds, one step apart: what was heard around the leaving tells the output again.
            Near n;for(const int first:{0,1,2})for(const double gap:{0.001,0.010}){Phone p(0.5,0.45,Ways[3]);p.open();p.plug(Headphones,first,gap);p.press(1,0.003);p.plug(Speaker,first,gap);p.plug(Headphones,first,gap);p.leave();judge(n,p,p.own[p.in],std::string("first ")+std::to_string(first)+", gap "+number(gap));}
            told("unnamed, one step apart, a press just before they come out and in again, on a phone that rounds",n,0,0);
        }
    }
    {   // Unnamed, one step apart, and a look at Control Centre: what was left there is not looked for as if it had never been seen since.
        Near n;for(const int d:{1,-1})for(const double after:{0.1,0.3,0.6})for(const double gap:{0.001,0.010}){Phone p(0.5,0.45,Kind{false,0.02,0.007,"",0,true});p.open();p.plug(Headphones,false,gap);p.glance();p.plug(Speaker,false,gap,after);
            const double his=std::clamp(p.step*(std::round(p.volume[Speaker]/p.step)+d),0.0,1.0);p.press(d,1.6);p.leave();judge(n,p,std::max(his,0.45),std::string(d>0?"up ":"down ")+number(after)+", gap "+number(gap));}
        told("unnamed, one step apart, a look at Control Centre, out again and a press on the speaker",n,n.ways,3);
    }
    {   // One press is the one change of output's, never the next one's too.
        Near n,blind;int made=0;for(const Kind& w:Ways)for(const Names names:{WithTheVolume,WithTheNotice})for(const int first:{0,1,2})for(const double gap:{0.001,0.010})for(const double before:{0.01,0.1,0.3})for(const double stays:{0.1,0.3,0.6})for(const auto& o:low) {
            Phone p(o.first,o.second,w);p.names=names;p.open();p.press(1);p.press(-1,before);p.plug(Headphones,first,gap,stays);p.plug(Speaker,first,gap);p.leave();judge(n,p,p.own[p.in],std::string(w.name)+", own "+number(o.first)+"/"+number(o.second)+", "+number(before)+" before, "+number(stays)+" on them");made+=p.presses()>2;
        }
        for(const Kind& w:Ways)for(const Names names:{Never,WithTheVolume,WithTheNotice})for(const int first:{0,1,2})for(const double gap:{0.001,0.010})for(const int d:{1,-1})for(const double before:{0.01,0.1})for(const double stays:{0.1,0.3})for(const auto& o:low) {
            Phone p(o.first,o.second,w);p.names=names;p.open();p.plug(Headphones,first,gap);p.plug(Speaker,first,gap);p.press(d,before);p.plug(Headphones,first,gap,stays);p.plug(Speaker,first,gap,stays);p.plug(Headphones,first,gap);p.leave();judge(names==Never?blind:n,p,p.own[p.in],std::string(w.name)+", names "+std::to_string(names)+", own "+number(o.first)+"/"+number(o.second)+(d>0?", up ":", down ")+number(before)+" before, "+number(stays)+" each");
        }
        told("a press, headphones in and out again within a second, and in",n,n.ways/20,1.3);told("the same, unnamed (the named limit: counted)",blind,150,7.1,110);check(!made,"   and no press is made up ("+std::to_string(made)+")");
    }
    {   // A notice about no device, and iOS names another output all the same: that is the one in use now.
        Phone p(0.5);p.names=WithTheNotice;p.open();p.volume[Headphones]=p.own[Headphones]=p.volume[Speaker];p.in=p.told=Headphones;p.watch->routeChanged(4,p.now);p.run(1.5);const bool there=p.count("the sound goes from Speaker to Headphones")==1;
        p.press(1);p.leave();check(there && p.presses()==1 && p.his(),"a route notice of reason 4, and iOS names the headphones: they are the output in use, and the next press there is a press (their own back, at "+number(p.volume[Headphones])+")");
    }
    {   // Two steps delivered together twice look like a coarse step. That is taken for now, on this screen alone.
        Phone p(0.5);p.open();for(int i=0;i<2;++i){p.become(p.volume[Speaker]+0.1);p.run(1.2);}const double now=p.watch->keys().step();p.leave();p.made();p.open();
        check(std::fabs(now-0.1)<1e-3 && p.memory.step==0 && std::fabs(p.watch->keys().step()-1/16.0)<1e-9,"a step taken only for now ("+number(now)+") is not carried to the next screen (it begins with "+number(p.watch->keys().step())+")");
    }
    {   // The last press on the headphones reaches the app after the sound is on the speaker again: it is no press on the speaker.
        Near n;for(const Kind& w:{Ways[0],Ways[2],Kind{false,0.02,0.080,"keeps it, told 80 ms late"},Kind{false,0.02,0.099,"keeps it, told 99 ms late"},Kind{true,0.02,0.080,"rounds, told 80 ms late"},Kind{false,0.02,0.007,"keeps it, the app 30 ms late",0.03}})
        for(const Names names:{WithTheVolume,WithTheNotice})for(const bool look:{false,true})for(const int presses:{1,2})for(const int d:{1,-1})for(const double before:{0.001,0.010,0.030,0.070})for(const int first:{0,1,2})for(const double gap:{0.001,0.010,0.060})for(const auto& o:pairs) {
            Phone p(o.first,o.second,w);p.names=names;p.open();p.plug(Headphones,first,gap);if(look)p.glance();for(int i=0;i<presses;++i)p.press(d,i+1<presses?0.12:before);p.plug(Speaker,first,gap);p.leave();
            judge(n,p,p.own[p.in],std::string(w.name)+", names "+std::to_string(names)+(look?", a look":"")+", own "+number(o.first)+"/"+number(o.second)+", "+std::to_string(d*presses)+" presses, "+number(before)+" before, "+(first==2?"notice first, old volume read ":first?"notice first ":"volume first ")+number(gap));
        }
        told("the last press on the headphones reaches the app after they came out",n,n.ways/40,10.1);
    }
    {   // The same acts where the old output's volume is still read at the notice, with a look at Control Centre between.
        Near back,out,in,round;
        for(const Kind& w:Ways)for(const Names names:{WithTheVolume,WithTheNotice})for(const double step:{0.05,1/16.0})for(const int first:{0,2})for(const double gap:{0.001,0.010,0.060})for(const auto& o:pairs) {
            const std::string how=std::string(w.name)+", names "+std::to_string(names)+", step "+number(step)+(first?", old volume read ":", volume first ")+number(gap)+", own "+number(o.first)+"/"+number(o.second);
            for(const int d:{1,-1})for(const double before:{0.003,0.03}) {
                {Phone p(o.first,o.second,w,step);p.names=names;p.open();p.plug(Headphones,first,gap);p.press(d,before);p.plug(Speaker,first,gap);p.glance();p.plug(Headphones,first,gap);p.leave();judge(back,p,p.own[p.in],how+", "+std::to_string(d)+" "+number(before)+" before");}
                {Phone p(o.first,o.second,w,step);p.names=names;p.open();p.plug(Headphones,first,gap);p.glance();p.press(d,before);p.plug(Speaker,first,gap);p.leave();judge(w.rounds?round:out,p,p.own[p.in],how+", "+std::to_string(d)+" "+number(before)+" before");}
            }
            if(!w.rounds)for(const double before:{0.01,0.1}){Phone p(o.first,o.second,w,step);p.names=names;p.open();p.press(1);p.press(-1,before);p.plug(Headphones,first,gap);p.leave();judge(in,p,p.own[p.in],how+", "+number(before)+" before");}
        }
        told("a press just before they come out, a look on the speaker, and in again",back,back.ways/40,1);
        told("in, a look, a press on them, and out",out,out.ways/50,9.1);
        told("the same on phones that round",round,round.ways/20,9.1);
        // Never kept on them before: where a setting asked for just before lands on them before iOS shows their volume, nobody saw that volume.
        told("in just after a press, and he leaves on them (a named limit: counted)",in,in.ways/10,8.1,40);
    }
    {   // A press on an output as it comes: on a phone whose buttons go to the next whole step, less than a step down is a press too.
        Near n;for(const double own:{0.05,0.1})for(const double after:{0.1,0.3,0.6})for(const double gap:{0.001,0.010}){Phone p(own,0.45,Kind{false,0.02,0.007,"",0,true});p.names=WithTheNotice;p.open();p.plug(Headphones,false,gap);p.plug(Speaker,false,gap,after);p.press(-1,1.6);p.leave();judge(n,p,own-0.05,"own "+number(own)+", "+number(after)+" after, gap "+number(gap));}
        told("a press down on the speaker as it is back, on a phone that goes to whole steps",n,n.ways,0.3);
    }
    {   // The setting meant for the speaker lands on the headphones before iOS tells of them: a press right after counts from their own.
        Near n;for(const double own:{0.05,0.1})for(const int d:{1,-1})for(const double after:{0.1,0.3}){Phone p(0.9,own);p.names=WithTheNotice;p.open();p.plug(Headphones,false,0.06,after);p.press(d,1.6);p.leave();judge(n,p,own+d*0.05,"own "+number(own)+", "+std::to_string(d)+" "+number(after)+" after");}
        told("a press on the headphones as they come, the app's setting there already",n,0,0);
    }
    {   // Both stand at the same place, and he moved the speaker in Control Centre meanwhile: what comes there after the notice may be that. The quieter.
        Phone p(1.0,1.0,Ways[3]);p.names=WithTheVolume;p.open();p.plug(Headphones,true,0.01);p.volume[Speaker]=p.own[Speaker]=0.80;p.glance();p.plug(Speaker,2,0.06);p.leave();
        check(p.off()<=1e-6,"he moved the speaker by a step in Control Centre, and the headphones stand at the same place: his volume is no press (at "+number(p.volume[Speaker])+", his 0.8000)");
    }
    // An output in use again gets its own back on every page of the app.
    for(const Kind& w:Ways)for(const Names names:{WithTheVolume,WithTheNotice})for(const bool first:{false,true})for(const double own:{1.0,0.0}) {
        Phone p(own,0.6,w);p.names=names;p.withPages();p.open();p.plug(Headphones,first,0.01);p.quit();const double left=p.volume[Speaker];const int before=p.pages->sets;
        p.plug(Speaker,first,0.01,3.0);const std::string on=std::string(" [his own ")+number(own)+", "+w.name+", the "+(first?"notice":"volume")+" first, names "+std::to_string(names)+"]";
        check(std::fabs(left-own)>0.1 && p.his() && !before,"he left on the headphones, the speaker stood at "+number(left)+"; the headphones come out on another page: his own is back there (at "+number(p.volume[Speaker])+")"+on);
        const int sets=p.sets;p.plug(Headphones,first,0.01,3.0);p.plug(Speaker,first,0.01,3.0);check(p.sets==sets && p.volume[Headphones]==p.own[Headphones] && p.his(),"   in and out again: nothing more is set"+on);
    }
    {   // Not active, iOS lets an app set and hear nothing: it is done as the app is active again.
        Phone p(1.0);p.names=WithTheVolume;p.withPages();p.open();p.plug(Headphones,true,0.01);p.quit();p.active=false;p.plug(Speaker,true,0.01,2.0);const int sets=p.sets;const bool still=!p.his();
        p.pages->home.routeChanged("Headphones|h",false);p.pages->home.settled(false);p.run(1);check(still && p.sets==sets,"the headphones come out while the app is not active: nothing is set");
        p.active=true;p.pages->home.becameActive();p.run(3);check(p.his() && p.count("(the sound is on Speaker again)")==1 && p.count("his own 1.0000 is back")==1,"   the app is active again: his own is back, given back once and seen there");
    }
    {   // The desktop's screen answers for the volume while it is there, its end screen too.
        Phone p(1.0);p.names=WithTheVolume;p.withPages();p.open();p.plug(Headphones,true,0.01);p.plug(Speaker,true,0.01);p.pages->home.becameActive();p.run(2);check(p.pages->sets==0 && p.watch->kept(),"while the desktop is open the other pages set nothing");
    }
    {
        Phone p(1.0);p.names=WithTheVolume;p.withPages();p.open();p.plug(Headphones,true,0.01);p.quit();p.in=p.told=Speaker;p.become(0.4);p.own[Speaker]=0.4;p.run(0.1);p.pages->home.routeChanged("Headphones|h",true);p.run(3);
        check(p.his() && !p.pages->sets && p.count("left so")==1,"the speaker was moved since: left so, and said");
        p.pages->home.routeChanged("Speaker|s",true);p.run(2);check(p.count("left so")==1,"   a notice that leaves the sound where it was: nothing is looked at");
    }
    {   // Taken for the other output's volume, which is told late: the louder waits, the quieter does not.
        Phone p(1.0,0.75);p.names=WithTheNotice;p.withPages();p.open();const double kept=p.volume[Speaker];p.plug(Headphones,true,0.01);p.quit();const int sets=p.pages->sets;
        p.still=kept;p.in=p.told=Speaker;p.pages->home.routeChanged("Headphones|h",true);p.run(0.3);const bool waits=p.pages->sets==sets;p.still=-1;p.run(3);check(waits && p.his(),"full volume is given back only once the time of the notices is over");
        Phone q(0.0);q.names=WithTheVolume;q.withPages();q.open();q.plug(Headphones,true,0.01);q.quit();q.in=q.told=Speaker;q.pages->home.routeChanged("Headphones|h",true);q.run(0.15);check(q.his(),"a silent speaker is silent again at once (at "+number(q.volume[Speaker])+")");
    }
    {   // The same with his own a few steps from what was kept: its coming is no press.
for(const double own:{0.9,0.8})for(const double lag:{0.02,0.1,0.2}){Phone p(own,0.6,Kind{false,lag,0.007});p.names=WithTheVolume;p.withPages();p.open();p.plug(Headphones,true,0.01);p.quit();p.plug(Speaker,true,0.01,0.99);for(int i=0;i<3000 && !p.count("(the sound is on Speaker again)");++i)p.run(0.001);p.made();p.open();p.run(1);const int made=p.presses();p.leave();check(!made && p.his(),"the desktop opens just as "+number(own)+" is given back to the speaker, there after "+number(lag)+" s: no press is made up ("+std::to_string(made)+"), and his own at leaving (at "+number(p.volume[Speaker])+")");}
    }
    {   // Opened again while his own is on its way there.
        Phone p(1.0);p.names=WithTheVolume;p.withPages();p.open();p.plug(Headphones,true,0.01);p.quit();p.plug(Speaker,true,0.01,1.01);p.made();p.open();p.leave();check(p.his(),"the desktop opens as his own is on its way to the speaker: his own at leaving (at "+number(p.volume[Speaker])+")");
    }
    // A pair of an earlier run lowers always, and raises only for StoredPairRaises after it was written.
    {
        const auto line=[](double own,double value,double written){char b[160];if(written<0)std::snprintf(b,sizeof(b),"Speaker|s\t%.6f\t%.6f\t%.6f\t0.000050\n",own,value,value);else std::snprintf(b,sizeof(b),"Speaker|s\t%.6f\t%.6f\t%.6f\t0.000050\t%.0f\n",own,value,value,written);return std::string(b);};
        struct Case { double own,value,age;bool back;const char* what; };
        for(const Case& c:{Case{1.0,0.75,599,true,"599 s old"},{1.0,0.75,601,false,"601 s old"},{1.0,0.75,-5,false,"written by a clock that was ahead"},{0.0,0.25,599,true,"599 s old"},{0.0,0.25,90000,true,"a day old"},{0.0,0.25,-5,true,"written by a clock that was ahead"}}) {
            const double now=1e9;VolumeMemory m(TIMED(line(c.own,c.value,WRITTEN(now-c.age)),nullptr,[=]{return now;}));Phone p(c.value,0.6,{},0.05,&m);p.names=WithTheVolume;p.own[Speaker]=c.back?c.own:c.value;p.open();p.leave();
            check(p.his() && (c.back || p.count("too long ago to raise it")==1),std::string("a pair of an earlier run, ")+c.what+", his own "+number(c.own)+", the volume at "+number(c.value)+": "+(c.back?"his own is back":"left as it stands, and said")+" (at "+number(p.volume[Speaker])+")");
            if(c.age<0)continue;
            VolumeMemory o(TIMED(line(c.own,c.value,WRITTEN(now-c.age)),nullptr,[=]{return now;}));Phone q(0.5,c.value,{},0.05,&o);q.names=WithTheVolume;q.withPages();q.volume[Speaker]=c.value;q.in=q.told=Speaker;q.own[Speaker]=c.back?c.own:c.value;q.pages->home.becameActive();q.run(4);
            check(q.his(),"   the same on another page of the app (at "+number(q.volume[Speaker])+")");
        }
        for(const double own:{1.0,0.0}) { // Build 17 stored no time.
            const double value=own>0.5?0.75:0.25;VolumeMemory m(line(own,value,-1),nullptr);Phone p(value,0.6,{},0.05,&m);p.names=WithTheVolume;p.own[Speaker]=own>0.5?value:own;p.open();p.leave();
            check(p.his(),"a pair with no time, his own "+number(own)+": "+(own>0.5?"it never raises":"it lowers")+" (at "+number(p.volume[Speaker])+")");
        }
        {   // Its age is the time since the app was there, not since the first setting.
            double now=1e9,at=0;std::string stored;const auto save=[&](const std::string& t){stored=t;};{VolumeMemory m(TIMED(std::string(),save,[&]{return now;}));Phone p(1.0,0.6,{},0.05,&m);p.names=WithTheVolume;p.open();for(int i=0;i<30;++i){now+=61;p.run(0.05);}at=p.volume[Speaker];}
            now+=500;VolumeMemory m(TIMED(stored,save,[&]{return now;}));Phone p(at,0.6,{},0.05,&m);p.names=WithTheVolume;p.own[Speaker]=1.0;p.open();p.leave();check(p.his(),"half an hour on the desktop, the app ended, opened again 500 s later: his own is back (at "+number(p.volume[Speaker])+")");
        }
        {   // Within one run no pair has an age.
            double now=1e9;VolumeMemory m(TIMED(std::string(),nullptr,[&]{return now;}));Phone p(1.0,0.6,{},0.05,&m);p.names=WithTheVolume;p.open();p.plug(Headphones,true,0.01);p.leave();now+=90000;p.in=p.told=Speaker;p.made();p.open();p.leave();check(p.his(),"a day later in the same run: his own is back as before (at "+number(p.volume[Speaker])+")");
        }
        VolumeMemory wide("Speaker|s\t0.300000\t0.500000\t0.500000\t0.900000\t1000000000\n",nullptr);Phone p(0.75,0.6,{},0.05,&wide);p.names=WithTheVolume;p.open();check(p.watch->keeper().own()==0.75,"a stored pair near to everything is not ours: the volume is his");
    }
    {   // The desktop's screen goes without being closed first.
        Phone p(1.0);p.names=WithTheVolume;p.withPages();p.open();p.plug(Headphones,true,0.01);p.made();p.run(1);p.in=p.told=Speaker;p.pages->home.routeChanged("Headphones|h",true);p.run(2.5);
        check(p.his(),"the desktop's screen is gone without a word, and the headphones come out: his own is back on the speaker (at "+number(p.volume[Speaker])+")");
    }
    {   // The end screen answers for the volume itself: the other pages set nothing beside it.
        for(const double own:{1.0,0.0}){Phone p(own);p.names=WithTheVolume;p.withPages();p.open();p.plug(Headphones,true,0.01);p.watch->closed("the session ended");p.run(0.3);p.watch->endScreen({true,true},p.now);p.run(0.3);p.plug(Speaker,true,0.01,2.5);
        check(p.his() && p.pages->sets==0,"the end screen is there and the headphones come out: his own is back on the speaker, asked for by one of the two only (at "+number(p.volume[Speaker])+", his "+number(own)+")");}
    }
#if __has_include("../Sources/VolumeMemory.hpp")
    {   // A name with a tab in it does not break the stored text.
        std::string stored;VolumeMemory m("",[&](const std::string& t){stored=t;});VolumeMemory::Kept k;k.output="Bluetooth\tA|x";k.own=0.4;k.value=k.left=0.5;m.put(k);
        VolumeMemory again(stored,nullptr);const auto* found=again.at("Bluetooth A|x");check(found && std::fabs(found->own-0.4)<1e-6,"an output with a tab in its name is stored and read again");
    }
    {   // Eight outputs, and numbers no volume has.
        std::string stored;VolumeMemory m("",[&](const std::string& t){stored=t;});for(int i=0;i<8;++i){VolumeMemory::Kept k;k.output="Bluetooth|"+std::to_string(i);k.own=0.1*i;k.value=k.left=0.5;m.put(k);}
        int found=0;for(int i=0;i<8;++i)found+=VolumeMemory(stored,nullptr).at("Bluetooth|"+std::to_string(i))!=nullptr;check(found==8,"eight outputs are stored and read again ("+std::to_string(found)+")");
        VolumeMemory below("Speaker|s\t-0.500000\t0.750000\t0.750000\t0.016667\t1000000000\n",nullptr);check(!below.at("Speaker|s"),"a stored volume below zero is not ours");
    }
#endif
    {   // What stood there before the app set it back is no longer what the app left there.
        for(const bool told:{true,false}){std::string stored;const auto save=[&](const std::string& t){stored=t;};double pressed=0;
        {VolumeMemory m("",save);Phone p(1.0,0.6,{},0.05,&m);p.names=WithTheVolume;p.open();p.press(-1,0.012);pressed=p.volume[Speaker];p.deaf=!told;p.run(1);}
        VolumeMemory m(stored,save);Phone p(pressed,0.6,{},0.05,&m);p.names=WithTheVolume;p.open();p.leave();check(p.volume[Speaker]==pressed && p.count("moved since: left so")==1,std::string("the app is ended a second after a press, ")+(told?"":"the setting after it never told, ")+"and he puts the volume to where that press had it: his (at "+number(p.volume[Speaker])+")");
    }}
    {   // He moves the speaker in Control Centre just after it is back; a press then goes to the very step the app had there: his.
        Phone p(0.9,0.45,Ways[3]);p.names=WithTheVolume;p.open();const double had=p.volume[Speaker];p.plug(Headphones,true,0.01);p.plug(Speaker,true,0.01,0.05);
        p.watch->resignedActive();p.run(0.3);p.volume[Speaker]=p.own[Speaker]=had-0.05;p.watch->becameActive({true,true},p.now);p.run(0.1);p.press(1);p.leave();
        check(p.volume[Speaker]<=had+1e-6,"a step in Control Centre just after the headphones came out, then a press up: no louder than that press (at "+number(p.volume[Speaker])+", the press "+number(had)+")");
    }
    {   // The app is ended AFTER a press. From the moment the app hears of it the stored pair covers it.
        const double clock=1e9;int heard=0,wrong=0,unheard=0,limit=0;std::string first;
        for(const Kind& w:Ways)for(const double own:{0.0,0.05,1.0})for(const int d:{1,-1})for(int ms=1;ms<=160;++ms) {
            std::string stored;const auto save=[&](const std::string& t){stored=t;};double at=0;bool known=false;
            {VolumeMemory m(TIMED(std::string(),save,[=]{return clock;}));Phone p(own,0.6,w,0.05,&m);p.names=WithTheVolume;p.open();const std::size_t lines=p.log.size();p.press(d,ms/1000.0);known=p.log.size()>lines;p.run(0);at=p.volume[Speaker];}
            VolumeMemory m(TIMED(stored,save,[=]{return clock+30;}));Phone p(at,0.6,w,0.05,&m);p.names=WithTheVolume;p.volume[Speaker]=at;p.own[Speaker]=own;p.open();p.leave();
            const bool ok=p.his();(known?heard:unheard)++;if(!ok){(known?wrong:limit)++;if(known && first.empty())first=std::string(w.name)+", his "+number(own)+", "+std::to_string(ms)+" ms after";}
        }
        char b[300];std::snprintf(b,sizeof(b),"the app is ended 1 to 160 ms after a press it heard of: %d of %d ways without his own at the next leaving%s%s; the named limit, ended before iOS told the app of the press: %d of %d",wrong,heard,first.empty()?"":", first ",first.c_str(),limit,unheard);check(!wrong && heard>1000,b);
    }
    std::printf(failures?"%d volume output checks failed\n":"volume outputs: all checks passed\n",failures);return failures?1:0;
}
