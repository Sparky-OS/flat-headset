// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "OsdMenu.hpp"
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
// The volume buttons as the menu's two keys, as far as iOS lets an app see them (row 762i, continuation 8). Apple's
// AVAudioSession outputVolume: "Only the user can directly set the system volume", and "You can observe changes to the
// value of this property by using Key-value observing." So the app sees a press only as the volume it changed: each press
// moves the phone's volume (iOS's rule, said to the person), and a press that cannot move it (volume up at the top,
// volume down at the bottom) is not seen at all. Nothing here sets the volume back or reaches into the system's views.
// A held button: iOS repeats its step while it is held. Apple's pages do not say after how long the first repeat comes nor
// how often the next ones come; RepeatTiming below takes both, and every step is logged with its time and the time since
// the step before, so the phone's own numbers can be read from the log (round 9, settled point 1).
//   A touch is one step, or steps in the same direction that come as iOS's repeat (gap() below).
//   One step, and no repeat in its window: a press, told when the window and DeliveryMargin end. A step sooner than the
//   window: a click, so the step before is a press at once and this one begins a new touch.
//   The repeat: the button is held. The hold acts HoldSeconds after the first step, as the controller's does, or at once if
//   the repeat came later; the touch's further steps do nothing.
// Only the buttons are keys (round 9, settled point 2): a change counts only while the app is active (pause() and start()
// from the screen: resigning active, becoming active, an audio route change, an interruption); a change larger than one
// step is never a key; the step is the smallest seen since the volume was last read, forgotten at each start, and a change
// that ends at the very top or bottom does not teach it (iOS may cut that step short there).
// The ends of the range, said truthfully (round 9, settled point 3): at the top, volume up is not seen at all; less than
// two steps below it, a press of up is seen and a hold is not (a hold is seen only through its second step); the same at
// the bottom. Before a step has been seen only the very ends are known.
namespace flatheadset::osd {
// The repeat of a held volume button, as windows after the step before: the first repeat, then each next one.
struct RepeatTiming {
    double firstEarliest,firstLatest,nextEarliest,nextLatest;
    // Unmeasured: any step within LONGEST seconds of the one before is the repeat (continuation 8's rule, today's).
    static constexpr RepeatTiming upTo(double longest){return {0,longest,0,longest};}
    // Measured on the phone: iOS's first-repeat DELAY and its repeat CADENCE, each within TOLERANCE.
    static constexpr RepeatTiming measured(double delay,double cadence,double tolerance) {
        return {delay-tolerance,delay+tolerance,cadence-tolerance,cadence+tolerance};
    }
};
enum class Gap { Sooner, Repeat, Later };
// The press-or-hold rule: a step INTERVAL seconds after the step before it, in a touch whose repeat has (REPEATED) or has
// not come yet. Repeat: iOS's own repeat, the button is held. Sooner: it cannot be iOS's repeat, so it is a click. Later:
// the touch had already ended; this step begins a new one.
inline Gap gap(double interval,bool repeated,const RepeatTiming& r) {
    const double earliest=repeated?r.nextEarliest:r.firstEarliest,latest=repeated?r.nextLatest:r.firstLatest;
    return interval<earliest-1e-9?Gap::Sooner:interval>latest+1e-9?Gap::Later:Gap::Repeat;
}
// The longest wait between two steps of one held volume button, its first repeat included, until the phone's numbers are
// in: not documented by Apple; our value of continuation 8, not measured. With it two clicks closer than 0.75 s read as a
// hold: a departure from "by clicks I mean single presses", told to Daniel as one, which ends when the measured delay and
// cadence take its place (RepeatTiming::measured; the try's "volume: step" lines give them).
inline constexpr double VolumeRepeatSeconds=0.75;
inline constexpr RepeatTiming VolumeRepeat=RepeatTiming::upTo(VolumeRepeatSeconds);
// For a measured timing: how far a repeat may come from iOS's own numbers (our proposal, to set from the try's spread).
inline constexpr double RepeatTolerance=0.05;
// A change up to this many times the step is one step (a two-step jump is twice it).
inline constexpr double OneStep=1.5;
// How late a step may reach the menu after its time was taken: iOS delivers the change on a thread it does not name and
// Desktop.mm passes it to the main thread with its time. The timer ends a touch only this long after the repeat's window,
// so a repeat stamped inside the window is never taken for a new touch (round 9; ours, not measured: one and a half of the
// menu timer's 30 Hz periods). A press is told that much later.
inline constexpr double DeliveryMargin=0.05;
class VolumeKeys {
public:
    using Log=std::function<void(const std::string&)>;
    VolumeKeys(Menu& menu,Log log,RepeatTiming timing=VolumeRepeat):menu_(menu),log_(std::move(log)),timing_(timing){}
    // The volume is read at T, as the new starting point, for WHY: observation starts, the app became active again, the
    // audio route changed, an interruption ended. Nothing acts: a touch not yet told is dropped, the step is forgotten, and
    // a change observed before T (delivered late) is no key.
    void start(double volume,double t,const std::string& why="the volume is observed") {
        drop(why);
        paused_=false;known_=true;volume_=volume;step_=0;haveStep_=false;startedAt_=t;
        say("volume: observed from "+number(volume)+" ("+why+")");update();
    }
    // The app is not active (Control Centre, a call, Siri, an alert), or an interruption began: no change is a key until
    // the next start().
    void pause(const std::string& why) {
        drop(why);
        if(paused_)return;
        paused_=true;say("volume: changes are not keys now ("+why+")");
    }
    // The observed volume changed to VOLUME at T.
    void changed(double volume,double t) {
        if(!known_){start(volume,t);return;}
        if(t<startedAt_-1e-9){say("volume: a change to "+number(volume)+" observed before the volume was read again is no key");return;}
        const double delta=volume-volume_,size=std::fabs(delta);
        if(size<1e-6){say("volume: an observation with no change at "+number(volume));return;}
        volume_=volume;
        if(paused_){say("volume: a change to "+number(volume)+" while the app is not active is no key");update();return;}
        if(step_>0 && size>OneStep*step_+1e-9) {
            say("volume: a change of "+number(size)+" to "+number(volume)+", more than one step ("+number(step_)+"), is no key");
            update();return;
        }
        const bool atEnd=volume<=1e-6 || volume>=1-1e-6;
        if(!atEnd)step_=step_>0?std::min(step_,size):size;
        const Key key=delta>0?Key::Up:Key::Down;
        say(std::string("volume: step ")+name(key)+", "+(haveStep_?std::to_string(ms(t-lastStep_))+" ms after the last":std::string("the first since the volume was read"))
            +" (to "+number(volume)+", at "+seconds(t)+" s)");
        lastStep_=t;haveStep_=true;
        menu_.busy(t);
        if(active_ && key==key_) {
            const Gap g=gap(t-last_,repeated_,timing_);
            if(g==Gap::Repeat) {
                if(!repeated_) {
                    repeated_=true;
                    say(std::string("volume: ")+name(key)+" repeated "+std::to_string(ms(t-start_))+" ms after its first step: a hold");
                }
                last_=t;
                if(!held_ && t-start_>=HoldSeconds-1e-9)hold(t);
                update();return;
            }
            if(g==Gap::Sooner)say(std::string("volume: ")+name(key)+" again "+std::to_string(ms(t-last_))+" ms after the step before, sooner than iOS repeats: a click");
        }
        end(t);
        active_=true;key_=key;start_=last_=t;repeated_=false;held_=false;
        menu_.begin(Way::Volume,key,t);
        update();
    }
    // The menu's timer: a touch whose repeat window (and the delivery margin) passed ends, told a press if it was not
    // repeated; a repeated touch acts HoldSeconds after its first step. The menu's own holds and five seconds run from it.
    // A step decides by its own time, never by when it arrived.
    void tick(double t) {
        if(active_ && repeated_ && !held_ && t-start_>=HoldSeconds-1e-9)hold(t);
        if(active_ && t-last_>(repeated_?timing_.nextLatest:timing_.firstLatest)+DeliveryMargin+1e-9)end(t);
        menu_.tick(t);
    }
    Notice notice() const {return notice_;}
    double volume() const {return volume_;}
    double step() const {return step_;}
    bool paused() const {return paused_;}
    const RepeatTiming& timing() const {return timing_;}
private:
    Menu& menu_;
    Log log_;
    RepeatTiming timing_;
    bool known_=false,haveStep_=false,active_=false,repeated_=false,held_=false,paused_=false;
    double volume_=0,step_=0,lastStep_=0,startedAt_=0,start_=0,last_=0;
    Key key_=Key::Up;
    Notice notice_=Notice::None;
    static const char* name(Key k){return k==Key::Up?"up":"down";}
    static long ms(double s){return static_cast<long>(std::lround(s*1000));}
    static std::string number(double v){char b[16];std::snprintf(b,sizeof(b),"%.4f",v);return b;}
    static std::string seconds(double v){char b[32];std::snprintf(b,sizeof(b),"%.3f",v);return b;}
    void say(const std::string& line){if(log_)log_(line);}
    void hold(double t){held_=true;say(std::string("volume: a hold of ")+name(key_));menu_.held(Way::Volume,key_,t);}
    // The touch ends: one step not repeated is a press; a repeated touch's hold already acted.
    void end(double t) {
        if(!active_)return;
        active_=false;
        if(!repeated_){say(std::string("volume: a press of ")+name(key_));menu_.pressed(Way::Volume,key_,t);}
        else menu_.end(Way::Volume,key_);
    }
    // A touch not yet told is dropped (the volume is read again, or the app is not active): neither a press nor a hold.
    void drop(const std::string& why) {
        if(!active_)return;
        active_=false;
        say(std::string("volume: a touch of ")+name(key_)+" not yet told is dropped ("+why+")");
        menu_.cancel(Way::Volume,key_);
    }
    void update() {
        Notice n=Notice::None;
        if(known_) {
            // Room for two steps, the least a hold is seen with; before a step is seen, only the very ends.
            const double up=1.0-volume_,down=volume_,hold=2*step_-1e-6;
            if(up<1e-6)n=Notice::UpNotSeen;
            else if(step_>0 && up<hold)n=Notice::UpHoldNotSeen;
            else if(down<1e-6)n=Notice::DownNotSeen;
            else if(step_>0 && down<hold)n=Notice::DownHoldNotSeen;
        }
        if(n==notice_)return;
        notice_=n;
        switch(n) {
            case Notice::None:say("volume: both buttons are seen, a press and a hold");break;
            case Notice::UpNotSeen:say("volume: up is not seen at the top of the volume");break;
            case Notice::UpHoldNotSeen:say("volume: a hold of up is not seen near the top of the volume, only a press");break;
            case Notice::DownNotSeen:say("volume: down is not seen at the bottom of the volume");break;
            case Notice::DownHoldNotSeen:say("volume: a hold of down is not seen near the bottom of the volume, only a press");break;
        }
        menu_.setNotice(n);
    }
};
}
