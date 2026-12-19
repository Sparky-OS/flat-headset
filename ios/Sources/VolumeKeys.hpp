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
// A held button: iOS repeats its step while it is held. Apple's pages do not say after how long the repeat starts nor how
// often it comes; one named constant takes that place until the phone shows it (each step is logged with its interval).
//   A touch is one step, or steps in the same direction each within VolumeRepeatSeconds of the one before.
//   One step, and none within VolumeRepeatSeconds after it: a press, told VolumeRepeatSeconds after the step.
//   A second step within VolumeRepeatSeconds: the button is held (iOS repeats it). The hold acts HoldSeconds after the
//   first step, as the controller's does, or at once if the repeat came later; the touch's further steps do nothing.
// A held button is seen only through its second step, so a hold needs room for two steps: near the top of the volume
// (less than two steps of room, the step being the smallest change seen) volume up is not seen as the menu needs it, and
// near the bottom volume down; the menu says so (Notice) and what to do. Until a step has been seen, only the very end.
namespace flatheadset::osd {
// The longest wait between two steps of one held volume button, its first repeat included: not documented by Apple; our
// proposal, to try on the phone with the log's "volume:" lines. Two presses closer than this read as a hold.
inline constexpr double VolumeRepeatSeconds=0.75;
class VolumeKeys {
public:
    using Log=std::function<void(const std::string&)>;
    VolumeKeys(Menu& menu,Log log):menu_(menu),log_(std::move(log)){}
    // Observation starts, or starts again after the app was away (a change made meanwhile is no key): the volume now.
    void start(double volume,double t) {
        active_=false;volume_=volume;known_=true;lastChange_=t;haveChange_=false; // A touch cut by the absence is dropped.
        say("volume: observed from "+number(volume));update();
    }
    // The observed volume changed to VOLUME at T.
    void changed(double volume,double t) {
        if(!known_){start(volume,t);return;}
        const double delta=volume-volume_;
        const std::string after=haveChange_?" after "+std::to_string(static_cast<long>(std::lround((t-lastChange_)*1000)))+" ms":"";
        lastChange_=t;haveChange_=true;
        if(std::fabs(delta)<1e-6){say("volume: an observation with no change at "+number(volume)+after);return;}
        volume_=volume;
        step_=step_>0?std::min(step_,std::fabs(delta)):std::fabs(delta);
        const Key key=delta>0?Key::Up:Key::Down;
        say(std::string("volume: step ")+(key==Key::Up?"up":"down")+" to "+number(volume)+after);
        menu_.busy(t);
        if(active_ && key==key_ && t-last_<=VolumeRepeatSeconds+1e-9) {
            last_=t;++steps_;
            if(!repeated_) {
                repeated_=true;
                say(std::string("volume: ")+(key==Key::Up?"up":"down")+" held (iOS repeated its step "+std::to_string(static_cast<long>(std::lround((t-start_)*1000)))+" ms after the first)");
            }
            if(!held_ && t-start_>=HoldSeconds-1e-9)hold(t);
        } else {
            end(t);
            active_=true;key_=key;start_=last_=t;steps_=1;repeated_=false;held_=false;
        }
        update();
    }
    // Every drawn frame; the menu's own hold and five seconds run from it too.
    void tick(double t) {
        if(active_ && repeated_ && !held_ && t-start_>=HoldSeconds-1e-9)hold(t);
        if(active_ && t-last_>VolumeRepeatSeconds+1e-9)end(t);
        menu_.tick(t);
    }
    Notice notice() const {return notice_;}
    double volume() const {return volume_;}
    double step() const {return step_;}
private:
    Menu& menu_;
    Log log_;
    bool known_=false,haveChange_=false,active_=false,repeated_=false,held_=false;
    double volume_=0,step_=0,lastChange_=0,start_=0,last_=0;
    int steps_=0;
    Key key_=Key::Up;
    Notice notice_=Notice::None;
    static std::string number(double v){char b[16];std::snprintf(b,sizeof(b),"%.4f",v);return b;}
    void say(const std::string& line){if(log_)log_(line);}
    void hold(double t){held_=true;say(std::string("volume: a hold of ")+(key_==Key::Up?"up":"down"));menu_.held(key_,t);}
    // The touch ends: one step not repeated is a press.
    void end(double t) {
        if(active_ && !repeated_){say(std::string("volume: a press of ")+(key_==Key::Up?"up":"down"));menu_.pressed(key_,t);}
        active_=false;
    }
    void update() {
        Notice n=Notice::None;
        // Room for two steps, the least a hold is seen with; before a step is seen, only the very end.
        const double room=step_>0?2*step_-1e-6:1e-6;
        if(known_ && 1.0-volume_<room)n=Notice::UpNotSeen;
        else if(known_ && volume_<room)n=Notice::DownNotSeen;
        if(n==notice_)return;
        notice_=n;
        say(n==Notice::None?"volume: both buttons are seen":n==Notice::UpNotSeen?"volume: up is not seen near the top of the volume":"volume: down is not seen near the bottom of the volume");
        menu_.setNotice(n);
    }
};
}
