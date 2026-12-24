// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "VolumeKeys.hpp"
#include "VolumeMemory.hpp"
#include <algorithm>
#include <deque>
#include <optional>
// The phone's volume kept while the tracked mode's desktop is open, and his own given back when he leaves. It stands between what
// is observed and VolumeKeys: the app's own settings are taken out here, everything else is judged there as before.
//   His own volume is the one read when the session begins, and the one any change that is no key leaves (Control Centre, a
//   route change, an interruption, a jump of more steps than one delivery carries).
//   Kept: his own, moved inside by StepsInOneDelivery+1 steps near an end, so both buttons always have steps to make. After
//   every change read as a key, and after a small one that is none, it is asked for again.
//   A setting is on its way until its echo came, across any reading of the volume meanwhile: what equals one of them is the app's
//   own, never his volume and never a press. Each asking carries a mark of its own, under a thousandth of the volume (nobody hears
//   it), so it is told from a press that lands on the same place. A phone that rounds what it is given shows that at the first echo;
//   there the asked value to a third of a step is the app's own while a setting is on its way, and one case nothing can tell: the
//   other button pressed before the setting after a press arrived (the quickest change of button measured was 442 ms). That press may be
//   lost.
//   Each audio output has a volume of its own: what is kept, and what is given back, is the output's
//   that was in use when it was read. iOS tells a new output twice, as another volume and as a route change, and Apple does not say in
//   which order; so within AroundARoute of the notice, on both sides, a change is the new output's own volume and never a press, and
//   nothing is set there before that time is over. Back on an output, his own is the one it had before the app kept it.
//   A press in that time: one step from where the app had this output is a press on it, counted from
//   his own there; the app's old setting there, read back, is no answer to a new asking; a value within one delivery's steps of where the
//   app had the output left is a press on that one and is known again there. Where two readings fit, the quieter of the two is his.
//   Not kept: the way to set it is not there, or it reads back as another value twice in a row. His own is given back, VolumeKeys'
//   notices stand, after one sentence that says so, and a second one if the app moved the volume and his
//   own cannot be shown to be back.
namespace flatheadset::osd {
// From a phone's logs (an iPhone 8 Plus): the most steps in one delivery, and the longest gap between two (99 ms).
inline constexpr int StepsInOneDelivery=3;
inline constexpr double LongestDelivery=0.099;
// How long an asking may stay unanswered before the volume is read back (ours: the longest delivery and VolumeKeys' margin).
inline constexpr double EchoLatest=LongestDelivery+DeliveryMargin;
// How long a setting that only its value tells may be on its way: any on a phone that rounds, and his own given back, which carries
// no mark (ours: over twice what a phone that answers after 0.4 s takes, the slowest phone the tests stand in for).
inline constexpr double InFlight=1.0;
// The same while the volume is kept, so the phone answers in time: past it a press that lands there is a press (ours: twice the
// slowest phone the tests keep, 200 ms, and under the quickest measured change of button, 442 ms).
inline constexpr double InFlightKept=0.4;
// How far apart the two notices of a new audio output may come (ours: Apple gives neither the order nor the time).
inline constexpr double AroundARoute=1.0;
// The phone's volume, for whoever can set it.
struct VolumeHands {
    virtual ~VolumeHands()=default;
    virtual bool ready()=0;            // The control is on the screen: before that nothing is asked and nothing has failed.
    virtual bool set(double volume)=0; // False: this iOS shows no control to set.
    virtual double read()=0;
    virtual std::string output(){return {};} // The audio output in use, as VolumeMemory names it; empty: iOS does not say.
};
class VolumeKeeper {
public:
    VolumeKeeper(VolumeKeys& keys,VolumeHands& hands,VolumeKeys::Log log,VolumeMemory* memory=nullptr):keys_(keys),hands_(hands),log_(std::move(log)),memory_(memory?*memory:mine_){}
    VolumeKeeper(const VolumeKeeper&)=delete;VolumeKeeper& operator=(const VolumeKeeper&)=delete;
    // The volume is read at T for WHY. KEEP: the desktop is open; otherwise (the end screen) it is only observed.
    void start(double volume,double t,const std::string& why,bool keep) {
        const std::string here=hands_.output();
        if(known_ && another(here)){moveTo(here,volume,t,why,keep);return;}
        if(VolumeMemory::named(here))out_=here;
        const bool ended=known_ && !keep && !keys_.paused(),first=!known_;
        now_=startedAt_=t;
        if(first && recovered(volume,!keep)){}
        // What was seen last, or a setting of the app's own, says nothing new about his volume; nor does a step of a button that comes
        // to light only with the session's end.
        else if(known_ && (std::fabs(volume-seen_)<=1e-6 || echo(volume)!=asked_.end()))keys_.rebase(volume);
        else if(!(ended && small(volume-seen_))){own_=volume;moved_=apps_=false;back_.reset();say("volume: the phone's own is "+number(own_));}
        if(const auto* k=memory_.at(out_);k && k->given && std::fabs(volume-own_)<=Exact)isBack(volume);
        begin(volume,t,why,keep);
        // Asked at once, also with his own inside the ends: so the app knows before his first press whether it can, and how.
        if(keep_)want(t);
        else if(first)giveHisHere();
    }
    // iOS says that a device came or went: the sound may go to another output now, one iOS names or one it does not.
    void route(double volume,double t,const std::string& why,bool keep) {
        const std::string here=hands_.output();
        if(!known_ || (VolumeMemory::named(here) && here==out_)){say("volume: "+why+", the output is the same ("+VolumeMemory::kind(out_)+")");return;}
        moveTo(here,volume,t,why,keep);
    }
private:
    void begin(double volume,double t,const std::string& why,bool keep) {
        known_=true;failures_=0;keep_=keep;holds_=keep;wanted_=unanswered_=waits_=false;seen_=volume;strayed_.reset();
        if(keep_)keys_.keep(true);else keys_.letGo();
        keys_.start(volume,t,why);
    }
public:
    void changed(double volume,double t) {
        if(!known_){start(volume,t,"the volume is observed",false);return;}
        now_=std::max(now_,t);
        const bool old=t<startedAt_-1e-9; // Observed before the volume was read again: the reading is newer.
        if(!old && !keys_.paused())if(const std::string here=hands_.output();another(here)){moveTo(here,volume,t,"another audio output",keep_);return;}
        if(const auto a=echo(volume);a!=asked_.end()) {
            const Asked asked=*a;asked_.erase(a);
            say("volume: "+number(volume)+" is the app's own setting, no key");
            if(!old && !asked.his && t<settles_-1e-9) { // On an output just come back to it may be the one of then: his own is the one of then too.
                superseded();if(back_ && ours(*back_,volume)){own_=back_->own;sure_=sure_ || !rounds_;}
                apps_=true;
            }
            if(!old){seen_=volume;keys_.rebase(volume);}
            if(asked.his) {
                if(std::fabs(asked.value-own_)<=Exact) {
                    moved_=false;if(!kept())isBack(volume);
                    // Where it rounds, settings that land on one place show one echo: those asked before this one have landed.
                    if(!kept() && rounds_)asked_.erase(std::remove_if(asked_.begin(),asked_.end(),[&](const Asked& b){return b.at<=asked.at;}),asked_.end());
                }
                else if(!kept())giveHis("he changed it meanwhile");
                return;
            }
            moved_=true;
            if(!kept()){if(keep_ && !hisOnItsWay())undo();return;} // It came after the app had given up.
            unanswered_=false;failures_=0;if(!old)memory_.heard(out_,volume);
            if(std::fabs(volume-asked.value)<=Exact || !shown_)shows(std::fabs(volume-asked.value)>Exact,asked.value,volume);
            lower(t);
            return;
        }
        if(old) {
            if(now_<settles_-1e-9)late(volume);
            keys_.changed(volume,t);return;
        }
        if(t<settles_-1e-9) { // The output changed just now: its own volume, whatever was read there before.
            if(std::fabs(volume-seen_)<=1e-6)return; // What stands there already is told again: nothing new.
            const double off=std::fabs(volume-seen_);const bool far=!small(off),step=off<=keys_.step()*4/3;
            const auto* old=memory_.at(from_);const bool its=old && (VolumeMemory::stands(*old,volume) || press(*old,volume)); // As the old output's last would read.
            if(keep_ && !step && apps_ && sure_ && back_ && its) {
                late(volume);say("volume: "+number(volume)+" is the last of the output left, heard late");return; // This one stands where the app had it, and that was read.
            }
            bool known=false;if(!VolumeMemory::named(out_))if(const std::string was=memory_.left(volume,from_);!was.empty()){known=was!=out_;out_=was;back_=paired();}
            // At most a step from where the app has this output (less where the phone goes to its next whole step): a press on it, counted from his own there; or the quieter of that and what stands
            // there, where that step may as well be the volume he left there; a louder one that may be the old output's is not counted.
            if(keep_ && !known && step && apps_ && (sure_ || (back_ && moved_)) && !(back_ && ours(*back_,volume))) {
                if(!its || volume<seen_)own_=std::clamp(own_+(volume<seen_ && off<keys_.step()*2/3?-keys_.step():volume-seen_),0.0,1.0);
                if(!sure_ && !(back_ && back_->away))own_=std::min(own_,volume);
                settling_=true;seen_=volume;keys_.rebase(volume);
                say("volume: a press as the output changed (to "+number(volume)+"): his own there is "+number(own_));
            } else {
                // A second one: the first may have been the old output's last, heard late.
                superseded();
                settling_=true;seen_=volume;keys_.rebase(volume);sure_=far;
                resolve(volume);
                say("volume: "+number(volume)+" is this output's volume, no key made it (his own there is "+number(own_)+")");
            }
            if(!keep_)giveHisHere();else lower(t);
            return;
        }
        // A setting that took hold unseen (delivered with the press after it): the press is counted from there.
        const double step=keys_.step();double from=seen_;
        for(const auto& a:asked_)if(!a.his && onItsWay(a) && nearer(volume-a.value,volume-from,step))from=a.value;
        if(from!=seen_)keys_.rebase(from);
        Stray stray{volume,seen_,own_,t,false,{}};if(const auto* k=memory_.at(out_))stray.kept=*k;
        const bool away=!small(volume-from),key=keys_.changed(volume,t);
        stray.key=key;strayed_=stray;
        seen_=volume;
        if(!kept()) { // Each change is his, as before; but a step made before his own came back says nothing.
            // Asked for where it stood already, his own shows no echo: then only a step that was on its way before says nothing.
            const bool late=hisOnItsWay() && (inPlace_<0 || (now_-inPlace_<=EchoLatest+1e-9 && std::fabs(volume-from)<=OneStep*step+1e-9));
            if(away || !late){own_=volume;moved_=false;memory_.erase(out_);}
            return;
        }
        if(!key && away){own_=volume;moved_=false;say("volume: "+number(volume)+" is the phone's own now, no key made it");}
        want(t);
    }
    void tick(double t) {
        now_=std::max(now_,t);keys_.tick(t);
        if(kept())memory_.again(out_);
        if(waits_ && !keep_ && !hisOnItsWay())giveHisHere();
        if(kept() && t>=settles_) {
            if(wanted_ && hands_.ready())ask(t);
            else if(unanswered_ && t-askedAt_>EchoLatest+1e-9)readBack(t);
        } else if(!kept() && owed_ && !hisOnItsWay()) {
            owed_=false;const double value=hands_.read();
            if(moved_ && std::fabs(value-own_)>(rounds_?keys_.step()/3:Exact))notBack(value);
            else if(moved_)isBack(value);
        }
    }
    // He leaves (the session ends, the app goes away, an interruption takes the sound): his own volume back, once.
    void giveBack(const std::string& why) {
        if(!known_ || !keep_)return;
        if(const std::string here=hands_.output();another(here))moveTo(here,hands_.read(),now_,why,true); // iOS did not tell yet.
        // A new output whose volume was not heard yet: it is read, for nothing is given back there that is not its own.
        if(now_<settles_-1e-9 && !settling_)if(const double there=hands_.read();std::fabs(there-seen_)>1e-6 && echo(there)==asked_.end())changed(there,now_);
        keep_=wanted_=unanswered_=owed_=false;memory_.unwatched();if(back_)back_->away=false;
        // Where it rounds, what looks like his own may be the app's setting before a step that is still to be heard.
        const auto* k=memory_.at(out_);
        bool away=std::fabs(seen_-own_)>Exact || (k && !k->given && rounds_);
        for(const auto& a:asked_)away=away || (!a.his && onItsWay(a) && (!shown_ || !rounds_ || std::fabs(a.value-own_)>keys_.step()/3));
        if(away)giveHis(why);
        else say("volume: the phone has its own, "+number(own_)+" ("+why+")");
    }
    void pause(const std::string& why){giveBack(why);keys_.pause(why);}
    bool kept() const {return keep_ && holds_;}
    double own() const {return own_;}
    // Where the volume stands if the app put it above his own, for the text that says so; 0: it did not.
    double raised() const {const auto* k=memory_.at(out_);return kept() && k && !k->given && base()>own_+Exact?base():0;}
    // What is kept for his own volume, without the asking's mark.
    double base() const {const double m=std::min(0.5,(StepsInOneDelivery+1)*keys_.step());return std::clamp(own_,m,1-m);}
private:
    static constexpr double Exact=VolumeMemory::Exact;
    static constexpr double OneFifthMore=1.2;  // Between three steps and four.
    static constexpr double Mark=0.0002;       // Apart, eight in turn, none of them nothing.
    struct Asked { double value,at;bool his; }; // HIS: his own given back, which carries no mark.
    VolumeKeys& keys_;
    VolumeHands& hands_;
    VolumeKeys::Log log_;
    // MOVED: the app's setting took hold and his own did not since. OWED: after giving up, that his own came back is still to be seen.
    // WAITS: his own is to be given back on this output, once another giving back is over.
    bool known_=false,keep_=false,holds_=false,wanted_=false,unanswered_=false,rounds_=true,shown_=false,moved_=false,owed_=false,waits_=false;
    double own_=0,seen_=0,askedAt_=0,startedAt_=0,now_=0;
    int failures_=0,turn_=0;
    std::deque<Asked> asked_; // The settings on their way, across every reading.
    VolumeMemory mine_;VolumeMemory& memory_;std::string out_="?0"; // OUT: the output in use, as far as iOS told.
    // The last change that was no setting of the app's, and what stood before it: the new output's own volume, if one is told now.
    struct Stray { double value,seen,own,at;bool key;std::optional<VolumeMemory::Kept> kept; };
    std::optional<Stray> strayed_;
    double inPlace_=-1; // When his own was given back where the volume already stood at it; -1: it did not.
    std::string from_;bool settling_=false;double settles_=-1;// SETTLING: a volume was heard since the output changed. SETTLES: until then nothing is set on a new output.
    // Since the output changed. BACK: what the app knew of this one as the sound came to it. APPS: what stands on it is the app's setting.
    // SURE: his own there is known by more than a step. FRESH: the first reading, FIRST, was a new one.
    std::optional<VolumeMemory::Kept> back_;bool apps_=false,sure_=false,fresh_=false;double first_=0;
    std::optional<VolumeMemory::Kept> paired(){const auto* k=memory_.at(out_);return k?std::optional<VolumeMemory::Kept>(*k):std::nullopt;}
    bool ours(const VolumeMemory::Kept& k,double volume) const {return VolumeMemory::stands(k,volume) && memory_.holds(k,volume);}
    bool another(const std::string& here) const {return VolumeMemory::named(here) && VolumeMemory::named(out_) && here!=out_;}
    // The volume read on the output in use is his own there, but for one the app kept: that has the own it had then.
    void resolve(double volume) {
        apps_=back_ && ours(*back_,volume);
        moved_=back_ && (back_->away || apps_);own_=moved_?back_->own:volume;
        if(apps_ && !back_->away && !VolumeMemory::named(out_))own_=std::min(own_,volume); // Known by its volume alone: the quieter.
    }
    // The first reading. True: the app kept this output's volume and never gave it back (it was ended, or it could not).
    bool recovered(double volume,bool shown) {
        const auto* k=memory_.at(out_);if(!k)return false;
        const auto was=*k;own_=was.own;
        if(std::fabs(volume-was.own)<=Exact){isBack(volume);return true;}
        if(!VolumeMemory::stands(was,volume)) {
            memory_.erase(out_);say("volume: an earlier opening left "+number(was.value)+" here for his own "+number(was.own)+"; it is "+number(volume)+" now, moved since: left so");return false;
        }
        if(!memory_.holds(was,volume)) {
            own_=volume;memory_.erase(out_);say("volume: an earlier run of the app left "+number(volume)+" here for his own "+number(was.own)+", too long ago to raise it: he may have set it since. Left so");return false;
        }
        if(was.given)asked_.push_back({was.own,now_,true}); // Asked for a moment ago, on another page.
        moved_=true;say("volume: an earlier opening left "+number(volume)+" here: his own is "+number(own_)+(shown?"":", given back when he leaves"));
        return true;
    }
    void isBack(double volume){memory_.erase(out_);say("volume: his own "+number(own_)+" is back"+VolumeMemory::as(own_,volume));}
    // What was given back a moment ago, on the output before, may still land here: then once that time is over (tick).
    void giveHisHere(){waits_=moved_ && std::fabs(seen_-own_)>Exact && hisOnItsWay();if(moved_ && !waits_ && std::fabs(seen_-own_)>Exact)giveHis("the app had set it on this output");}
    // The sound goes to another output, HERE (empty: iOS does not name it), where the volume reads as VOLUME.
    void moveTo(const std::string& here,double volume,double t,const std::string& why,bool keep) {
        std::optional<Stray> stray;if(strayed_ && t-strayed_->at<=AroundARoute+1e-9)stray=strayed_;
        // Nothing new is read (what was seen last, or a setting of the app's): what was heard just before was the new output's own.
        // The app's old setting on an output it knows is that output's, not an answer; unless a change that was no press told it just before.
        const auto* there=VolumeMemory::named(here)?memory_.at(here):nullptr;
        const bool same=std::fabs(volume-seen_)<=1e-6,nothingNew=same || (echo(volume)!=asked_.end() && !(there && VolumeMemory::asSet(*there,volume))),its=stray && (nothingNew || (!stray->key && std::fabs(volume-stray->value)<=near()));
        // As the old output was left: where the app had it before that change, if it was the new one's; or where that change left it, if
        // it was his press after all.
        if(kept())if(const auto* now=memory_.at(out_)) {
            auto left=its && stray->kept?*stray->kept:*now;
            left.left=its?stray->seen:seen_;left.away=left.gone=true;left.also={volume,seen_};if(stray)left.also.push_back(stray->value);
            left.pressed.clear();if(its && press(left,stray->value))left.pressed.push_back(stray->value);
            // What was asked for there since may have landed, or did.
            if(its){if(press(left,now->value))left.pressed.push_back(now->value);for(const auto& a:asked_)if(!a.his && a.at>=stray->at-1e-9 && press(left,a.value))left.pressed.push_back(a.value);}
            memory_.put(left);
        }
        if(stray && stray->key)keys_.takeBack(t);
        const double heard=its?stray->value:volume;
        const std::string from=from_=out_;out_=VolumeMemory::named(here)?here:memory_.unnamed(heard,from);
        now_=startedAt_=t;settles_=t+AroundARoute;settling_=false;owed_=false;
        back_=paired();fresh_=!nothingNew;first_=volume;
        sure_=its?!stray->key:fresh_ && !small(volume-seen_);
        resolve(heard);
        // A press on the output left, or this one's own volume? This one stands where the app had it: the quieter.
        if(its && !apps_ && back_ && !back_->away && ours(*back_,volume)){own_=std::min(back_->own,heard);moved_=apps_=true;}
        else if(apps_ && !rounds_ && std::fabs(heard-seen_)>1e-6)sure_=true;
        // What is read is what the output left had, or a press on it: this one's own may never be told, where a setting of the app's lands on it
        // first. The quieter of the two.
        const auto* gone=memory_.at(from);
        if((nothingNew || (gone && press(*gone,volume))) && !(its && sure_) && !moved_ && back_){own_=std::min(back_->own,heard);moved_=true;}
        if(its && sure_ && std::fabs(volume-heard)>1e-6)apps_=true; // The app's setting took hold on it before iOS told of the change.
        say("volume: the sound goes from "+VolumeMemory::kind(from)+" to "+VolumeMemory::kind(out_)+", his own there is "+number(own_));
        begin(volume,t,why,keep);
        if(!keep_)giveHisHere();else {want(t);lower(t);}
    }
    // Another volume is heard on this output: what was read or heard before it may have been the last of the one left.
    void superseded(){if(fresh_ || settling_)late(seen_);if(fresh_ && std::fabs(first_-seen_)>1e-6)late(first_);fresh_=false;}
    // VOLUME may be the last of the output left, heard late.
    void late(double volume){if(auto* k=memory_.at(from_);k && k->away && press(*k,volume)){auto left=*k;left.pressed.push_back(left.left);left.left=volume;memory_.put(left);}}
    // VOLUME is what a press makes of where the app had the output K.
    bool press(const VolumeMemory::Kept& k,double volume) const {return !VolumeMemory::stands(k,volume) && (small(volume-k.value) || small(volume-k.left));}
    // A setting meant for the output before landed on this one, above his own here: that is not left there for the time the notices take.
    void lower(double t){if(kept() && t<settles_ && hands_.ready() && seen_>std::max(own_,base())+keys_.step()/3){ask(t);wanted_=true;}}
    static std::string number(double v){return VolumeMemory::number(v);}
    void say(const std::string& line){if(log_)log_(line);}
    double near() const {return rounds_?keys_.step()/3:Exact;}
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
    void want(double t){wanted_=true;if(holds_ && t>=settles_ && hands_.ready())ask(t);}
    void ask(double t) {
        wanted_=false;
        const double value=std::clamp(base()+Mark*(turn_-3.5),0.0,1.0);turn_=(turn_+1)%8;
        askedAt_=t;unanswered_=set(value,false);
        if(unanswered_)memory_.put({out_,own_,value,seen_,near(),false,false,{},{}}); // It stands where it was heard until the answer comes.
        if(unanswered_)say("volume: "+number(value)+" is asked for (the phone's own is "+number(own_)+")");
        else failed("this iOS shows no control for it");
    }
    bool giveHis(const std::string& why) {
        const bool given=set(own_,true);inPlace_=std::fabs(seen_-own_)<=Exact?now_:-1;
        if(auto* k=memory_.at(out_))k->given=given;
        say("volume: his own "+number(own_)+(given?" is given back, it was at ":" could not be given back, it is at ")+number(seen_)+" ("+why+")");
        return given;
    }
    // Nothing came for the longest delivery and the margin: the asking took hold unseen, it stands there already, or it did not.
    void readBack(double t) {
        const double value=hands_.read(),asked=std::find_if(asked_.rbegin(),asked_.rend(),[](const Asked& a){return !a.his;})->value,off=std::fabs(value-asked);
        if(off<=keys_.step()/3) {
            unanswered_=false;failures_=0;
            if(std::fabs(value-seen_)<=Exact)return; // It stood there: nothing is shown.
            if(off<=Exact || !shown_ || rounds_){moved_=true;seen_=value;keys_.rebase(value);memory_.heard(out_,value);if(off<=Exact || !shown_)shows(off>Exact,asked,value);}
            return;
        }
        failed("asked for "+number(asked)+", it reads back as "+number(value));if(holds_)ask(t);
    }
    // The phone showed what it does with a value it is given: said when it is first seen, and when it is seen otherwise.
    void shows(bool rounds,double asked,double value) {
        if(shown_ && rounds==rounds_)return;
        shown_=true;rounds_=rounds;if(const auto* k=memory_.at(out_)){auto known=*k;known.near=near();memory_.put(known);}
        say(std::string("volume: the phone ")+(rounds?"rounds":"keeps")+" the value it is given ("+number(asked)+" reads back as "+number(value)+")");
    }
    void failed(const std::string& what) {
        say("volume: not set: "+what);
        if(++failures_<2){wanted_=true;return;}
        holds_=wanted_=unanswered_=false;if(!moved_){own_=seen_;memory_.erase(out_);} // Only he moved it.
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
