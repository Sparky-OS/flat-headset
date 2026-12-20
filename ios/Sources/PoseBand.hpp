// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../Session/Pose.hpp"
#include "OsdMenu.hpp"
#include <cstdint>
#include <string>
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
    // that arrives before the desktop view has loaded is shown when it loads). Row 762i, continuation 12, settled point 1:
    // no state turns the menu off (Desktop.mm passes each status here and nothing else).
    void status(pose::State state,pose::Reason reason,std::uint16_t source,std::uint16_t rate) {
        state_=state;reason_=reason;source_=source;rate_=rate;apply();
    }
    void attach(Labels* labels){labels_=labels;apply();}
    // The menu's Recenter (continuation 12, settled point 1): ANSWER is the pose channel's (PoseLink::requestRecenter).
    // Refused, head tracking is not active: the band's own first line for its state is the line the menu shows for 5 s,
    // and the log has the state and why. On the same thread as status(). A refusal that comes before the band was told
    // the state behind it (the band still reads "Head tracking active": statuses reach the screen a moment later) shows
    // the line of that refusal's own state instead (ours): the channel closed, "Head tracking stopped"; not selected yet,
    // "Head tracking pending"; no channel, "Head tracking unavailable"; the computer's receiver, its own sentence.
    osd::Recenter recenter(pose::RecenterAnswer answer) const {
        if(answer==pose::RecenterAnswer::Requested)return {};
        auto text=pose::statusText(state_,reason_);std::string ahead;
        if(text==pose::StatusText::Active) {
            text=answer==pose::RecenterAnswer::Closed?pose::StatusText::Stopped:answer==pose::RecenterAnswer::NotSelected?pose::StatusText::Pending
                :answer==pose::RecenterAnswer::ReceiverUnavailable?pose::StatusText::PcMissing:pose::StatusText::Unavailable;
            ahead=" (the band not yet told it: the refusal's own line)";
        }
        return {false,static_cast<unsigned>(text),"pose state "+std::to_string(static_cast<int>(state_))+"/"+std::to_string(static_cast<int>(reason_))+", "
            +pose::recenterAnswerName(answer)+ahead};
    }
    pose::State state() const {return state_;}
    pose::Reason reason() const {return reason_;}
private:
    Labels* labels_=nullptr;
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
