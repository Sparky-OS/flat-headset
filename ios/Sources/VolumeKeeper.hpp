// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "VolumeKeys.hpp"
#include <algorithm>
#include <deque>
// The phone's volume kept while the tracked mode's desktop is open, and his own given back when he leaves (row 762i,
// continuations 19 and 20). Daniel, 2026-12-22: "yes, it should read the volume and keep it (restore)". It stands between what
// is observed and VolumeKeys: the app's own settings are taken out here, everything else is judged there as before.
//   His own volume is the one read when the session begins, and the one any change that is no key leaves (Control Centre, a
//   route change, an interruption, a jump of more steps than one delivery carries).
//   Kept: his own, moved inside by StepsInOneDelivery+1 steps near an end, so both buttons always have steps to make. After
//   every change read as a key, and after a small one that is none, it is asked for again.
//   A setting is on its way until its echo came, across any reading of the volume meanwhile: what equals one of them is the app's
//   own, never his volume and never a press. Each asking carries a mark of its own, under a thousandth of the volume (nobody hears
//   it), so it is told from a press that lands on the same place. A phone that rounds what it is given shows that at the first echo;
//   there the asked value to a third of a step is the app's own while a setting is on its way, and one case nothing can tell: the
//   other button pressed before the setting after a press arrived (his quickest change of button was 442 ms). That press may be
//   lost; none is ever made up.
//   Not kept: the way to set it is not there, or it reads back as another value twice in a row. His own is given back, VolumeKeys'
//   notices stand as rounds 12 to 18 built them after one sentence that says so, and a second one if the app moved the volume and his
//   own cannot be shown to be back.
namespace flatheadset::osd {
// From his phone's logs (builds 13 and 16): the most steps in one delivery, and the longest gap between two (99 ms).
inline constexpr int StepsInOneDelivery=3;
inline constexpr double LongestDelivery=0.099;
// How long an asking may stay unanswered before the volume is read back (ours: the longest delivery and VolumeKeys' margin).
inline constexpr double EchoLatest=LongestDelivery+DeliveryMargin;
// How long a setting that only its value tells may be on its way: any on a phone that rounds, and his own given back, which carries
// no mark (ours: over twice what a phone that answers after 0.4 s takes, the slowest of the drivers of continuation 20).
inline constexpr double InFlight=1.0;
// The same while the volume is kept, so the phone answers in time: past it a press that lands there is a press (ours: twice the
// slowest phone of the drivers that is kept, 200 ms, and under his quickest change of button, 442 ms).
inline constexpr double InFlightKept=0.4;
// The phone's volume, for whoever can set it.
struct VolumeHands {
    virtual ~VolumeHands()=default;
    virtual bool ready()=0;            // The control is on the screen: before that nothing is asked and nothing has failed.
    virtual bool set(double volume)=0; // False: this iOS shows no control to set.
    virtual double read()=0;
};
class VolumeKeeper {
public:
    VolumeKeeper(VolumeKeys& keys,VolumeHands& hands,VolumeKeys::Log log):keys_(keys),hands_(hands),log_(std::move(log)){}
    // The volume is read at T for WHY. KEEP: the desktop is open; otherwise (the end screen) it is only observed.
    void start(double volume,double t,const std::string& why,bool keep) {
        const bool ended=known_ && !keep && !keys_.paused();
        now_=startedAt_=t;
        bool step=false;
        // What was seen last, or a setting of the app's own, says nothing new about his volume; nor does a step of a button that comes
        // to light only with the session's end.
        if(known_ && (std::fabs(volume-seen_)<=1e-6 || echo(volume)!=asked_.end()))keys_.rebase(volume);
        else if(ended && small(volume-seen_))step=true;
        else {own_=volume;moved_=false;say("volume: the phone's own is "+number(own_));}
        known_=true;failures_=0;keep_=keep;holds_=keep;wanted_=unanswered_=false;seen_=volume;
        if(keep_)keys_.keep(true);else keys_.letGo();
        keys_.start(volume,t,why);
        // Asked at once, also with his own inside the ends: so the app knows before his first press whether it can, and how.
        if(keep_)want(t);else if(step)giveHis("a step as the session ended");
    }
    void changed(double volume,double t) {
        if(!known_){start(volume,t,"the volume is observed",false);return;}
        now_=std::max(now_,t);
        const bool old=t<startedAt_-1e-9; // Observed before the volume was read again: the reading is newer.
        if(const auto a=echo(volume);a!=asked_.end()) {
            const Asked asked=*a;asked_.erase(asked_.begin(),a+1);
            say("volume: "+number(volume)+" is the app's own setting, no key");
            if(!old){seen_=volume;keys_.rebase(volume);}
            if(asked.his) {
                if(std::fabs(asked.value-own_)<=Exact)moved_=false;
                else if(!kept())giveHis("he changed it meanwhile");
                return;
            }
            moved_=true;
            if(!kept()){if(keep_ && !hisOnItsWay())undo();return;} // It came after the app had given up.
            unanswered_=false;failures_=0;
            if(std::fabs(volume-asked.value)<=Exact || !shown_)shows(std::fabs(volume-asked.value)>Exact,asked.value,volume);
            return;
        }
        if(old){keys_.changed(volume,t);return;}
        // A setting that took hold unseen (delivered with the press after it): the press is counted from there.
        const double step=keys_.step();double from=seen_;
        for(const auto& a:asked_)if(!a.his && onItsWay(a) && nearer(volume-a.value,volume-from,step))from=a.value;
        if(from!=seen_)keys_.rebase(from);
        const bool away=!small(volume-from),key=keys_.changed(volume,t);
        seen_=volume;
        if(!kept()) { // Each change is his, as before; but a step made before his own came back says nothing.
            if(away || !hisOnItsWay()){own_=volume;moved_=false;}
            return;
        }
        if(!key && away){own_=volume;moved_=false;say("volume: "+number(volume)+" is the phone's own now, no key made it");}
        want(t);
    }
    void tick(double t) {
        now_=std::max(now_,t);keys_.tick(t);
        if(kept()) {
            if(wanted_ && hands_.ready())ask(t);
            else if(unanswered_ && t-askedAt_>EchoLatest+1e-9)readBack(t);
        } else if(owed_ && !hisOnItsWay()) {
            owed_=false;const double value=hands_.read();
            if(moved_ && std::fabs(value-own_)>(rounds_?keys_.step()/3:Exact))notBack(value);
        }
    }
    // He leaves (the session ends, the app goes away, an interruption takes the sound): his own volume back, once.
    void giveBack(const std::string& why) {
        if(!known_ || !keep_)return;
        keep_=wanted_=unanswered_=owed_=false;
        bool away=std::fabs(seen_-own_)>Exact;
        for(const auto& a:asked_)away=away || (!a.his && onItsWay(a) && (!shown_ || !rounds_ || std::fabs(a.value-own_)>keys_.step()/3));
        if(away)giveHis(why);
        else say("volume: the phone has its own, "+number(own_)+" ("+why+")");
    }
    void pause(const std::string& why){giveBack(why);keys_.pause(why);}
    bool kept() const {return keep_ && holds_;}
    double own() const {return own_;}
    // What is kept for his own volume, without the asking's mark.
    double base() const {const double m=std::min(0.5,(StepsInOneDelivery+1)*keys_.step());return std::clamp(own_,m,1-m);}
private:
    static constexpr double Exact=5e-5;        // A float the phone kept as it was given.
    static constexpr double OneFifthMore=1.2;  // Between three steps and four.
    static constexpr double Mark=0.0002;       // Apart, eight in turn, none of them nothing.
    struct Asked { double value,at;bool his; }; // HIS: his own given back, which carries no mark.
    VolumeKeys& keys_;
    VolumeHands& hands_;
    VolumeKeys::Log log_;
    // MOVED: the app's setting took hold and his own did not since. OWED: after giving up, that his own came back is still to be seen.
    bool known_=false,keep_=false,holds_=false,wanted_=false,unanswered_=false,rounds_=true,shown_=false,moved_=false,owed_=false;
    double own_=0,seen_=0,askedAt_=0,startedAt_=0,now_=0;
    int failures_=0,turn_=0;
    std::deque<Asked> asked_; // The settings on their way, across every reading.
    static std::string number(double v){char b[16];std::snprintf(b,sizeof(b),"%.4f",v);return b;}
    void say(const std::string& line){if(log_)log_(line);}
    bool small(double d) const {return std::fabs(d)<=StepsInOneDelivery*OneFifthMore*keys_.step();}
    bool onItsWay(const Asked& a) const {return now_-a.at<=InFlight+1e-9;}
    bool hisOnItsWay() const {return std::any_of(asked_.begin(),asked_.end(),[&](const Asked& a){return a.his && onItsWay(a);});}
    // The setting VOLUME is the echo of. A mark tells it however late it comes. Until the phone showed that it keeps what it is given,
    // it is taken to round.
    std::deque<Asked>::iterator echo(double volume) {
        const auto exact=std::find_if(asked_.begin(),asked_.end(),[&](const Asked& a){return std::fabs(volume-a.value)<=Exact && (!a.his || onItsWay(a));});
        if(exact!=asked_.end() || !rounds_)return exact;
        return std::find_if(asked_.begin(),asked_.end(),[&](const Asked& a){return std::fabs(volume-a.value)<=keys_.step()/3 && now_-a.at<=(kept()?InFlightKept:InFlight)+1e-9;});
    }
    // A change A is a likelier press than B: at least a third of a step, and the smaller of the two.
    static bool nearer(double a,double b,double step) {
        a=std::fabs(a);b=std::fabs(b);
        return a>=step/3 && (b<step/3 || a<b-step/3);
    }
    bool set(double value,bool his) {
        if(!hands_.set(value))return false;
        asked_.push_back({value,now_,his});if(asked_.size()>16)asked_.pop_front();
        return true;
    }
    void want(double t){wanted_=true;if(holds_ && hands_.ready())ask(t);}
    void ask(double t) {
        wanted_=false;
        const double value=std::clamp(base()+Mark*(turn_-3.5),0.0,1.0);turn_=(turn_+1)%8;
        askedAt_=t;unanswered_=set(value,false);
        if(unanswered_)say("volume: "+number(value)+" is asked for (the phone's own is "+number(own_)+")");
        else failed("this iOS shows no control for it");
    }
    bool giveHis(const std::string& why) {
        const bool given=set(own_,true);
        say("volume: his own "+number(own_)+(given?" is given back, it was at ":" could not be given back, it is at ")+number(seen_)+" ("+why+")");
        return given;
    }
    // Nothing came for the longest delivery and the margin: the asking took hold unseen, it stands there already, or it did not.
    void readBack(double t) {
        const double value=hands_.read(),asked=std::find_if(asked_.rbegin(),asked_.rend(),[](const Asked& a){return !a.his;})->value,off=std::fabs(value-asked);
        if(off<=keys_.step()/3) {
            unanswered_=false;failures_=0;
            if(std::fabs(value-seen_)<=Exact)return; // It stood there: nothing is shown.
            if(off<=Exact || !shown_ || rounds_){moved_=true;seen_=value;keys_.rebase(value);if(off<=Exact || !shown_)shows(off>Exact,asked,value);}
            return;
        }
        failed("asked for "+number(asked)+", it reads back as "+number(value));if(holds_)ask(t);
    }
    // The phone showed what it does with a value it is given: said when it is first seen, and when it is seen otherwise.
    void shows(bool rounds,double asked,double value) {
        if(shown_ && rounds==rounds_)return;
        shown_=true;rounds_=rounds;
        say(std::string("volume: the phone ")+(rounds?"rounds":"keeps")+" the value it is given ("+number(asked)+" reads back as "+number(value)+")");
    }
    void failed(const std::string& what) {
        say("volume: not set: "+what);
        if(++failures_<2){wanted_=true;return;}
        holds_=wanted_=unanswered_=false;if(!moved_)own_=seen_; // Only he moved it.
        say("volume: the phone's volume cannot be kept; each press changes it");keys_.keep(false);
        if(moved_)undo();
    }
    // The app moved the volume and cannot keep it: his own back, and tick() sees whether it came.
    void undo(){owed_=giveHis("it cannot be kept");if(!owed_)notBack(seen_);}
    void notBack(double value) {
        say("volume: his own "+number(own_)+" is not seen to be back, the volume is "+number(value)+"; that it may have changed is said");
        keys_.keep(false,true);
    }
};
}
