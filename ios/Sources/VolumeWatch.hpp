// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "VolumeKeeper.hpp"
// When the phone's volume is read, kept, given back and no longer listened to (row 762i, continuation 20, settled point 4): every
// decision about what iOS tells the tracked mode's screen of the volume. VolumeWatch.mm only passes on what it hears.
// Only the buttons are keys (round 9, settled point 2). Apple, UIApplication.State: an app is inactive while Control Centre, an alert
// or the app switcher covers it. So no change counts until the app is active again, and then the volume is read anew; also after an
// audio route change (headphones, Bluetooth: the volume is another route's now) and at the end of an interruption (a call, an
// alarm, Siri) if the app is active, else as it becomes active.
namespace flatheadset::osd {
// What iOS lets be heard of the volume, for whoever can listen.
struct VolumeEars {
    virtual ~VolumeEars()=default;
    virtual std::string listen()=0;       // Empty: the volume's changes are heard from now on (or were already). Else why not.
    virtual void ignore()=0;
    virtual void readable(bool heard)=0;  // Told to the person: whether the buttons can be read.
    virtual void lookLater(double){}      // Nothing is heard any more: VolumeMemory::look() that many seconds from now.
};
struct Front { bool visible=false,active=false; }; // The screen is the one shown; the app is active.
class VolumeWatch {
public:
    VolumeWatch(Menu& menu,VolumeHands& hands,VolumeEars& ears,VolumeKeys::Log log,VolumeMemory* memory=nullptr)
        :keys_(menu,log),hands_(hands),ears_(ears),log_(log),memory_(memory?*memory:mine_),keeper_(keys_,hands,log,&memory_){keys_.know(memory_.step);}
    VolumeWatch(const VolumeWatch&)=delete;VolumeWatch& operator=(const VolumeWatch&)=delete;
    void opened(double t){read("the desktop screen opened",t);}
    void becameActive(Front f,double t){if(f.visible)read("the app is active again",t);}
    // His own volume is back before Control Centre or another app shows it.
    void resignedActive(){keeper_.pause("the app is not active");}
    void interruptionBegan(){if(listening_)keeper_.pause("an interruption began");}
    void interruptionEnded(Front f,double t){if(listening_ && f.visible && f.active)read("an interruption ended",t);}
    // Apple, AVAudioSession.RouteChangeReason: 1 a new device is available, 2 the old one is not. Another reason (the category, an
    // override) says nothing of the volume, unless iOS names another output now (continuation 21, settled point 1).
    void routeChanged(unsigned long reason,double t) {
        if(!listening_ || keys_.paused())return;
        const std::string why="the audio route changed, reason "+std::to_string(reason);
        if(reason==1 || reason==2 || VolumeMemory::named(hands_.output()))keeper_.route(hands_.read(),t,why,keep_);
        else log_("volume: "+why+", no device came or went: nothing changes");
    }
    void changed(double volume,double t){if(!listening_)return;keeper_.changed(volume,t);if(keys_.stepLearned())memory_.step=keys_.step();}
    void tick(double t){keeper_.tick(t);}
    // The app was left: his own back. Active again, the volume is read as before.
    void appLeft(){back("the app was left");}
    // The desktop's screen goes, or its session ended (WHY): nothing is read any more, unless the end screen is left by a key.
    void closed(const std::string& why){back(why);open_=false;keep_=false;}
    // The end screen shows and a volume button goes back from it: the volume is read, and stays his.
    void endScreen(Front f,double t){open_=true;if(f.visible && f.active)read("the session ended",t);}
    bool listening() const {return listening_;}
    bool kept() const {return keeper_.kept();}
    double raised() const {return keeper_.raised();}
    const VolumeKeys& keys() const {return keys_;}
    const VolumeKeeper& keeper() const {return keeper_;}
private:
    VolumeKeys keys_;
    VolumeHands& hands_;
    VolumeEars& ears_;
    VolumeKeys::Log log_;
    VolumeMemory mine_;VolumeMemory& memory_; // The app's, which outlives this screen.
    VolumeKeeper keeper_;
    bool open_=true,keep_=true,listening_=false; // KEEP: the desktop is open; the end screen only reads the volume.
    void read(const std::string& why,double t) {
        if(!open_)return;
        const std::string refused=ears_.listen();ears_.readable(refused.empty());
        if(!refused.empty()){log_("menu: the volume buttons cannot be read: "+refused);return;}
        listening_=true;start(why,t);
    }
    void start(const std::string& why,double t){keeper_.start(hands_.read(),t,why,keep_);}
    void back(const std::string& why) {
        keeper_.giveBack(why);
        if(listening_){listening_=false;ears_.ignore();ears_.lookLater(InFlight);}
    }
};
}
