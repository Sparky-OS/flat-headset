// SPDX-License-Identifier: GPL-3.0-or-later
// The phone's volume per audio output, across the screens of the app and across the app's end (Sources/VolumeKeeper.hpp, VolumeWatch.hpp and
// VolumeMemory.hpp, row 762i, continuation 21, settled points 1 to 6), on a phone of our own with a speaker and headphones, each with a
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
#else // The same rows on the code before continuation 21, where they are red.
namespace {struct VolumeMemory { double step=0;VolumeMemory()=default;VolumeMemory(const std::string&,std::function<void(const std::string&)>){} void look(const std::string&,double,const VolumeKeys::Log&){} };}
#define MEMORY(m)
#define RAISED(w) 0.0
#define SINCE21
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
struct Kind { bool rounds=false;double lag=0.02,delivery=0.007;const char* name="keeps a set value"; };
const Kind Ways[]={{},{false,0.099,0.003,"keeps it, set after 99 ms"},{false,0.02,0.08,"keeps it, heard after 80 ms"},{true,0.02,0.007,"rounds it"},{true,0.099,0.003,"rounds it, set after 99 ms"},{true,0.02,0.08,"rounds it, heard after 80 ms"}};
enum { Speaker, Headphones };
enum Names { Never, WithTheVolume, WithTheNotice };
struct Phone : VolumeHands, VolumeEars {
    Kind way;double step,volume[2],own[2];int in=Speaker,told=Speaker;Names names=Never;double still=-1;double now=100; // STILL: iOS shows this volume yet, the output's own comes later.
    bool hears=false,takes=true,control=true;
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
    void become(double v){v=std::clamp(v,0.0,1.0);if(std::fabs(v-volume[in])<1e-9)return;volume[in]=v;later.push_back({now+way.delivery,1,v,now+way.delivery});}
    void run(double seconds) {
        const double end=now+seconds;
        while(now<end-1e-9) {
            now+=0.001;
            if(in==Headphones && volume[in]>std::max(own[in],0.25)+0.002)++above;
            for(std::size_t i=0;i<later.size();)if(later[i].at<=now+1e-9) {
                const Later l=later[i];later.erase(later.begin()+static_cast<long>(i));
                if(l.what==0)become(way.rounds?step*std::round(l.value/step):l.value);
                else if(l.what==1){if(hears)watch->changed(l.value,l.seen);}
                else memory.look(output(),volume[in],[this](const std::string& s){log.push_back(s);});
            } else ++i;
            if(std::lround(now*1000)%33==0)watch->tick(now);
        }
    }
    void press(int d,double after=1.2) {
        const double at=volume[in]/step;become(way.rounds?step*(d>0?std::floor(at+1e-6)+1:std::ceil(at-1e-6)-1):volume[in]+d*step);run(after);
    }
    // The sound goes to TO: another volume (none if it stands the same there), and the notice, GAP apart.
    void plug(int to,bool noticeFirst,double gap) {
        const double was=volume[in];in=to;const unsigned long why=to==Headphones?1:2;
        const auto heard=[&]{told=noticeFirst?to:told;if(std::fabs(volume[in]-was)>1e-9)later.push_back({now+way.delivery,1,volume[in],now+way.delivery});};
        const auto notice=[&]{told=to;watch->routeChanged(why,now);};
        if(noticeFirst){notice();run(gap);heard();}else{heard();run(way.delivery+gap);notice();}
        run(1.5);
    }
    void open(){watch->opened(now);run(0.6);}
    void leave(){watch->resignedActive();run(0.02);watch->appLeft();run(1.6);}
    int count(const std::string& part) const {int n=0;for(const auto& l:log)if(l.find(part)!=std::string::npos)++n;return n;}
    int presses() const {return count("volume: a press of ")+count("volume: a hold of ");}
    double off() const {return volume[in]-own[in];}
    bool his() const {return std::fabs(off())<1e-6;}
};
std::string number(double v){char b[16];std::snprintf(b,sizeof(b),"%.4f",v);return b;}
// One row of settled point 1 over all phones, names, orders, gaps and pairs of volumes. ACT plays it and says how many presses are his.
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
    // Settled point 1. The pairs hold the second reader's: full volume with headphones at 60 %, those a step from what the app keeps, and those at the same.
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
    // Settled point 2: only the setting whose echo came is forgotten.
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
    // Settled point 3: a step on its way as he leaves.
    for(const Kind& w:Ways)for(const double before:{0.001,0.005,0.03})for(const int d:{1,-1}) {
        Phone p(0.5,0.6,w);p.open();p.press(-d);p.press(d,before);p.leave();
        const int given=p.count("is given back"),back=p.count("his own 0.5000 is back"),has=p.count("the phone has its own");
        check(p.his() && given==1 && back==1 && !has,std::string("he presses ")+(d>0?"up ":"down ")+number(before*1000).substr(0,2)+" ms before he leaves [a phone that "+w.name+"]: his own is back (at "+number(p.volume[Speaker])+"), given back "+std::to_string(given)+" and told as back "+std::to_string(back)+" time(s)");
    }
    {
        Phone p(1.0);p.open();p.takes=false;p.leave();check(p.count("his own 1.0000 is given back")==1 && p.count("is back (")==0 && p.count("is not back")==1,"iOS does not take his own as he leaves: the log says that it was asked for and that it is not back, never that it is");
        p.takes=true;p.made();p.open();p.leave();check(p.his() && p.count("his own 1.0000 is back")==1,"   the next opening takes it up, and his own is back at leaving");
    }
    // Settled point 4: the app ends while it keeps the volume.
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
    // Settled point 5: the step the phone showed lasts as long as the app.
    for(const int steps:{16,20})for(const bool rounds:{false,true})for(const double own:{0.0,1.0}) {
        VolumeMemory app;Phone p(own,0.6,Kind{rounds,0.02,0.007,""},1.0/steps,&app);p.open();const double one=p.volume[Speaker];
        p.press(own>0.5?-1:1);p.press(own>0.5?1:-1);p.press(own>0.5?-1:1);p.leave();const double between=p.volume[Speaker];
        p.made();p.open();const double two=p.volume[Speaker];p.leave();
        const double first=own>0.5?0.75:0.25,then=own>0.5?1-4.0/steps:4.0/steps;char b[240];
        std::snprintf(b,sizeof(b),"a phone of %d steps that %s a set value, his own %s: heard at %.2f in the first opening, at %.2f from the second on (got %.4f, %.4f; his own between them %.2f)",steps,rounds?"rounds":"keeps",own>0.5?"full":"zero",first,then,one,two,between);
        check(std::fabs(one-first)<0.001 && std::fabs(two-then)<0.001 && between==own && p.his(),b);
    }
    // Settled point 6: when the volume was raised, for the sentence.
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
    std::printf(failures?"%d volume output checks failed\n":"volume outputs: all checks passed\n",failures);return failures?1:0;
}
