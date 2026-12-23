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
// moves the phone's volume (iOS's rule), and a press that cannot move it (volume up at the top,
// volume down at the bottom) is not seen at all. Since continuation 19 the app sets the volume back after each (VolumeKeeper.hpp, on
// Daniel's word of 2026-12-22); here only the presses are read.
// A held button: iOS repeats its step while it is held. Apple's pages do not say after how long the first repeat comes nor
// how often the next ones come; every step is logged with its time and the time since the step before, and Daniel's try
// of 19 December gave his phone's numbers (round 10, VolumeRepeat below).
//   A touch is one step, or steps in the same direction that come as iOS's repeat (gap() below).
//   One step, and no repeat in its window: a press, told when the window and DeliveryMargin end. A step sooner than the
//   window: a click, so the step before is a press at once and this one begins a new touch.
//   The repeat: the button is held. The hold acts HoldSeconds after the first step, as the controller's does, at once if
//   the repeat came later, or when the touch ends if that comes first; the touch's further steps do nothing. Inside a
//   touch iOS is repeating, a change of more steps than one in its direction is its steps delivered together (his phone
//   delivered two steps in one change seven times in two holds).
//   A hold is known by its third step (continuation 16, settled point 3, on every page and with the menu closed): two steps at
//   the distance of iOS's first repeat are the start of a hold, or a press and the first step of the next touch. A third step at
//   iOS's cadence tells the hold, since the first step. When none comes within the next repeat's bound (nextLatest, and
//   DeliveryMargin), the first step was a press, told then, and the second is the first step of a touch of its own, from its own
//   time: a press if nothing follows it, a hold if its own repeats come. So presses at any even pace are presses, and a press,
//   then a hold is that. What this withdrew: a button held only until its first repeat (0.36 to 0.42 s, two steps) was one hold
//   and is now two presses. At the very top or bottom, where no third step can come, two steps are a hold, and it does not wait.
// Only the buttons are keys (round 9, settled point 2): a change counts only while the app is active (pause() and start()
// from the screen: resigning active, becoming active, an audio route change, an interruption); outside a touch iOS is
// repeating, a change larger than one step is never a key, the first change after a start included.
// The step (round 10, REVIEW-c9 points 2 and 3): until the phone shows its own, a change is judged against one sixteenth
// (UnlearnedStep); the phone's step is learned from two one-step changes in a row of the same size that do not end at the
// very top or bottom, and holds until the volume is read again, and then until the phone shows another (continuation 20, settled point 3:
// kept across readings; another output may have another step). So a short first change (the volume left
// between two marks) teaches nothing, and every full press after it is still a key. A phone whose step is larger than
// OneStep sixteenths (0.094) would otherwise have no key at all, every change being "more than one step" (round 11, the
// reading's owed point): before a step is learned, two changes in a row of the same size larger than that, outside a
// touch iOS is repeating and not ending at the very top or bottom, teach it; the first of the two is no key, the second
// is judged as one step. Continuation 12, settled point 8: such a step is only provisional, because his phone (one
// twentieth) delivers two steps in one change at times; two one-step changes in a row of the same size, smaller than it,
// teach the phone's own step.
// The brightness page ("inside the brightness sub menu, a bar is shown and clicks adjust it"; "by clicks I mean single
// presses on volume plus and volume down"; continuation 13, settled points 2 and 3): a hold is not clicks. A touch that
// begins there tells its first two steps at once as clicks (two presses three a second look like iOS's first repeat); the
// third step of one repeating touch is the hold, in both directions: the hold's own two clicks are taken back and nothing
// else (Menu::takeClicksBack), then a hold of down goes back one level and a hold of up stays on the bar. Continuation 14,
// settled point 2: a click can come before the hold at the same distance as iOS's first repeat (0.31 to 0.41 s). What tells
// the hold is its second repeat, which comes at iOS's cadence; so a third step again at the first repeat's distance is a
// click, or a held button's own first repeat: the oldest click is then a click for good, and the last two steps are the ones
// a hold would take back. A touch that begins on another page keeps the rule above (round 10).
// The end screen (continuation 13, settled point 4): once the session ended only a touch that begins then goes back. A step
// in the same direction as the one before continues what the person was doing while it follows by the bound of iOS's next
// repeats (RepeatTiming::nextLatest), back to one seen before the end; and once, at the distance of iOS's first repeat (up to
// firstLatest, 0.412 s): dropped and logged. Continuation 14, settled point 4: only once, so a held button never leaves the
// screen and a person's second press does.
// The ends of the range, said truthfully (round 9, settled point 3): at the top, volume up is not seen at all; less than
// two steps below it, a press of up is seen and a hold is not (a hold is seen only through its second step); the same at
// the bottom. Said from the start with the step the code judges by (one sixteenth until the phone's is learned). The brightness
// page has its own (continuation 15, settled point 1): the hold that opens it usually fills the volume, and a press of up is
// then not seen there; at the bottom a press of down is not, nor its hold. After a hold of down went back from the full bar the
// main page says while there is too little room to open the bar again and raise it (continuation 17, settled point 6): RoomSteps.
namespace flatheadset::osd {
// The repeat of a held volume button, as windows after the step before: the first repeat, then each next one. A next
// one has no earliest: his phone delivered repeats 3 ms and 17 ms apart (two changes in one turn of its run loop).
struct RepeatTiming {
    double firstEarliest,firstLatest,nextLatest;
    // Before the touch's first repeat, a step no later than this after the one before was delivered together with it (his
    // phone: 3 ms apart), faster than a person presses twice.
    double together;
    // Unmeasured: any step within LONGEST seconds of the one before is the repeat (continuation 8's rule; kept as the
    // tests' stand-in for a phone whose first repeat would come late).
    static constexpr RepeatTiming upTo(double longest){return {0,longest,longest,longest};}
    // Measured on the phone: iOS's first repeat comes DELAY after the first step, and the next ones are delivered CADENCE
    // apart, each within TOLERANCE; a next one may be delivered as late as LATEST (continuation 14, settled point 3).
    static constexpr RepeatTiming measured(double delay,double cadence,double tolerance,double latest) {
        return {delay-tolerance,delay+tolerance,latest,cadence+tolerance};
    }
};
enum class Gap { Sooner, Repeat, Later };
// The press-or-hold rule: a step INTERVAL seconds after the step before it, in a touch whose repeat has (REPEATED) or has
// not come yet. Repeat: iOS's own repeat, the button is held. Sooner: it cannot be iOS's repeat, so it is a click. Later:
// the touch had already ended; this step begins a new one. Before the first repeat a step within TOGETHER of the one before
// is a repeat too: steps delivered together, faster than any person presses twice.
inline Gap gap(double interval,bool repeated,const RepeatTiming& r) {
    if(repeated)return interval<=r.nextLatest+1e-9?Gap::Repeat:Gap::Later;
    if(interval<=r.together+1e-9)return Gap::Repeat;
    return interval<r.firstEarliest-1e-9?Gap::Sooner:interval>r.firstLatest+1e-9?Gap::Later:Gap::Repeat;
}
// A step INTERVAL after the one before it lies where iOS's first repeat of a button held since that one would.
inline bool atFirstRepeat(double interval,const RepeatTiming& r){return interval>=r.firstEarliest-1e-9 && interval<=r.firstLatest+1e-9;}
// iOS's repeat on Daniel's phone (the try of 2026-12-19, build 13, a 1920x1080 panel; read from his log in round 10 of row
// 762i): a second step came 352, 362 and 373 ms after the first in three touches whose first two steps came one at a time
// (mean 362 ms). Only the 352 ms one is shown to be a hold: its repeats went on at iOS's cadence (the long hold of down, 18
// steps in 598 ms). The 373 ms one (down, 0.95 to 0.90) stopped with room to go on: a release about 0.37 to 0.41 s after
// the button, or two presses. The 362 ms one (up, 0.95 to 1.00) reached the top, so it cannot show which (round 11,
// settled point 5). After the first repeat the long hold of up moved 15 steps in 570 ms; the steps logged with a time
// came 17 to 99 ms apart (19 gaps, mean 62 ms), and seven of those gaps (65 to 85 ms) also hold a change of two steps that
// the log gives without a time. Two gaps of his are left out: 736 ms (up, 0.75 to 0.80; build 13's 0.75 s rule read it
// as a hold), which nothing in the log tells from two presses or a hold that stopped, and 3 ms, two steps delivered
// together. The next 1848 ms are not presses one at a time: the log has a change of two steps between them (21:38:28).
inline constexpr double MeasuredRepeatDelay=0.362;
inline constexpr double MeasuredRepeatCadence=0.062;
// That is the gap between two deliveries, not the time of one step: a delivery carries up to three. Steps counted over the time of
// a hold, in the eight holds of builds 13 and 16 (continuation 19, his logs): 99 steps in 3.290 s, 33.2 ms each (29.9 to 35.8).
inline constexpr double MeasuredStepTime=0.033;
// How far a repeat may come from those numbers (round 9's proposal, settled as built by REVIEW-c9; his three delays lie
// within 11 ms of their mean and his longest delivery gap 37 ms above the cadence).
inline constexpr double RepeatTolerance=0.05;
// The latest a next repeat is still the same hold's (continuation 15, settled point 3: 0.15 s; not a figure of his phone, whose
// longest gap was 99 ms). One delivered later than cadence and tolerance (0.112 s, the bound of rounds 10 to 13) split a held
// button in two; the 0.2 s of continuation 14 took a person's third click, 0.18 to 0.2 s after the second, for a hold's repeat.
// Between them no bound separates a late repeat from a quick click: tests hold a row on each side (0.145 and 0.155 s).
inline constexpr double NextRepeatLatest=0.15;
inline constexpr RepeatTiming VolumeRepeat=RepeatTiming::measured(MeasuredRepeatDelay,MeasuredRepeatCadence,RepeatTolerance,NextRepeatLatest);
// Continuation 8's unmeasured rule (any step within 0.75 s is the repeat), now only the tests' stand-in.
inline constexpr double StandInRepeatSeconds=0.75;
// The step a change is judged against until the phone shows its own (REVIEW-c9 point 3: one sixteenth). His phone's
// step is one twentieth (every volume in his log is a multiple of 0.05), which is under OneStep times this, so its
// presses are keys from the first; at 0.90 and 0.10 the notice says a hold is not seen until his step is learned.
inline constexpr double UnlearnedStep=1.0/16;
// A change up to this many times the step is one step (a two-step jump is twice it).
inline constexpr double OneStep=1.5;
// The finest step a phone may show while the app keeps the volume (ours: under his one twentieth, over the largest rest of one
// that would then be read as less than a step).
inline constexpr double FinestStep=0.043;
// Two changes whose sizes differ by less than this are the same step (a learned step needs two in a row).
inline constexpr double SameStep=0.002;
// How late a step may reach the menu after its time was taken: iOS delivers the change on a thread it does not name and
// Desktop.mm passes it to the main thread with its time. The timer ends a touch only this long after the repeat's window,
// so a repeat stamped inside the window is never taken for a new touch (round 9; ours, not measured: one and a half of the
// menu timer's 30 Hz periods). A press is told that much later.
inline constexpr double DeliveryMargin=0.05;
// How many steps below the top the volume must be for the hold of up that opens the brightness page to leave two presses of up
// (continuation 17, settled point 6): the steps of a hold that acts at HoldSeconds (and up to a turn of the menu's 30 Hz timer
// later) and is let go LETGO after the page shows, its first repeat as early as it may come, one every MeasuredStepTime, and two
// more. LETGO is no smaller than his longest logged hold after the bar (build 16, 19:25:21Z: 0.26 to 0.32 s, to full volume, so
// it may have been longer); who holds on longer fills the volume again, and the page says so again. It counts only where the
// volume cannot be kept. That is his
// phone's whole range, so two steps above the bottom is where it goes: 18 steps, which his own first repeat (0.362 s) leaves two
// presses of. One step lower, the press that puts the mark on Brightness would reach the end, where two steps are a hold, and close the menu.
inline constexpr double LetGo=0.32;
inline constexpr long RoomSteps=2+2+static_cast<long>((HoldSeconds+1.0/30+LetGo-VolumeRepeat.firstEarliest)/MeasuredStepTime);
class VolumeKeys {
public:
    using Log=std::function<void(const std::string&)>;
    VolumeKeys(Menu& menu,Log log,RepeatTiming timing=VolumeRepeat):menu_(menu),log_(std::move(log)),timing_(timing){}
    // The volume is read at T, as the new starting point, for WHY: observation starts, the app became active again, the
    // audio route changed, an interruption ended. Nothing acts: a touch not yet told is dropped, and a change
    // observed before T (delivered late) is no key. The step the phone showed stays.
    void start(double volume,double t,const std::string& why="the volume is observed") {
        drop(why);
        // A step that came between the last change seen and this reading, as the session ended, is of a touch in flight.
        if(menu_.waitsToGoBack() && !endSeen_) {
            endSeen_=true;
            if(known_ && !paused_ && std::fabs(volume-volume_)>1e-6)saw(volume>volume_?Key::Up:Key::Down,t);
        }
        paused_=false;known_=true;volume_=volume;learned_=false;lastSize_=0;coarse_=0;haveStep_=false;startedAt_=t;
        say("volume: observed from "+number(volume)+" ("+why+")");update();
    }
    // The app is not active (Control Centre, a call, Siri, an alert), or an interruption began: no change is a key until
    // the next start().
    void pause(const std::string& why) {
        drop(why);
        if(paused_)return;
        paused_=true;say("volume: changes are not keys now ("+why+")");
    }
    // The step the phone showed before this screen opened (VolumeMemory::step).
    void know(double step){if(step>0)step_=step;}
    // The touch going on was no touch, the audio output changed: its clicks on the brightness page are undone; start() drops the rest.
    void takeBack(double t){if(active_ && clicks_)menu_.takeClicksBack(t);}
    // The volume moved to VOLUME by the app's own setting (VolumeKeeper.hpp): no key; what comes next is judged from there.
    void rebase(double volume){if(!known_)return;volume_=volume;update();}
    // The app keeps the volume (no end is reached, so no notice is due), or cannot (said once, then the notices stand).
    // MOVED: and the app moved it, and his own is not seen to be back: said too, in the same place.
    void keep(bool kept,bool moved=false) {
        if(!kept && kept_)unkept_=true;
        if(moved){unkept_=true;unkeptShown_=false;}
        unkeptMoved_=!kept && moved;
        kept_=kept;if(known_)update();
    }
    // The app no longer keeps it (the end screen only reads it): nothing failed, so nothing is said of that.
    void letGo(){kept_=unkept_=unkeptMoved_=false;if(known_)update();}
    // The observed volume changed to VOLUME at T. True: a step of a button.
    bool changed(double volume,double t) {
        if(!known_){start(volume,t);return false;}
        if(t<startedAt_-1e-9) {
            if(std::fabs(volume-volume_)>1e-6)saw(volume>volume_?Key::Up:Key::Down,t);
            say("volume: a change to "+number(volume)+" observed before the volume was read again is no key");return false;
        }
        const double delta=volume-volume_,size=std::fabs(delta);
        if(size<1e-6){say("volume: an observation with no change at "+number(volume));return false;}
        volume_=volume;
        if(paused_){say("volume: a change to "+number(volume)+" while the app is not active is no key");update();return false;}
        const Key key=delta>0?Key::Up:Key::Down;
        const bool atEnd=volume<=1e-6 || volume>=1-1e-6;
        if(menu_.waitsToGoBack()) {
            // Settled point 4 of continuation 13: the end screen is left only by a touch that begins on it; of continuation 14:
            // the first repeat's distance is dropped once.
            const double since=t-seenAt_;const bool next=since<=timing_.nextLatest+1e-9;
            if(seen_ && key==seenKey_ && (next || (!firstDropped_ && since<=timing_.firstLatest+1e-9))) {
                if(!next)firstDropped_=true;
                say(std::string("volume: step ")+name(key)+", "+std::to_string(ms(t-seenAt_))+" ms after the last (to "+number(volume)
                    +"), goes on from before the session ended: dropped, the end screen stays");
                saw(key,t);update();return true;
            }
        } else saw(key,t);
        const bool same=active_ && key==key_;
        Gap g=same?gap(t-last_,repeated_,timing_):Gap::Later;
        // A third step later than iOS's next repeat, before the timer told it: the first of the two was a press, and this step is
        // judged as the one after the second alone (continuation 16, settled point 3).
        if(same && maybe_ && g==Gap::Later){firstWasAPress(t);g=gap(t-last_,repeated_,timing_);}
        // On the brightness page, again at the first repeat's distance (continuation 14, settled point 2): the touch's first
        // click is a click for good, and the step before this one may be where the button went down.
        if(same && clicks_ && repeated_ && !held_ && g==Gap::Later && atFirstRepeat(t-last_,timing_)){g=Gap::Repeat;steps_=1;menu_.keepFirstClick();}
        if(size>OneStep*step_+1e-9) {
            // More than one step: a key only as steps of the touch iOS is repeating, delivered together, or as the second
            // of two equal changes that teach a step coarser than one and a half sixteenths (learnCoarse).
            if(!(same && g==Gap::Repeat)) {
                if(!learnCoarse(size,atEnd)) {
                    say("volume: a change of "+number(size)+" to "+number(volume)+", more than one step ("+number(step_)+"), is no key");
                    update();return false;
                }
            } else {
                say(std::string("volume: ")+name(key)+", "+std::to_string(std::lround(size/step_))+" steps delivered together, "+std::to_string(ms(t-lastStep_))
                    +" ms after the last (to "+number(volume)+", at "+seconds(t)+" s)");
                lastStep_=t;lastSize_=0;
                if(clicks_){repeated_=true;last_=t;click(std::lround(size/step_),t);update();return true;}
                repeat(t,true);update();return true; // More steps than one: iOS's cadence, the button is held.
            }
        }
        coarse_=0;
        learn(size,atEnd);
        say(std::string("volume: step ")+name(key)+", "+(haveStep_?std::to_string(ms(t-lastStep_))+" ms after the last":std::string("the first since the volume was read"))
            +" (to "+number(volume)+", at "+seconds(t)+" s)");
        lastStep_=t;haveStep_=true;
        if(same) {
            if(g==Gap::Repeat) {
                if(clicks_){repeated_=true;last_=t;click(1,t);update();return true;}
                repeat(t,atEnd);update();return true;
            }
            if(g==Gap::Sooner)say(std::string("volume: ")+name(key)+" again "+std::to_string(ms(t-last_))+" ms after the step before, sooner than iOS repeats: a click");
        }
        end(t);
        active_=true;key_=key;start_=last_=t;repeated_=false;held_=false;maybe_=false;steps_=0;
        // Continuation 12, settled point 6: a touch that begins on the brightness page is told step by step, as clicks.
        clicks_=menu_.view().page==Page::Brightness && !menu_.suspended();
        if(clicks_){taken_=false;click(1,t);update();return true;}
        // A touch the menu did not take (another way works it, or it cannot be shown) acts in nothing, restarts no five
        // seconds and logs no press (REVIEW-c9 point 7, the reader's Q6); the menu's own line says why.
        taken_=menu_.begin(Way::Volume,key,t);
        update();return true;
    }
    // The menu's timer: a touch whose repeat window (and the delivery margin) passed ends, told a press if it was not
    // repeated; a repeated touch acts HoldSeconds after its first step, once its third step came. Two steps that may be a press
    // and a new touch (MAYBE_) are that when no next repeat came. The menu's own holds and five seconds run from it.
    // A step decides by its own time, never by when it arrived.
    void tick(double t) {
        if(active_ && !clicks_ && repeated_ && !held_ && !maybe_ && t-start_>=HoldSeconds-1e-9)hold(t);
        if(active_ && maybe_ && t-last_>timing_.nextLatest+DeliveryMargin+1e-9)firstWasAPress(t);
        // Clicks on the brightness page wait for the first repeat's window each time (continuation 14, settled point 2).
        if(active_ && t-last_>(repeated_ && !(clicks_ && !held_)?timing_.nextLatest:timing_.firstLatest)+DeliveryMargin+1e-9)end(t);
        menu_.tick(t);
        // The page the menu is on decides how much room a hold needs, so the notice follows it.
        if(known_)update();
    }
    Notice notice() const {return notice_;}
    double volume() const {return volume_;}
    // The step a change is judged against: UnlearnedStep until the phone's own is learned (or, for now, a coarse one).
    double step() const {return step_;}
    bool stepLearned() const {return learned_;}
    // The step was taken from two equal changes larger than one and a half sixteenths, until a smaller one shows (point 8).
    bool stepProvisional() const {return provisional_;}
    bool paused() const {return paused_;}
    const RepeatTiming& timing() const {return timing_;}
private:
    Menu& menu_;
    Log log_;
    RepeatTiming timing_;
    bool known_=false,haveStep_=false,active_=false,repeated_=false,held_=false,paused_=false,learned_=false,taken_=false,provisional_=false,clicks_=false,maybe_=false;
    bool seen_=false,endSeen_=false,firstDropped_=false,room_=false,kept_=false,unkept_=false,unkeptShown_=false,unkeptMoved_=false; // ROOM: the bar was seen at full volume since the menu opened, and there was not room enough since.
    double volume_=0,step_=UnlearnedStep,lastSize_=0,coarse_=0,lastStep_=0,startedAt_=0,repeatAfter_=-1,start_=0,last_=0,seenAt_=0;
    long steps_=0;
    Key key_=Key::Up,seenKey_=Key::Up;
    Notice notice_=Notice::None;
    static const char* name(Key k){return k==Key::Up?"up":"down";}
    static long ms(double s){return static_cast<long>(std::lround(s*1000));}
    static std::string number(double v){char b[16];std::snprintf(b,sizeof(b),"%.4f",v);return b;}
    static std::string seconds(double v){char b[32];std::snprintf(b,sizeof(b),"%.3f",v);return b;}
    void say(const std::string& line){if(log_)log_(line);}
    // The last step seen while the session ran, and those that go on from it across its end.
    void saw(Key key,double t){if(seen_ && t<seenAt_)return;seen_=true;seenKey_=key;seenAt_=t;}
    // Two one-step changes in a row of the same size, neither ending at the very top or bottom (iOS may cut a step short
    // there), teach the phone's step; a provisional coarse step (learnCoarse) gives way to it.
    void learn(double size,bool atEnd) {
        if(learned_)return;
        // From a kept value between two of the phone's steps a press may move only the rest of one: that teaches nothing.
        if(kept_ && size<FinestStep){lastSize_=0;return;}
        if(atEnd){lastSize_=0;return;}
        // A step taken for now (learnCoarse) is replaced only by a finer one: more changes of its own size may be more
        // two-step deliveries, so they confirm nothing (continuation 12, settled point 8).
        if(provisional_ && size>=step_-SameStep){lastSize_=0;return;}
        if(lastSize_>0 && std::fabs(size-lastSize_)<SameStep) {
            const bool finer=provisional_ && size<step_-SameStep,known=!provisional_ && std::fabs(size-step_)<SameStep && step_!=UnlearnedStep;
            step_=size;learned_=true;provisional_=false;if(known)return; // As before the volume was read again.
            say("volume: the phone's step is "+number(size)+(finer?", smaller than the one taken for now from two larger changes":""));
            return;
        }
        lastSize_=size;
    }
    // Before a step is learned, a change larger than one step of the unlearned sixteenth, outside a touch iOS is repeating:
    // the second of two in a row of the same size, neither ending at the very top or bottom, teaches its size as the
    // phone's step (true: the change is then judged as one step); the first, or one of another size, is no key.
    bool learnCoarse(double size,bool atEnd) {
        if(learned_ || provisional_ || atEnd){coarse_=0;return false;}
        if(coarse_>0 && std::fabs(size-coarse_)<SameStep) {
            step_=size;provisional_=true;coarse_=0;lastSize_=0;
            say("volume: the phone's step is "+number(size)+" for now, from two equal changes larger than one and a half sixteenths; two equal smaller ones"
                " in a row will show the phone's own (two steps delivered together look like this)");
            return true;
        }
        coarse_=size;return false;
    }
    // N steps of the touch that began on the brightness page (continuation 13, settled points 2 and 3; continuation 14, points
    // 1 and 2). The first two steps of what may be a held button are clicks; the third is the hold, in both directions: those
    // two clicks are taken back (Menu::takeClicksBack), then the menu's own hold: down goes back one level, up does nothing
    // there. The touch's further steps do nothing, and its end is the release, as on the other pages.
    void click(long n,double t) {
        for(long i=0;i<n && !held_;++i) {
            ++steps_;
            if(steps_>=3) {
                held_=true;
                say(std::string("volume: the third step of one touch of ")+name(key_)+" on the brightness page, iOS repeating it: a hold, its clicks taken back");
                menu_.takeClicksBack(t);
                taken_=menu_.begin(Way::Volume,key_,t);
                if(taken_)menu_.held(Way::Volume,key_,t);
                return;
            }
            say(std::string("volume: a click of ")+name(key_)+" on the brightness page (step "+std::to_string(steps_)+" of its touch)");
            menu_.clickBar(key_,t);
        }
    }
    // A step of the touch that is iOS's repeat. SURE: the step after it will tell nothing (it came with others, or it reached
    // an end of the range). Without it the touch's second step, at the first repeat's distance, may be a new touch's first
    // (settled point 3 of continuation 16), where iOS's next repeat and its first can be told apart (not under the stand-in).
    void repeat(double t,bool sure) {
        const bool first=!repeated_;
        if(first){repeated_=true;repeatAfter_=t-start_;}
        maybe_=first && !sure && timing_.firstEarliest>timing_.nextLatest && atFirstRepeat(repeatAfter_,timing_);
        last_=t;
        if(maybe_)return;
        sayRepeated();
        if(!held_ && t-start_>=HoldSeconds-1e-9)hold(t);
    }
    // The button is held: said once, with when its first repeat came.
    void sayRepeated() {
        if(repeatAfter_<0)return;
        if(taken_)say(std::string("volume: ")+name(key_)+" repeated "+std::to_string(ms(repeatAfter_))+" ms after its first step: a hold");
        repeatAfter_=-1;
    }
    // At T no third step came at iOS's cadence after two at the first repeat's distance: the first was a press, told now, and
    // the second begins a touch of its own, from its own time.
    void firstWasAPress(double t) {
        say(std::string("volume: ")+name(key_)+" twice "+std::to_string(ms(repeatAfter_))+" ms apart and no repeat "+std::to_string(ms(t-last_))+" ms after: the first was a press");
        tellPress(t);
        start_=last_;repeated_=false;maybe_=false;repeatAfter_=-1;
        taken_=!menu_.suspended() && menu_.begin(Way::Volume,key_,t); // A step from before the session ended never goes back.
    }
    void tellPress(double t){if(!taken_)return;say(std::string("volume: a press of ")+name(key_));menu_.pressed(Way::Volume,key_,t);}
    void hold(double t){held_=true;if(!taken_)return;say(std::string("volume: a hold of ")+name(key_));menu_.held(Way::Volume,key_,t);}
    // The touch ends: a step not repeated is a press; a repeated touch is a hold, which acts now if it has not yet (its repeats
    // stopped before HoldSeconds: the end of the range, or the other button).
    void end(double t) {
        if(!active_)return;
        active_=false;
        if(clicks_){clicks_=false;menu_.forgetClicks();if(held_ && taken_)menu_.end(Way::Volume,key_,t);return;} // Each step was told as it came.
        if(maybe_)firstWasAPress(t); // Ended by the other button before a third step could tell a hold.
        if(!repeated_){tellPress(t);return;}
        if(!taken_)return;
        sayRepeated();
        if(!held_)hold(t);
        menu_.end(Way::Volume,key_,t);
    }
    // A touch not yet told is dropped (the volume is read again, or the app is not active): neither a press nor a hold.
    void drop(const std::string& why) {
        if(!active_)return;
        active_=false;
        if(clicks_){clicks_=false;menu_.forgetClicks();if(held_ && taken_)menu_.cancel(Way::Volume,key_);return;} // Nothing of it waits to be told.
        if(!taken_)return;
        say(std::string("volume: a touch of ")+name(key_)+" not yet told is dropped ("+why+")");
        menu_.cancel(Way::Volume,key_);
    }
    // Where the mark will be once the touch now going on is told, if it is presses: as it is, or one further.
    bool brightnessNext() const {
        const bool one=active_ && taken_ && !clicks_ && !repeated_;
        return (menu_.view().marked==Entry::Brightness)!=one;
    }
    void update() {
        Notice n=Notice::None;
        // Told by the volume, so it goes with the press that made the room, not half a second later when that press is told.
        const Page page=menu_.view().page;
        if(page==Page::Closed)room_=false;
        if(page==Page::Brightness && known_ && volume_>1-1e-6)room_=true;
        if(page==Page::Main && 1-volume_>=std::min(RoomSteps*step_,1-2*step_)-1e-6 && brightnessNext())room_=false;
        // The volume cannot be kept: said until a menu that showed it closed.
        if(unkept_ && page!=Page::Closed && (notice_==Notice::NotKept || notice_==Notice::NotKeptMoved))unkeptShown_=true;
        if(unkept_ && unkeptShown_ && page==Page::Closed)unkept_=false;
        if(kept_)room_=false;
        else if(unkept_)n=unkeptMoved_?Notice::NotKeptMoved:Notice::NotKept;
        else if(known_) {
            // Room for two steps, the least a hold is seen with, of the step the code judges by. On the brightness page a
            // hold is its third step, so a hold of down needs three (continuation 13, settled point 2) and has a notice of its
            // own; nothing is said of a hold of up there, which does nothing on the bar (continuation 14, settled point 6). A
            // press that is not seen is said there too, at both ends (continuation 15, settled point 1).
            const double up=1.0-volume_,down=volume_,hold=2*step_-1e-6;
            if(menu_.view().page==Page::Brightness)n=up<1e-6?Notice::BarUpNotSeen:down<1e-6?Notice::BarDownNotSeen:down<3*step_-1e-6?Notice::BarHoldNotSeen:Notice::None;
            else if(page==Page::Main && room_)n=Notice::MakeRoom;
            else if(up<1e-6)n=Notice::UpNotSeen;
            else if(up<hold)n=Notice::UpHoldNotSeen;
            else if(down<1e-6)n=Notice::DownNotSeen;
            else if(down<hold)n=Notice::DownHoldNotSeen;
        }
        if(n==notice_)return;
        notice_=n;
        switch(n) {
            case Notice::None:say("volume: both buttons are seen, a press and a hold");break;
            case Notice::NotKept:say("volume: that the volume cannot be kept is said");break;
            case Notice::NotKeptMoved:say("volume: that the volume cannot be kept and may have changed is said");break;
            case Notice::UpNotSeen:say("volume: up is not seen at the top of the volume");break;
            case Notice::UpHoldNotSeen:say("volume: a hold of up is not seen near the top of the volume, only a press");break;
            case Notice::DownNotSeen:say("volume: down is not seen at the bottom of the volume");break;
            case Notice::DownHoldNotSeen:say("volume: a hold of down is not seen near the bottom of the volume, only a press");break;
            case Notice::BarHoldNotSeen:say("volume: a hold of down is not seen this near the bottom of the volume on the brightness page, so it cannot go back");break;
            case Notice::BarUpNotSeen:say("volume: up is not seen at the top of the volume, on the brightness page");break;
            case Notice::MakeRoom:say("volume: too little room below the top to open the brightness page and raise it; presses of down make it");break;
            case Notice::BarDownNotSeen:say("volume: down is not seen at the bottom of the volume, on the brightness page, so a hold cannot go back");break;
        }
        menu_.setNotice(n);
    }
};
}
