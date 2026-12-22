// SPDX-License-Identifier: GPL-3.0-or-later
// Row 1090: nothing is drawn over the picture while head tracking works; every other state is still said.
// Every state and reason the pose channel carries, and the status lines of a real tracked rig row.
#include "../Session/Pose.hpp"
#include "../Sources/PoseBand.hpp"
#include <iostream>
#include <tuple>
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
            // Row 762i, continuation 12, settled points 1, 3 and 5, as the app runs them: Desktop.mm passes each status to
            // the band's model and nothing else; the menu's Recenter asks the pose channel and the band's model answers
            // (PoseBand::recenter). The menu is never turned off by the link: after the pose channel closed, the
            // computer's Error with PeerDisconnected, or no channel, it opens and Brightness works; Recenter is refused
            // with the band's own first line, the menu kept (continuation 13, settled point 1; red on cbb9711b). "PC disconnected" only when the RDP session ended. Built on 65b5863b with
            // that tree's join (its Desktop.mm line 270 gave the band the menu), the rows are red by behaviour.
            struct Screen : flatheadset::osd::Screen {
                std::vector<flatheadset::osd::View> shown;std::vector<std::string> lines;flatheadset::PoseBand* band=nullptr;
                flatheadset::pose::RecenterAnswer answer=flatheadset::pose::RecenterAnswer::Requested;double value=0.47;int recenters=0;
                void show(const flatheadset::osd::View& v) override {shown.push_back(v);}
                flatheadset::osd::Recenter recenter() override {++recenters;return band->recenter(answer);}
                double brightness() override {return value;}
                void setBrightness(double v) override {value=v;}
                void log(const std::string& line) override {lines.push_back(line);}
                void goBack() override {}
            };
            using flatheadset::osd::Way;using flatheadset::osd::Key;using Answer=flatheadset::pose::RecenterAnswer;
            const auto press=[](flatheadset::osd::Menu& m,Key k,double& t){m.keyDown(Way::Controller,k,t);m.keyUp(Way::Controller,k,t+0.1);t+=0.4;m.tick(t);};
            const auto hold=[](flatheadset::osd::Menu& m,Key k,double& t){m.keyDown(Way::Controller,k,t);m.tick(t+0.5);m.keyUp(Way::Controller,k,t+0.6);t+=0.9;m.tick(t);};
            const std::tuple<State,Reason,Answer,StatusText,const char*> ends[]={
                {State::Stopped,Reason::PeerDisconnected,Answer::Closed,StatusText::Stopped,"the pose channel closed (5/11)"},
                {State::Error,Reason::PeerDisconnected,Answer::Closed,StatusText::Stopped,"the computer's Error, PeerDisconnected (4/11): no Active within 5 s"},
                {State::Unavailable,Reason::None,Answer::NoChannel,StatusText::Unavailable,"no pose channel 5 s after the desktop connected (3/0)"},
                {State::Unavailable,Reason::TrackerUnavailable,Answer::ReceiverUnavailable,StatusText::PcMissing,"the computer's pose receiver unavailable (3/6)"},
                {State::Pending,Reason::None,Answer::NotSelected,StatusText::Pending,"the channel open, not selected yet (0/0)"}};
            for(const auto& [state,reason,answer,text,what]:ends) {
                Screen screen;flatheadset::osd::Menu menu;menu.attach(&screen);
                flatheadset::PoseBand band;Labels labels;band.attach(&labels); // As Desktop.mm joins them.
                screen.band=&band;double t=1;
                band.status(State::Active,Reason::None,15,60);
                press(menu,Key::Up,t);const bool opened=menu.open();
                band.status(state,reason,15,60);screen.answer=answer;
                check(opened && menu.open() && !menu.suspended() && labels.text==text && !labels.quiet,std::string(what)+": the band says its sentence, the open menu stays open");
                hold(menu,Key::Up,t);
                check(screen.recenters==1 && menu.view().page==flatheadset::osd::Page::Main && menu.view().marked==flatheadset::osd::Entry::Recenter && menu.view().refused
                      && menu.view().line==static_cast<unsigned>(text),std::string(what)+": Recenter refused, the menu stays, the band's own first line under Recenter (code "+std::to_string(menu.view().line)+")");
                press(menu,Key::Down,t);hold(menu,Key::Up,t);press(menu,Key::Up,t);
                check(menu.view().page==flatheadset::osd::Page::Brightness && screen.value>0.49 && screen.value<0.51 && !menu.view().refused,std::string(what)+": the next key moves the mark, the reason gone, and Brightness works (47% to 50%)");
            }
            {
                // A later Active (a new channel in the same session): Recenter goes again.
                Screen screen;flatheadset::osd::Menu menu;menu.attach(&screen);flatheadset::PoseBand band;Labels labels;band.attach(&labels); // As Desktop.mm joins them.
                screen.band=&band;double t=1;
                band.status(State::Stopped,Reason::PeerDisconnected,15,60);band.status(State::Active,Reason::None,15,60);
                press(menu,Key::Up,t);hold(menu,Key::Up,t);
                check(screen.recenters==1 && !menu.view().refused && !menu.open(),"a new channel's Active after the old one closed: Recenter requested, no line");
                // The band not yet told the state behind a refusal (statuses reach the screen a moment later): the refusal's
                // own line, never "Head tracking active".
                screen.answer=Answer::Closed;press(menu,Key::Up,t);hold(menu,Key::Up,t);
                check(menu.view().refused && menu.view().line==static_cast<unsigned>(StatusText::Stopped),"refused while the band still reads active: \"Head tracking stopped\", not active");
            }
            // Continuation 13, settled point 5: "Head tracking stopped", and only that, is followed by "Connect again to get head
            // tracking back." (Desktop.mm's band asks saysConnectAgain).
            unsigned again=0;for(unsigned i=0;i<=static_cast<unsigned>(StatusText::Disconnected);++i)again+=flatheadset::saysConnectAgain(static_cast<StatusText>(i));
            check(flatheadset::saysConnectAgain(StatusText::Stopped) && again==1,"\"Head tracking stopped\" says what brings it back, no other state does ("+std::to_string(again)+")");
            check(statusText(State::Unavailable,Reason::PeerDisconnected)==StatusText::Disconnected && statusText(State::Error,Reason::PeerDisconnected)==StatusText::Stopped
                  && statusText(State::Stopped,Reason::PeerDisconnected)==StatusText::Stopped,"\"PC disconnected\" only for the RDP session's end (3/11); 4/11 and 5/11 say \"Head tracking stopped\"");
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
