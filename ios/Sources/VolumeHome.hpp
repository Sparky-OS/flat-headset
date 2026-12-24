// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "VolumeKeeper.hpp"
// His own volume on an output the sound went away from while the desktop was open: given
// back as soon as that output is the one in use again, on every page of the app, not only at the next desktop. While the desktop's
// screen is there VolumeWatch answers for the volume and this does nothing. An app cannot set the volume of an output that is not in
// use, and hears nothing while it is not active: then it is done as the app is active again.
namespace flatheadset::osd {
struct VolumeHomeHands : VolumeHands {
    virtual void later(double seconds)=0; // VolumeHome::settled() that many seconds from now.
};
class VolumeHome {
public:
    VolumeHome(VolumeMemory& memory,VolumeHomeHands& hands,VolumeMemory::Log log):memory_(memory),hands_(hands),log_(std::move(log)){}
    VolumeHome(const VolumeHome&)=delete;VolumeHome& operator=(const VolumeHome&)=delete;
    // iOS says that the audio route changed; BEFORE: the output in use until then, by the notice's previous route (empty: it names none).
    void routeChanged(const std::string& before,bool active){if(hands_.output()!=before)look(active);}
    void becameActive(){look(true);}
    // Some time after either: the volume read now is the output's own reading, and what was asked for is there or not.
    void settled(bool active) {
        const std::string here=hands_.output();auto* k=owed(here,active);if(!k)return;
        const double volume=hands_.read();
        if(asked_==here && k->given){asked_.clear();memory_.look(here,volume,log_);return;}
        if(!VolumeMemory::stands(*k,volume) || !memory_.holds(*k,volume)) {
            log_("volume: the sound is on "+VolumeMemory::kind(here)+", at "+VolumeMemory::number(volume)+"; the app left "+VolumeMemory::number(k->left)+" there for his own "+VolumeMemory::number(k->own)+": left so");return;
        }
        give(*k,volume);
    }
private:
    VolumeMemory& memory_;
    VolumeHomeHands& hands_;
    VolumeMemory::Log log_;
    std::string asked_; // The output his own was asked for on, until it was looked at.
    VolumeMemory::Kept* owed(const std::string& here,bool active){return active && !memory_.watched && VolumeMemory::named(here)?memory_.at(here):nullptr;}
    void look(bool active) {
        auto* k=owed(hands_.output(),active);if(!k)return;
        // Just now the volume read may still be the other output's: the quieter is given at once, the louder once that time is over.
        const double volume=hands_.read();if(k->own<volume && VolumeMemory::stands(*k,volume))give(*k,volume);
        hands_.later(AroundARoute);
    }
    void give(VolumeMemory::Kept& k,double volume) {
        const bool given=hands_.set(k.own);k.given=given;asked_=given?k.output:std::string();
        log_("volume: his own "+VolumeMemory::number(k.own)+(given?" is given back, it was at ":" could not be given back, it is at ")+VolumeMemory::number(volume)+" (the sound is on "+VolumeMemory::kind(k.output)+" again)");
        if(given)hands_.later(InFlight);
    }
};
}
