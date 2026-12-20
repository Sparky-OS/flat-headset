// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../Session/Pose.hpp"
#include "OsdMenu.hpp"
#include <cstdint>
// iStereoVR's band, apart from UIKit so the host's tests drive the code the app runs (round 4, findings 4 and 5).
// The view behind it is two labels, one in each eye (Desktop.mm's FHEyePair), reached through Labels.
namespace flatheadset {
class PoseBand {
public:
    struct Labels {
        virtual ~Labels()=default;
        // The band's three lines: the state's text, the source and its rate, and (round 8) the menu's line: the volume
        // buttons open the menu, each press also changing the phone's volume, or that the volume cannot be read.
        virtual void show(pose::StatusText text,std::uint16_t source,std::uint16_t rate)=0;
        // Nothing drawn while tracking works (row 1090, "In the final version no texts ok?"). The band takes no touch since
        // round 8: the menu recenters (settled point 6 of continuation 8).
        virtual void setQuiet(bool quiet)=0;
    };
    // A status from the pose channel: kept, and shown at once when the labels exist, or when they are attached (a status
    // that arrives before the desktop view has loaded is shown when it loads).
    // Round 9, settled point 5, as the app runs it since continuation 11 (Desktop.mm only passes each status here): the
    // link to the computer lost (pose::linkLost) turns the menu off until the next Catch.
    void status(pose::State state,pose::Reason reason,std::uint16_t source,std::uint16_t rate) {
        state_=state;reason_=reason;source_=source;rate_=rate;apply();
        if(menu_ && pose::linkLost(state,reason))
            menu_->suspend(osd::Cause::Link,state==pose::State::Stopped?"the pose channel closed, head tracking stopped":"the link to the computer was lost");
    }
    void attach(Labels* labels){labels_=labels;apply();}
    // The screen's menu, told when the link to the computer is lost; on the same thread as status().
    void attachMenu(osd::Menu* menu){menu_=menu;}
    pose::State state() const {return state_;}
    pose::Reason reason() const {return reason_;}
private:
    Labels* labels_=nullptr;
    osd::Menu* menu_=nullptr;
    pose::State state_=pose::State::Pending;
    pose::Reason reason_=pose::Reason::None;
    std::uint16_t source_=pose::GameRotationVector,rate_=60;
    void apply() {
        if(!labels_)return;
        labels_->show(pose::statusText(state_,reason_),source_,rate_);
        labels_->setQuiet(!pose::drawnOverPicture(state_,reason_));
    }
};
}
