// SPDX-License-Identifier: GPL-3.0-or-later
// Sources/VolumeWatch.mm itself, run on Linux on Tests/ObjCRun's stand-ins for the audio
// session, its notifications, key-value observing and Apple's volume control: what the app asks of them, with what values, and what
// it does with what they say. Not here: what a phone's volume control does with a value set from code; only a phone shows that.
#include "ObjCRun/Kit.h"
#import <AVFoundation/AVFoundation.h>
#import "../Sources/VolumeWatch.h"
#include "../Session/SessionLog.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <unistd.h>
using namespace flatheadset;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());std::fflush(stdout);if(!ok)++failures;}
struct Fake : osd::Screen {
    int backs=0;
    void show(const osd::View&) override {}
    osd::Recenter recenter() override {return {};}
    void goBack() override {++backs;}
    double brightness() override {return 0.5;}
    void setBrightness(double) override {}
    void log(const std::string&) override {}
};
std::string logFile;std::size_t from=0;
std::string logged(){std::ifstream f(logFile);const std::string all(std::istreambuf_iterator<char>(f),{});return all.substr(std::min(from,all.size()));}
int count(const std::string& part){int n=0;const auto all=logged();for(auto i=all.find(part);i!=std::string::npos;i=all.find(part,i+1))++n;return n;}
bool p_at(double v){return std::fabs(kit::sound().volume-v)<2e-3;}
struct Phone {
    Fake screen;osd::Menu menu;UIViewController* page=[UIViewController new];UIWindow* window=[UIWindow new];FHVolumeWatch* watch=nil;std::vector<BOOL> told;
    explicit Phone(double own,bool without=false) {
        kit::sound()={};kit::sound().volume=static_cast<float>(own);kit::applicationActive(true);from=0;from=logged().size();
        menu.attach(&screen);kit::sound().without=without;kit::show(page,window);auto* heard=&told;
        @autoreleasepool {watch=[[FHVolumeWatch alloc] initWithMenu:&menu on:page.view readable:^(BOOL h){heard->push_back(h);}];watch.visible=YES;}
    }
    ~Phone(){@autoreleasepool {watch=nil;}kit::turn();}
    void run(double seconds=1){for(double end=kit::now()+seconds;kit::now()<end;){kit::sleep(1.0/30);@autoreleasepool {[watch tick:osd::steadySeconds()];}}}
    void open(){@autoreleasepool {[watch opened];}run();}
    void press(int d){kit::volume(std::min(1.0,std::max(0.0,static_cast<double>(kit::sound().volume)+d*0.05)));kit::turn();run();}
    void tell(NSString* what,NSDictionary* info=nil){kit::notify(what,info);run();}
    bool at(double v) const {return std::fabs(kit::sound().volume-v)<2e-3;}
};
}
int main() {
    // What an earlier run of the app left stored: it ended while it kept 0.75 on the headphones for his full volume there.
    // With the time it was written, a minute ago: without one, or with an old one, a pair raises nothing.
    [NSUserDefaults.standardUserDefaults setObject:kit::ns("Headphones|h\t1.000000\t0.750000\t0.750000\t0.020000\t"+std::to_string(static_cast<long>(std::time(nullptr))-60)+"\n") forKey:@"volume.kept"];
    const auto stored=[]{return std::string([NSUserDefaults.standardUserDefaults stringForKey:@"volume.kept"].UTF8String ?: "");};
    char folder[]="/tmp/fh-volume-XXXXXX";if(!mkdtemp(folder))return 2;logFile=std::string(folder)+"/log.txt";SessionLog::shared().open(logFile);
    auto& s=kit::sound();constexpr unsigned long Both=UIControlEventValueChanged|UIControlEventTouchUpInside;
    {
        Phone p(1.0);bool aside=false;@autoreleasepool {UIView* control=p.page.view.subviews.lastObject;aside=control.frame.origin.x<-1000 && !control.userInteractionEnabled;}
        check(s.controls==1 && aside && s.category.empty() && !s.active,"made: Apple's volume control stands outside the picture and takes no touch; nothing is asked of the sound yet");
        p.open();check(s.category=="ambient" && s.active && s.listeners==1 && p.told==std::vector<BOOL>{YES} && p.watch.listening && p.watch.kept,"the desktop opens: an ambient audio session, its volume observed once, the band told that the buttons are read");
        check(std::fabs(s.slider-0.75)<2e-3 && p.at(0.75) && !s.events.empty(),"at full volume the control's slider is set to 0.75, and the phone's volume is there (got "+std::to_string(s.slider)+", "+std::to_string(s.volume)+")");
        bool both=!s.events.empty();for(const auto e:s.events)both=both && e==Both;check(both,"   with each value the slider's two events are sent, value changed and touch up (without them iOS is not told)");
        p.press(1);check(count("volume: a press of up")==1 && p.at(0.75),"a press of volume up: one press, and the volume set back");
        [p.watch observeValueForKeyPath:@"outputVolume" ofObject:nil change:nil context:nullptr];check(s.strangers==1,"a change another part asked for: passed on, as Apple's page says");
        p.tell(UIApplicationWillResignActiveNotification);check(p.at(1.0) && s.listeners==1,"the app is not active: his own is back");
        kit::applicationActive(true);p.tell(UIApplicationDidBecomeActiveNotification);check(p.at(0.75) && s.listeners==1 && count("(the app is active again)")==1,"active again: kept from there, observed once");
        s.volume=0.3f;s.output="BluetoothA2DPOutput";s.id="b";p.tell(AVAudioSessionRouteChangeNotification,@{AVAudioSessionRouteChangeReasonKey:@2});check(count("(the audio route changed, reason 2)")==1 && p.watch.kept && p.at(0.3) && count("the sound goes from Speaker to BluetoothA2DPOutput")==1,"another audio output: read anew, with iOS's reason and the output's kind in the log");
        p.tell(AVAudioSessionInterruptionNotification,@{AVAudioSessionInterruptionTypeKey:@(static_cast<int>(AVAudioSessionInterruptionTypeBegan))});check(!p.watch.kept && count("(an interruption ended)")==0,"an interruption begins: the volume is let go");
        kit::applicationActive(false);p.tell(AVAudioSessionInterruptionNotification,@{AVAudioSessionInterruptionTypeKey:@(static_cast<int>(AVAudioSessionInterruptionTypeEnded))});check(!p.watch.kept,"   it ends while the app is not active: not read");
        kit::applicationActive(true);p.tell(AVAudioSessionInterruptionNotification,@{AVAudioSessionInterruptionTypeKey:@(static_cast<int>(AVAudioSessionInterruptionTypeEnded))});check(p.watch.kept && count("(an interruption ended)")==1,"   it ends with the app active: read and kept");
        p.watch.visible=NO;p.tell(UIApplicationDidBecomeActiveNotification);check(count("(the app is active again)")==1,"the screen is not the one shown: not read");
        @autoreleasepool {[p.watch appLeft];}check(s.listeners==0 && !s.active && !p.watch.listening && p.at(0.3),"the app is left: his own is there, nothing is observed, the audio session ends");
        @autoreleasepool {p.watch=nil;}check(s.controls==0,"the volume is no longer watched: Apple's control goes with it");
    }
    {   // Which audio output is in use, what is stored, and what outlives the screen.
        Phone p(0.75);s.output="Headphones";s.id="h";p.open();check(count("an earlier opening left 0.7500 here: his own is 1.0000, given back when he leaves")==1 && stored().find("Headphones|h\t1.000000")!=std::string::npos,"an earlier run of the app was ended with the headphones at 0.75: his own there is known from the app's settings");
        @autoreleasepool {[p.watch appLeft];}check(p.at(1.0) && count("is back")==0,"   he leaves: given back, and not told as back before it was read");p.run(1.2);check(count("his own 1.0000 is back (Headphones)")==1 && stored().find("Headphones")==std::string::npos,"   read a second later, with nothing observed any more: told as back, and no longer stored");
        check(count("|h")==0,"   the log names the output's kind, not its ID");
    }
    {
        Phone p(0.0);p.open();check(p.watch.kept && std::fabs(p.watch.raised-0.25)<1e-9 && stored().find("Speaker|s\t0.000000\t0.2")!=std::string::npos,"a silent phone: raised to 0.25, for the band, and stored with the output's name");
        s.output="Headphones";s.id="h";kit::volume(0.6);kit::turn();p.tell(AVAudioSessionRouteChangeNotification,@{AVAudioSessionRouteChangeReasonKey:@1});p.run(1);check(p.at(0.6) && p.watch.raised==0 && count("volume: a press of")==0,"   headphones at 0.6: nothing is raised there");
        s.output="Speaker";s.id="s";kit::volume(0.25);kit::turn();p.tell(AVAudioSessionRouteChangeNotification,@{AVAudioSessionRouteChangeReasonKey:@2});p.run(1);@autoreleasepool {[p.watch appLeft];}p.run(1.2);check(p.at(0.0),"   back on the speaker and left: silent again (at "+std::to_string(s.volume)+")");
        p.tell(AVAudioSessionRouteChangeNotification,@{AVAudioSessionRouteChangeReasonKey:@3});
    }
    {   // Apple does not say on which thread a change arrives: its time is when it was heard, not when the main thread came to it.
        Phone p(0.5);p.open();const double heard=osd::steadySeconds();kit::volume(0.55);usleep(300000);kit::turn();const auto all=logged();const auto at=all.rfind("step up, ");const auto s1=at==std::string::npos?at:all.find("), at ",at)!=std::string::npos?all.find("), at ",at)+6:all.find(", at ",at)+5;
        const double told=s1==std::string::npos?0:std::atof(all.c_str()+s1);check(std::fabs(told-heard)<0.1,"the main thread is 0.3 s late: the step has the time it was heard at (off by "+std::to_string(told-heard)+" s)");
    }
    {   // The end screen only reads the volume.
        Phone p(1.0);p.open();@autoreleasepool {p.menu.suspend(osd::Cause::Ended,"ended");p.menu.giveBack("ended");[p.watch closed:"the tracked session ended"];}
        const auto sent=s.events.size();@autoreleasepool {[p.watch endScreen];}p.run(2);
        check(p.at(1.0) && s.events.size()==sent && !p.watch.kept && p.watch.listening && p.screen.backs==0,"the session ends: his own is back, and the end screen sets no volume and does not close");
        p.press(-1);check(p.screen.backs==1 && p.at(0.95) && s.events.size()==sent,"   a press goes back, and the volume stays where he put it");
    }
    {   // What iOS refuses.
        Phone p(0.5);s.refusesCategory=true;p.open();check(p.told==std::vector<BOOL>{NO} && s.listeners==0 && count("menu: the volume buttons cannot be read: it could not be done")==1,"iOS refuses the sound category: told, with its reason in the log");
        s.refusesCategory=false;s.refusesActive=true;p.tell(UIApplicationDidBecomeActiveNotification);check(p.told.size()==2 && !p.told[1] && s.listeners==0,"   or to begin the audio session: the same");
        s.refusesActive=false;p.tell(UIApplicationDidBecomeActiveNotification);check(p.told.size()==3 && p.told[2] && p.watch.listening,"   then it does not: read");
        s.refusesActive=true;@autoreleasepool {[p.watch appLeft];}check(count("menu: the audio session did not end: it could not be done")==1 && s.listeners==0,"the audio session does not end: in the log");
    }
    {   // The control is not on the screen, has no slider, or iOS does not take its value.
        Phone p(1.0);kit::show(p.page,nil);p.open();check(s.events.empty() && p.at(1.0),"Apple's control is on no screen: nothing is sent to it");
        Phone n(1.0,true);n.open();n.run(3);check(s.events.empty() && count("not set: this iOS shows no control for it")==2 && !n.watch.kept && n.at(1.0) && n.menu.view().page==osd::Page::Closed,"Apple's control has no slider: not kept, his volume as it was, no menu");
        Phone h(1.0);s.holds=true;h.open();h.run(3);check(!s.events.empty() && !h.watch.kept && h.at(1.0),"iOS does not take the value: not kept, his volume as it was");
    }
    {   // The screen goes with no word before.
        {Phone p(1.0);p.open();}
        check(s.listeners==0 && !s.active,"the screen goes at once: nothing is left observed");
        kit::volume(0.2);kit::notify(UIApplicationDidBecomeActiveNotification);kit::turn();check(s.listeners==0,"   and what iOS says later reaches nobody");
    }
    {   // Every other page of the app. The pages' own part lives as long as the app: made once, last here.
        UIWindow* pages=[UIWindow new];UIViewController* first=[UIViewController new];kit::sound()={};kit::show(first,pages);__attribute__((objc_precise_lifetime)) FHVolumeHome* home=[[FHVolumeHome alloc] initIn:pages];
        const auto goes=[&](const char* output,const char* uid,double volume){id was=kit::route(s.output,s.id);s.output=output;s.id=uid;kit::volume(volume);kit::notify(AVAudioSessionRouteChangeNotification,@{AVAudioSessionRouteChangeReasonKey:@2,AVAudioSessionRouteChangePreviousRouteKey:was});};
        double left=0; // Where the speaker stood as the sound left it.
        {Phone p(1.0);p.open();left=s.volume;goes("Headphones","h",0.6);p.run(1.2);check(s.controls==1 && s.events.size()>0,"the desktop is there: the other pages put no control of their own in the window");@autoreleasepool {[p.watch closed:"the desktop is left"];}p.run(1.2);}
        const auto sent=s.events.size();check(p_at(0.6) && stored().find("Speaker|s\t1.000000")!=std::string::npos && s.controls==0,"the desktop is left on the headphones: the speaker's own stays stored");
        goes("Speaker","s",left);kit::sleep(0.5);check(p_at(0.75) && s.events.size()==sent && s.controls==0,"the headphones come out on another page: nothing louder is set while the notices may still come");
        kit::sleep(0.7);check(p_at(1.0) && s.controls==1 && s.events.size()==sent+1 && count("(the sound is on Speaker again)")==1,"   a second later the speaker has its own back, by Apple's control in the window");
        kit::sleep(1.2);check(s.controls==0 && stored().find("Speaker|")==std::string::npos && count("his own 1.0000 is back (Speaker)")==1 && s.listeners==0,"   seen there another second later: the control is gone, nothing of the speaker is stored, nothing is observed");
        {Phone p(0.0);p.open();left=s.volume;goes("Headphones","h",0.6);p.run(1.2);@autoreleasepool {[p.watch closed:"the desktop is left"];}p.run(1.2);}
        kit::applicationActive(false);goes("Speaker","s",left);kit::sleep(1.5);check(p_at(0.25),"the headphones come out while the app is not active: nothing is set");
        kit::applicationActive(true);kit::notify(UIApplicationDidBecomeActiveNotification);check(p_at(0.0),"   active again: the silent speaker is silent at once");kit::sleep(1.2);check(stored().find("Speaker|")==std::string::npos && s.controls==0,"   and that was read there");
        kit::notify(AVAudioSessionRouteChangeNotification,@{AVAudioSessionRouteChangeReasonKey:@3});check(p_at(0.0),"a route notice without the route before it: nothing owed, nothing set");
    }
    if(failures){std::ifstream f(logFile);std::printf("%s\n",std::string(std::istreambuf_iterator<char>(f),{}).c_str());}
    unlink(logFile.c_str());rmdir(folder);
    std::printf("%s\n",failures?(std::to_string(failures)+" checks failed").c_str():"volume glue: all checks passed");return failures?1:0;
}
