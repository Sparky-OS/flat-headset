// SPDX-License-Identifier: GPL-3.0-or-later
// Row 1090: nothing is drawn over the picture while head tracking works; every other state is still said.
// Every state and reason the pose channel carries, and the status lines of a real tracked rig row.
#include "../Session/Pose.hpp"
#include "../Sources/PoseBand.hpp"
#include <iostream>
#include <string>
#include <vector>
#include <sstream>
using namespace flatheadset::pose;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::cout<<(ok?"PASS: ":"FAIL: ")<<what<<"\n";if(!ok)++failures;}
}
int main() {
    // 1. Every pair: drawn exactly when the band would not read "Head tracking active".
    unsigned drawn=0,quiet=0;
    for(int s=0;s<=5;++s)for(int r=0;r<=12;++r) {
        const auto state=static_cast<State>(s);const auto reason=static_cast<Reason>(r);
        const bool active=statusText(state,reason)==StatusText::Active;
        if(drawnOverPicture(state,reason)==active){check(false,"state "+std::to_string(s)+" reason "+std::to_string(r)+": drawn while active, or quiet while not");}
        (active?quiet:drawn)+=1;
    }
    // The band reads "Head tracking active" for Active with no reason and with the two reasons it has no sentence for
    // (camera and encoder unavailable, which the phone's pose path never sends): 3 of the 78 pairs.
    check(quiet==3 && !drawnOverPicture(State::Active,Reason::CameraUnavailable) && !drawnOverPicture(State::Active,Reason::EncoderUnavailable),
          "quiet only where the band would read \"Head tracking active\" ("+std::to_string(quiet)+" of 78 pairs)");
    check(!drawnOverPicture(State::Active,Reason::None),"tracking works: nothing drawn over the picture");
    // 2. What the person must still read: each failure and each state that is not tracking.
    const std::pair<State,Reason> said[]={{State::Pending,Reason::None},{State::Paused,Reason::None},{State::Pending,Reason::CalibrationRequired},
        {State::Unavailable,Reason::TrackerUnavailable},{State::Unavailable,Reason::PeerDisconnected},{State::Unavailable,Reason::StaleInput},
        {State::Paused,Reason::StaleInput},{State::Error,Reason::InvalidMessage},{State::Unavailable,Reason::NoSensor},{State::Stopped,Reason::None},
        {State::Active,Reason::StaleInput}};
    for(const auto& [s,r]:said)check(drawnOverPicture(s,r),"said: state "+std::to_string(static_cast<int>(s))+" reason "+std::to_string(static_cast<int>(r)));
    // 3. The status lines of part 2's green tracked row (the rig's pose-statuses.log): active at 45 and 273 ms, the
    // recenter at 15 s, active again at 15,006 ms. Drawn only for the recenter.
    const char* lines="45 ms 1/0\n273 ms 1/0\n15000 ms 0/10\n15002 ms 0/10\n15002 ms 0/10\n15006 ms 1/0\n";
    std::istringstream in(lines);std::string line;std::string timeline;
    while(std::getline(in,line)) {
        int s=0,r=0;long t=0;
        if(std::sscanf(line.c_str(),"%ld ms %d/%d",&t,&s,&r)!=3)continue;
        timeline+=drawnOverPicture(static_cast<State>(s),static_cast<Reason>(r))?"D":"-";
    }
    check(timeline=="--DDD-","a real row's statuses: quiet, quiet, the recenter said three times, quiet ("+timeline+")");
    // 4. The band as the app runs it (Sources/PoseBand.hpp, which Desktop.mm's band labels follow; round 4, finding 4): the
    // labels' hidden state for each status, a status that comes before the view has loaded (finding 5), and a real row.
    {
        struct Labels : flatheadset::PoseBand::Labels {
            StatusText text=StatusText::Pending;bool quiet=false;int shown=0;
            void show(StatusText t,std::uint16_t,std::uint16_t) override {text=t;++shown;}
            void setQuiet(bool q) override {quiet=q;}
        };
        {
            flatheadset::PoseBand band;Labels labels;band.attach(&labels);
            check(labels.shown==1 && !labels.quiet && labels.text==StatusText::Pending,"attached: the band reads pending, drawn");
            band.status(State::Active,Reason::None,15,60);
            check(labels.quiet,"tracking works: the band's labels are hidden");
            band.status(State::Pending,Reason::CalibrationRequired,15,60);
            check(!labels.quiet && labels.text==StatusText::Recenter,"the recenter request: drawn, \"Face forward and recenter\"");
            band.status(State::Active,Reason::None,15,60);band.status(State::Unavailable,Reason::PeerDisconnected,15,60);
            check(!labels.quiet && labels.text==StatusText::Disconnected,"a failure after tracking worked: drawn, \"PC disconnected\"");
        }
        {
            // Continuation 11, settled points 3 and 4, as the app runs them (Desktop.mm passes each status to the band's
            // model, which tells the menu): the pose channel closed while the picture goes on reads "Head tracking stopped",
            // and the menu, open or not, is off until the next Catch, whatever state comes after.
            struct Screen : flatheadset::osd::Screen {
                std::vector<flatheadset::osd::View> shown;std::vector<std::string> lines;
                void show(const flatheadset::osd::View& v) override {shown.push_back(v);}
                void recenter() override {}
                double brightness() override {return 0.5;}
                void setBrightness(double) override {}
                void log(const std::string& line) override {lines.push_back(line);}
            } screen;
            flatheadset::osd::Menu menu;menu.attach(&screen);
            flatheadset::PoseBand band;Labels labels;band.attach(&labels);band.attachMenu(&menu);
            band.status(State::Active,Reason::None,15,60);
            menu.keyDown(flatheadset::osd::Way::Controller,flatheadset::osd::Key::Up,1);menu.keyUp(flatheadset::osd::Way::Controller,flatheadset::osd::Key::Up,1.1);
            const bool opened=menu.open();
            band.status(State::Stopped,Reason::PeerDisconnected,15,60);
            check(opened && !menu.open() && menu.suspended() && !labels.quiet && labels.text==StatusText::Stopped,
                  "the pose channel closed while tracking worked: \"Head tracking stopped\" drawn, the open menu closed and off");
            band.status(State::Active,Reason::None,15,60);
            menu.keyDown(flatheadset::osd::Way::Controller,flatheadset::osd::Key::Up,3);menu.keyUp(flatheadset::osd::Way::Controller,flatheadset::osd::Key::Up,3.1);
            check(!menu.open() && menu.suspended(),"a later Active (a new channel in the same session): the menu stays off, a press does not open it");
            flatheadset::osd::Menu other;flatheadset::PoseBand stale;Labels third;stale.attach(&third);stale.attachMenu(&other);
            stale.status(State::Unavailable,Reason::StaleInput,15,60);stale.status(State::Unavailable,Reason::None,15,60);
            check(!other.suspended(),"the computer's stale input, or no channel within 5 s: the menu stays usable");
            // Continuation 11: the computer sends PeerDisconnected too, as Error, when the phone's Active did not come within
            // 5 s of its pose session's start (KRdp's stereotracking Session::tick): the band says "PC disconnected" and the
            // menu is off as for the phone's own.
            flatheadset::osd::Menu given;flatheadset::PoseBand computer;Labels fourth;computer.attach(&fourth);computer.attachMenu(&given);
            computer.status(State::Error,Reason::PeerDisconnected,15,60);
            check(given.suspended() && !fourth.quiet && fourth.text==StatusText::Disconnected,
                  "the computer's Error, PeerDisconnected: \"PC disconnected\" drawn and the menu off");
        }
        {
            flatheadset::PoseBand band;Labels labels;
            band.status(State::Unavailable,Reason::UnsupportedVersion,15,60); // Before the desktop view has loaded.
            band.attach(&labels);
            check(!labels.quiet && labels.text==StatusText::Version,"a refusal that came before the view loaded is shown when it loads, not \"pending\"");
            flatheadset::PoseBand early;Labels second;early.status(State::Active,Reason::None,15,60);early.attach(&second);
            check(second.quiet,"tracking that worked before the view loaded: quiet when it loads");
        }
        {
            flatheadset::PoseBand band;Labels labels;band.attach(&labels);std::string drawn;
            const std::pair<State,Reason> row[]={{State::Active,Reason::None},{State::Active,Reason::None},{State::Pending,Reason::CalibrationRequired},
                {State::Pending,Reason::CalibrationRequired},{State::Pending,Reason::CalibrationRequired},{State::Active,Reason::None}};
            for(const auto& [s,r]:row){band.status(s,r,15,60);drawn+=labels.quiet?"-":"D";}
            check(drawn=="--DDD-","part 2's row through the band: quiet, quiet, the recenter drawn three times, quiet ("+drawn+")");
        }
    }
    std::cout<<(failures?"tracked overlay: "+std::to_string(failures)+" checks failed":"tracked overlay: all checks passed")<<"\n";
    return failures?1:0;
}
