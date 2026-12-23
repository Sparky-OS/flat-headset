// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "VolumeKeys.hpp"
#include <algorithm>
#include <deque>
// The phone's volume kept while the tracked mode's desktop is open, and his own given back when he leaves (row 762i,
// continuation 19, part A). Daniel, 2026-12-22: "yes, it should read the volume and keep it (restore)". It stands between what
// is observed and VolumeKeys: the app's own settings are taken out here, everything else is judged there as before.
//   His own volume is the one read when the session begins, and the one any change that is no key leaves (Control Centre, a
//   route change, an interruption, a jump of more steps than one delivery carries).
//   Kept: his own, moved inside by StepsInOneDelivery+1 steps near an end, so both buttons always have steps to make. After
//   every change read as a key, and after a small one that is none, it is asked for again.
//   An echo: each asking carries a mark of its own, under a thousandth of the volume (nobody hears it), so the app's setting is
//   told from a press that lands on the same place. A phone that rounds what it is given shows that at the first reading back;
//   there an echo could only be the asked value to a third of a step within EchoLatest of the asking, and one case nothing can tell: the other
//   button pressed within that time of a press, before the asking arrived (his quickest change of button was 442 ms): KeepWhereRounded.
//   Not kept: the way to set it is not there, or it reads back as another value twice in a row. Then VolumeKeys' notices stand
//   as rounds 12 to 18 built them, after one sentence that says so.
namespace flatheadset::osd {
// From his phone's logs (builds 13 and 16): the most steps in one delivery, and the longest gap between two (99 ms).
inline constexpr int StepsInOneDelivery=3;
inline constexpr double LongestDelivery=0.099;
// How long an asking may stay unanswered before the volume is read back (ours: the longest delivery and VolumeKeys' margin).
inline constexpr double EchoLatest=LongestDelivery+DeliveryMargin;
// Whether the volume is kept on a phone that rounds what it is given. No (continuation 19's stop rule: no press may be taken for
// the app's own setting in a case that can be made): there it is the case of "not kept". The other way is one word here.
inline constexpr bool KeepWhereRounded=false;
// The phone's volume, for whoever can set it.
struct VolumeHands {
    virtual ~VolumeHands()=default;
    virtual bool ready()=0;            // The control is on the screen: before that nothing is asked and nothing has failed.
    virtual bool set(double volume)=0; // False: this iOS shows no control to set.
    virtual double read()=0;
};
class VolumeKeeper {
public:
    VolumeKeeper(VolumeKeys& keys,VolumeHands& hands,VolumeKeys::Log log,bool keepRounded=KeepWhereRounded):keys_(keys),hands_(hands),log_(std::move(log)),keepRounded_(keepRounded){}
    // The volume is read at T for WHY. KEEP: the desktop is open; otherwise (the end screen) it is only observed.
    void start(double volume,double t,const std::string& why,bool keep) {
        startedAt_=t;
        // The app's own setting read back, the kept one or the one given back, says nothing new about his own volume.
        const bool ours=known_ && ((given_ && echoes(volume,own_)) || (kept_>=0 && echoes(volume,kept_)));
        const bool late=ours && given_ && !echoes(volume,own_); // Given back, and not there yet: its echo is still to come.
        if(ours)keys_.rebase(volume);
        else {own_=volume;say("volume: the phone's own is "+number(own_));}
        known_=true;given_=false;pending_.clear();failures_=0;keep_=keep;holds_=keep;wanted_=false;seen_=volume;
        if(late){pending_.push_back(own_);askedAt_=t;}
        keys_.keep(holds_);keys_.start(volume,t,why);
        // Asked at once, also with his own inside the ends: so the app knows before his first press whether it can, and how.
        if(keep_)want(t);
    }
    void changed(double volume,double t) {
        if(!known_){start(volume,t,"the volume is observed",false);return;}
        for(std::size_t i=0;i<pending_.size();++i)if(echoes(volume,pending_[i]) && (!rounds_ || t-askedAt_<=EchoLatest+1e-9)) {
            const double asked=pending_[i];pending_.erase(pending_.begin(),pending_.begin()+static_cast<std::ptrdiff_t>(i)+1);
            say("volume: "+number(volume)+" is the app's own setting, no key");
            seen_=volume;keys_.rebase(volume);if(!holds_)return;
            tookHold_=true;failures_=0;
            if(asked!=own_ && (std::fabs(volume-asked)<=Exact || !shown_))shows(std::fabs(volume-asked)>Exact,asked,volume);
            return;
        }
        if(t<startedAt_-1e-9 || keys_.paused()){keys_.changed(volume,t);seen_=volume;return;}
        // A setting that took hold unseen (delivered with the press after it): the press is counted from there.
        const double step=keys_.step();double from=seen_;
        for(const double p:pending_)if(nearer(volume-p,volume-from,step))from=p;
        if(from!=seen_)keys_.rebase(from);
        const bool key=keys_.changed(volume,t);const double size=std::fabs(volume-from);
        seen_=volume;
        if(!keep_)return;
        if(!holds_){if(!tookHold_)own_=volume;return;} // Not kept: each press is his, as before.
        if(!key && size>StepsInOneDelivery*OneFifthMore*step) {
            own_=volume;pending_.clear();say("volume: "+number(volume)+" is the phone's own now, no key made it");
        }
        want(t);
    }
    void tick(double t) {
        keys_.tick(t);
        if(kept()) {
            if(wanted_ && hands_.ready())ask(t);
            else if(!pending_.empty() && t-askedAt_>EchoLatest+1e-9)readBack(t);
        }
    }
    // He leaves (the session ends, the app goes away, an interruption takes the sound): his own volume back, once.
    void giveBack(const std::string& why) {
        if(!known_ || !keep_)return;
        const bool moved=tookHold_ || !pending_.empty();
        keep_=false;pending_.clear();wanted_=false;
        if(!moved || std::fabs(seen_-own_)<=Exact){say("volume: the phone has its own, "+number(own_)+" ("+why+")");return;}
        const bool set=hands_.set(own_);
        say("volume: his own "+number(own_)+(set?" is given back, it was at ":" could not be given back, it is at ")+number(seen_)+" ("+why+")");
        if(set){pending_.push_back(own_);askedAt_=1e300;given_=true;}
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
    VolumeKeys& keys_;
    VolumeHands& hands_;
    VolumeKeys::Log log_;
    bool keepRounded_;
    bool known_=false,keep_=false,holds_=false,given_=false,wanted_=false,rounds_=true,shown_=false,tookHold_=false;
    double own_=0,seen_=0,kept_=-1,askedAt_=0,startedAt_=0;
    int failures_=0,turn_=0;
    std::deque<double> pending_;
    static std::string number(double v){char b[16];std::snprintf(b,sizeof(b),"%.4f",v);return b;}
    void say(const std::string& line){if(log_)log_(line);}
    // Until the phone showed that it keeps what it is given, it is taken to round.
    bool echoes(double volume,double asked) const {return std::fabs(volume-asked)<=(rounds_?keys_.step()/3:Exact);}
    // A change A is a likelier press than B: at least a third of a step, and the smaller of the two.
    static bool nearer(double a,double b,double step) {
        a=std::fabs(a);b=std::fabs(b);
        return a>=step/3 && (b<step/3 || a<b-step/3);
    }
    void want(double t){wanted_=true;if(holds_ && hands_.ready())ask(t);}
    void ask(double t) {
        wanted_=false;
        const double value=std::clamp(base()+Mark*(turn_-3.5),0.0,1.0);turn_=(turn_+1)%8;
        askedAt_=t;pending_.push_back(value);if(pending_.size()>8)pending_.pop_front();
        if(hands_.set(value)){kept_=value;say("volume: "+number(value)+" is asked for (the phone's own is "+number(own_)+")");return;}
        pending_.pop_back();failed("this iOS shows no control for it");
    }
    // Nothing came for the longest delivery and the margin: the asking took hold unseen, or it did not.
    void readBack(double t) {
        const double value=hands_.read(),asked=pending_.back();
        if(std::fabs(value-asked)<=keys_.step()/3) {
            pending_.clear();tookHold_=true;failures_=0;seen_=value;keys_.rebase(value);
            shows(std::fabs(value-asked)>Exact,asked,value);return;
        }
        failed("asked for "+number(asked)+", it reads back as "+number(value));if(holds_)ask(t);
    }
    // The phone showed what it does with a value it is given: said when it is first seen, and when it is seen otherwise. The value
    // given back carries no mark, so it shows nothing.
    void shows(bool rounds,double asked,double value) {
        if(shown_ && rounds==rounds_)return;
        shown_=true;rounds_=rounds;
        say(std::string("volume: the phone ")+(rounds?"rounds":"keeps")+" the value it is given ("+number(asked)+" reads back as "+number(value)+")");
        if(!rounds || keepRounded_ || !kept())return;
        // His own back at once; from here on the volume is his to move, as before continuation 19.
        pending_.clear();wanted_=false;holds_=false;tookHold_=false;
        if(std::fabs(value-own_)>Exact && hands_.set(own_)){pending_.push_back(own_);askedAt_=1e300;}
        say("volume: a press could be taken for the app's own setting on such a phone; the volume is not kept, each press changes it");
        keys_.keep(false);
    }
    void failed(const std::string& what) {
        say("volume: not set: "+what);
        if(++failures_<2){wanted_=true;return;}
        holds_=false;pending_.clear();wanted_=false;if(!tookHold_)own_=seen_;
        say("volume: the phone's volume cannot be kept; each press changes it");keys_.keep(false);
    }
};
}
