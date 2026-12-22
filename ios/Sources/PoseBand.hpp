// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../Session/Pose.hpp"
#include "OsdMenu.hpp"
#include <cstdint>
#include <string>
// iStereoVR's band, apart from UIKit so the host's tests drive the code the app runs (round 4, findings 4 and 5).
// The view behind it is two labels, one in each eye (Desktop.mm's FHEyePair), reached through Labels.
namespace flatheadset {
// A state from which only a new session brings head tracking back is followed by what the person does on this phone, where a new
// session does bring it back (pose::recovery; continuation 13, settled point 5, for "Head tracking stopped"; continuation 14,
// points 7 and 8, for each ended state; continuation 15, point 2, by the kind of end). The acts are the ones that end in this
// mode also when iOS ended the app meanwhile: leave the app (no other control ends a session from inside it), press and hold its
// icon and choose iStereoVR (a plain start opens the first screen, whose Computers is the Flat Headset mode), press Catch. The
// computer is linked again without a tap, and a Catch pressed before it is linked waits for it (LastComputer.hpp, continuation
// 16, settled point 1). Another version says that an update is needed; a missing sensor, and a computer whose receiver is not
// there, say nothing more. The computer opens the pose channel once per desktop
// session: KRdp makes its Channel object only when there is none (RdpConnection.cpp 585-587), Channel::close() closes the
// handle and keeps the object (Channel.cpp 48-56), and the object goes only with the session (672; order762b at 156a422b).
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
        // After the state's text, what brings head tracking back, by the kind of end (above).
        virtual void setRecovery(pose::Recovery what)=0;
        // Before the rest, "PC pose receiver unavailable": a recenter was cancelled (recenterCancelled below). ALONE: head
        // tracking works again meanwhile, so nothing else is drawn.
        virtual void setCancelled(bool said,bool alone)=0;
    };
    // A status from the pose channel: kept, and shown at once when the labels exist, or when they are attached (a status
    // that arrives before the desktop view has loaded is shown when it loads). Row 762i, continuation 12, settled point 1:
    // no state turns the menu off (Desktop.mm passes each status here and nothing else).
    // Continuation 14, settled point 10: while head tracking works, the 0/10 after each Recenter is not said, as the Android
    // arm's PoseStatusView: "A working session needs no prompt for the action just taken."
    void status(pose::State state,pose::Reason reason,std::uint16_t source,std::uint16_t rate) {
        if(works() && state==pose::State::Pending && reason==pose::Reason::CalibrationRequired)return;
        state_=state;reason_=reason;source_=source;rate_=rate;apply();
    }
    void attach(Labels* labels){labels_=labels;apply();}
    // The menu's Recenter (continuation 12, settled point 1): ANSWER is the pose channel's (PoseLink::requestRecenter).
    // Refused, head tracking is not active: the band's own first line for its state is the line the menu shows under
    // Recenter (continuation 13), and the log has the state and why. On the same thread as status(). A refusal that comes before the band was told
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
    // A recenter the person chose was cancelled before it was sent, at T (seconds, the menu's clock): for CancelledSeconds the
    // band says why, whatever comes meanwhile, as the Android arm does (ViewerMenu's recenterCancelled, 5 s).
    static constexpr double CancelledSeconds=5;
    void recenterCancelled(double t){cancelled_=true;until_=t+CancelledSeconds;apply();}
    void tick(double t){if(cancelled_ && t>=until_-1e-9){cancelled_=false;apply();}}
    pose::State state() const {return state_;}
    pose::Reason reason() const {return reason_;}
private:
    Labels* labels_=nullptr;
    pose::State state_=pose::State::Pending;
    pose::Reason reason_=pose::Reason::None;
    std::uint16_t source_=pose::GameRotationVector,rate_=60;
    bool cancelled_=false;double until_=0;
    bool works() const {return !pose::drawnOverPicture(state_,reason_);}
    void apply() {
        if(!labels_)return;
        const auto text=pose::statusText(state_,reason_);
        const bool cancelled=cancelled_ && text!=pose::StatusText::PcMissing; // The state's own sentence is the same.
        labels_->show(text,source_,rate_);
        labels_->setRecovery(pose::recovery(state_,reason_));
        labels_->setCancelled(cancelled,works());
        labels_->setQuiet(works() && !cancelled);
    }
};
}
