// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include "EyeLayout.hpp"
// iStereoVR's on-screen menu (row 762i, continuation 7), apart from UIKit so the host's tests and the rig drive the code
// the app runs. Daniel, 2026-12-19: "how to recenter - time to introduce a OSD menu that the user access using the
// volume buttons. Why a menu? because we also need to control brightness (the flatheadset function stays as is). We
// also must allow the user to do that with some combination from controllers keys."; "the buttons - outter button
// (volume +) is the one that opens the menu, second function is menu up, when holded for some time is select (open a sub
// menu, or recenter). Volume own also bring the menu, but once open holding it for some time closes (also as any osd
// after some 5 sec it also goes away), when in sub menus this goes back one level."; "in VR mode, inside the brightness
// sub menu, a bar is shown and clicks adjust it"; "by clicks I mean single presses on volume plus and volume down".
// The two keys are the design's volume up and volume down. On the iPhone three ways press them (continuation 8): the
// volume buttons as iOS lets an app see them, through the changes of the output volume it observes (VolumeKeys.hpp: the
// phone's volume changes with each press, iOS's rule, and a key at the end of the range is not seen, which the menu says);
// a game controller connected to the phone (Controller below); and the controller connected to the computer, whose keys
// come on the pose channel (MENU_KEY, MessageKeys below). See ios/README.md.
// Round 9 (settled point 6 of continuation 9): each way has its own key state, and the way whose key went down first
// works the menu until its keys are up; a key of another way meanwhile is not taken, and the log says so.
namespace flatheadset::osd {
enum class Key { Up, Down };
enum class Page { Closed, Main, Brightness };
enum class Entry { Recenter, Brightness };
enum class Way { Volume, Controller, Computer };
inline constexpr std::array<Entry,2> Entries{Entry::Recenter,Entry::Brightness};
inline const char* wayName(Way w){return w==Way::Volume?"the volume buttons":w==Way::Controller?"the phone's game controller":"the computer's controller";}
// Seconds on one steady clock, the menu's (the app's timer and the computer's keys as they arrive).
inline double steadySeconds(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
// A key held this long is a hold (it acts at that moment, while still held); released sooner it is a press. Apple's own
// long press: UILongPressGestureRecognizer's minimumPressDuration, "The default duration is 0.5 seconds" (our choice to
// take it; the Android lane's figure, when it has one, is taken the same on both phones).
inline constexpr double HoldSeconds=0.5;
// Open with no key for this long, the menu closes by itself ("as any osd after some 5 sec it also goes away").
inline constexpr double CloseSeconds=5.0;
// One press moves the brightness a tenth, on a grid of tenths from the floor to 1 (UIScreen's brightness; our choice).
inline constexpr double BrightnessStep=0.1;
// The lowest brightness the menu sets: 1 %, the same on both phones (row 762i, continuation 10, REVIEW-c9 point 6). The
// Android arm holds its window's brightness from .01 to 1 (HeadsetActivity.kt setBrightness, ViewerMenu.java; its code
// gives no reason); the iPhone's UIScreen takes 0.0, "the minimum brightness", and stops at 1 % so that one rule holds
// on both phones.
inline constexpr double BrightnessFloor=0.01;
// What the volume buttons cannot press now (VolumeKeys.hpp), said truthfully (round 9, settled point 3): at the top of the
// volume, volume up is not seen at all (iOS does not move the volume, so the app sees nothing); near the top, less than
// two steps below it, a press of volume up is seen and a hold is not (a hold is seen only through its second step, which
// cannot come), so a hold acts as a press there. The same at the bottom with volume down. The open menu says so in both
// eyes, and the band does when it speaks, with what to do: press the other button until the line goes (twice from the
// end, once from one step short; the line's words change after the first).
// The brightness page (continuation 14, settled point 6) has one notice of its own, BARHOLDNOTSEEN: the volume is too low for
// a hold of volume down to go back; a controller's hold still does (hold() below), and the menu closes by itself. Nothing is
// said of a hold of volume up there: it does nothing on the bar. Continuation 15, settled point 1: a press that is not seen is
// said there as well. BARUPNOTSEEN, at the top, where the hold that opens the page usually leaves the volume, with what makes
// room: a hold of down, back to the main page. How much room that made depends on how long the button was held, so no number of
// presses after it is right for every hold (continuation 17, settled point 6: four presses, round 16's words, are too few after a
// short hold, and after a long one find the bottom before the fourth: the mark stays on Recenter, or the last two read as a hold
// and close the menu, or, unseen, they do not keep it open). So the main page then says itself, as MAKEROOM, that there is too
// little room, until a press of down made it and left the mark on Brightness (VolumeKeys.hpp, RoomSteps);
// BARDOWNNOTSEEN, at the bottom, where neither a press nor a hold of volume down is seen, and volume up makes room.
// NOTKEPT (continuation 19): the app cannot set the phone's volume back; said once, then the others stand. NOTKEPTMOVED
// (continuation 20): the same, and the app had moved the volume and his own is not seen to be back.
enum class Notice { None, UpNotSeen, UpHoldNotSeen, DownNotSeen, DownHoldNotSeen, BarHoldNotSeen, BarUpNotSeen, BarDownNotSeen, MakeRoom, NotKept, NotKeptMoved };
// What the menu shows, the same in both eyes: the page, the entry marked on the main page, the brightness on its page,
// and the notice under it. REFUSED (row 762i, continuation 13, settled point 1, as the Android arm's ViewerMenu keeps its
// failure): Recenter was chosen while head tracking was not active; the main page stays with Recenter marked, and the
// band's own first line for that state (LINE, the screen's code for it: a pose::StatusText) stands under Recenter until
// the next key acts or the menu closes. Only on the main page.
struct View { Page page=Page::Closed; Entry marked=Entry::Recenter; double brightness=0; Notice notice=Notice::None; bool refused=false; unsigned line=0; };
inline bool operator==(const View& a,const View& b){return a.page==b.page && a.marked==b.marked && a.brightness==b.brightness && a.notice==b.notice && a.refused==b.refused && a.line==b.line;}
// The volume's line in the band (continuation 15, settled point 7: one sentence once): left out while the open menu shows the
// same notice in its own strip; said with the menu closed, and with it open when it shows none.
inline bool bandSaysVolume(const View& v){return v.page==Page::Closed || v.notice==Notice::None;}
// What the pose channel answers when Recenter is chosen (continuation 12, settled point 1). REQUESTED: the request goes.
// Otherwise head tracking is not active: LINE is the band's own first line for its state (the screen's code for it) and
// STATE says that state and why for the log (PoseBand::recenter).
struct Recenter { bool requested=true; unsigned line=0; std::string state; };
// What the menu does: draws itself, recenters, reads and sets the screen's brightness, says each act for the log, and
// (continuation 12, settled point 2) goes back as the Go back button does, once the session ended.
struct Screen {
    virtual ~Screen()=default;
    virtual void show(const View& view)=0;
    virtual Recenter recenter()=0;
    virtual double brightness()=0;
    virtual void setBrightness(double value)=0;
    virtual void log(const std::string& line)=0;
    virtual void goBack()=0;
};
inline const char* pageName(Page p){return p==Page::Closed?"closed":p==Page::Main?"main":"brightness";}
inline const char* entryName(Entry e){return e==Entry::Recenter?"recenter":"brightness";}
inline const char* noticeName(Notice n) {
    switch(n) {
        case Notice::UpNotSeen:return "volume up not seen";
        case Notice::UpHoldNotSeen:return "a hold of volume up not seen";
        case Notice::DownNotSeen:return "volume down not seen";
        case Notice::DownHoldNotSeen:return "a hold of volume down not seen";
        case Notice::BarHoldNotSeen:return "a hold of volume down not seen on the brightness page";
        case Notice::BarUpNotSeen:return "volume up not seen on the brightness page";
        case Notice::BarDownNotSeen:return "volume down not seen on the brightness page";
        case Notice::NotKept:return "the volume cannot be kept";
        case Notice::NotKeptMoved:return "the volume cannot be kept and may have changed";
        case Notice::MakeRoom:return "too little room to raise the brightness";
        case Notice::None:break;
    }
    return "none";
}
inline std::string describe(const View& v) {
    std::string s=pageName(v.page);
    if(v.page==Page::Main)s+=std::string(", ")+entryName(v.marked)+" marked";
    if(v.page==Page::Brightness)s+=", "+std::to_string(static_cast<int>(std::lround(v.brightness*100)))+"%";
    if(v.page!=Page::Closed && v.notice!=Notice::None)s+=std::string(", notice: ")+noticeName(v.notice);
    if(v.refused)s+=", refused: line "+std::to_string(v.line)+" under recenter";
    return s;
}
// The menu. Times are seconds on one steady clock. Either key opens the closed menu, by a press or a hold, and does nothing
// else with that touch. On the main page: up moves the mark up, down moves it down (both go round); a hold of up chooses
// the marked entry (recenter: the request goes and the menu closes, or, head tracking not being active, the menu stays and
// says so under Recenter; brightness: its page); a hold of down closes. On the brightness page: up raises it a step, down lowers it a
// step, a hold of down goes back to the main page, a hold of up does nothing. Five seconds with no key, open, closes it.
// Keys come as down and up (a controller, the computer's MENU_KEY), and the menu tells a press from a hold; or, from a
// source that can tell them apart only itself (the volume buttons: VolumeKeys.hpp), as a touch that begins and is then
// told a press or a hold. Each way has its own key state; the way whose key went down first works the menu until its keys
// are up (round 9, settled point 6).
// One rule on both phones (round 10, REVIEW-c9 point 6, as the Android arm's ViewerMenu and ViewerInputs at bc6a6b6):
// a cancelled key makes no action and leaves the menu where it is, its five seconds as they were before the key went
// down; a second key of the same way while one is down is not taken; the brightness floor is BrightnessFloor. And
// (point 5) a key that stays down does not keep the menu up: once its hold acted, the five seconds run from the hold,
// and a release starts them again.
// Why the menu cannot be shown now (round 9, settled point 5), each while the screen shows no picture: a question holds
// the screen (lifted when it is answered); the picture stopped (Frames::close is final, so never lifted on that screen,
// whose session is ending); the session ended (continuation 12, settled point 2: a volume button then goes back). The
// menu is shown again only when none holds. Continuation 12, settled point 1: the link to the computer is not one: the
// menu opens and Brightness works whatever the pose state, while the screen shows a picture.
enum class Cause : unsigned { Question=1, Picture=2, Ended=8 };
// The screen's brightness read back within this of what the menu set is still the menu's (our choice, not measured: how
// exactly UIScreen gives back a value it was given is for the phone to show; the log has both values).
inline constexpr double BrightnessSame=0.01;
// How long after its last write the menu takes a value on the way to it for its own (continuation 16, settled point 2; ours, not
// measured: Apple's page does not say when a value that was set can be read back, nor whether the values between are read
// meanwhile). ON THE WAY: a value the screen had, or the menu wrote, since the last value read back, or one between two of them
// that follow each other; once a later one was read, the earlier ones no longer are. Such a read says nothing: the menu's own
// value stands, on the page too, and the person's own brightness stays the one given back. Any other value was set by someone
// else and is followed at once. After it every value that is not the menu's is someone else's. The log has how long the screen
// took for each write, so this figure can be set from the phone.
inline constexpr double BrightnessSettle=0.6;
// How long the log waits for a value to be read back before it says that it was not (ours: longer than the figure above, so a
// screen slower than it shows in the log).
inline constexpr double BrightnessMeasure=2;
class Menu {
public:
    void attach(Screen* screen){screen_=screen;known_=false;if(screen_)screen_->show(view_);}
    const View& view() const {return view_;}
    bool open() const {return view_.page!=Page::Closed;}
    // A way that tells its keys itself (the volume buttons): a touch of KEY begins at T. False: another way works the menu
    // now, or the menu cannot be shown, and the touch is not taken. Continuation 12, settled point 2: once the session
    // ended, the first volume touch goes back, as the Go back button does.
    bool begin(Way way,Key key,double t) {
        at(t);
        if(suspended()){endedKey(key);return false;}
        auto& k=state(way,key);
        if(k.down)return true;
        if(!claim(way,key))return false;
        k.down=true;k.told=true;k.held=false;k.since=t;k.before=last_;last_=t;
        return true;
    }
    // The touch told a press (it ends) or a hold (it goes on until end()). Only a touch that began and was taken acts: one
    // refused at begin(), or dropped by suspend(), does nothing.
    void pressed(Way way,Key key,double t) {
        at(t);
        if(suspended())return;
        auto& k=state(way,key);
        if(!k.down)return;
        k.down=false;k.held=false;last_=t;
        press(key,t);release(way);
    }
    void held(Way way,Key key,double t) {
        at(t);
        if(suspended())return;
        auto& k=state(way,key);
        if(!k.down || k.held)return;
        k.held=true;last_=t;hold(key,t);
    }
    // A held touch ends at T (the key is up): the five seconds start again from it, as a release does.
    void end(Way way,Key key,double t){auto& k=state(way,key);if(!k.down)return;k.down=false;k.held=false;last_=t;release(way);}
    // A key that went down and whose release will never come (its channel ended, its controller left): neither a press
    // nor a hold, the menu where it is, and the five seconds as they were before the key went down (a key that already
    // held keeps the hold's).
    void cancel(Way way,Key key) {
        auto& k=state(way,key);
        if(!k.down)return;
        if(!k.held)last_=k.before;
        k.down=false;k.held=false;release(way);
    }
    // What the volume buttons cannot press now; shown under the open menu, and by the band when it speaks.
    void setNotice(Notice notice){if(view_.notice==notice)return;view_.notice=notice;if(screen_)screen_->show(view_);}
    // Round 8, R7-1: the brightness the menu sets is the session's. The person's own value is kept at the menu's first
    // change and set back here: when the tracked session ends, when its screen goes and when the app is left (WHY, for the
    // log). Apple: a brightness set "remain[s] in effect until the person locks their device, even if the person closes
    // your app" (UIScreen brightness), so nothing else gives it back.
    // Round 9, settled point 4: given back only while the screen still shows what the menu set. A value the person or the
    // phone (auto-brightness) set meanwhile stays, and the log says so; a value set meanwhile and then changed again by the
    // menu is the person's own from then on. Continuation 14, settled point 1: whose value it is comes from look(), so a read
    // that lags the menu's last write is not taken for someone else's.
    void giveBack(const std::string& why) {
        if(!own_)return;
        const double own=*own_,now=look(now_);
        for(const auto& w:sets_)measured(w,"not read back before the brightness was given back");
        sets_.clear();
        own_.reset();known_=moved_=false;base_.reset();ops_.clear();way_.clear();
        if(!screen_)return;
        if(!ours_) {
            screen_->log("menu: the brightness is left at "+percent(now)+", set since the menu's "+percent(set_)+" by the person or the phone"
                +(same(own,now)?std::string():"; "+percent(own)+" is not given back")+" ("+why+")");
            return;
        }
        ours_=false;screen_->setBrightness(own);screen_->log("menu: the brightness is given back to "+percent(own)+" ("+why+")");
    }
    // The person's own brightness while the menu's is in force.
    std::optional<double> ownBrightness() const {return own_;}
    // Round 8, R7-2: the menu cannot be shown now (the picture stopped, a question holds the screen, the screen ended:
    // CAUSE, and WHY for the log). An open menu closes, a key down is dropped, and keys do nothing until every cause is
    // lifted, so the menu never stays frozen over the screen.
    void suspend(Cause cause,const std::string& why) {
        const unsigned bit=static_cast<unsigned>(cause);
        if(causes_&bit)return;
        const bool was=suspended();causes_|=bit;
        keys_={};owner_.reset();forgetClicks();
        if(open()){set(Page::Closed);say("closed: "+why);}
        else if(screen_)screen_->log(std::string("menu: cannot be shown: ")+why+(was?" (also)":""));
    }
    void resume(Cause cause,double t) {
        const unsigned bit=static_cast<unsigned>(cause);
        if(!(causes_&bit))return;
        causes_&=~bit;
        if(suspended())return;
        last_=t;
        if(screen_)screen_->log("menu: can be shown again");
    }
    bool suspended() const {return causes_!=0;}
    // The session ended and its end screen stays: the first volume touch that begins now goes back (VolumeKeys.hpp decides
    // which touches begin now: continuation 13, settled point 4). False once it went back.
    bool waitsToGoBack() const {return (causes_&static_cast<unsigned>(Cause::Ended)) && !wentBack_;}
    // Keys that come as down and up (a controller, the computer's MENU_KEY): the menu times the hold.
    void keyDown(Way way,Key key,double t) {
        at(t);
        if(suspended())return;
        auto& k=state(way,key);
        if(k.down)return;
        if(!claim(way,key))return;
        k.down=true;k.told=false;k.since=t;k.held=false;k.before=last_;last_=t;
    }
    void keyUp(Way way,Key key,double t) {
        auto& k=state(way,key);
        if(!k.down)return;
        tick(t);
        k.down=false;last_=t;
        if(!k.held)press(key,t);
        k.held=false;release(way);
    }
    // Called often (the menu's timer): a key down for HoldSeconds is a hold; an open menu left alone closes. Only a key
    // that has not acted yet (not yet a press or a hold) keeps it open; a hold that acted counts as the last key, even
    // while it is still down (round 10, REVIEW-c9 point 5: "as any osd after some 5 sec it also goes away").
    void tick(double t) {
        at(t);
        for(const Way way:{Way::Controller,Way::Computer})for(const Key key:{Key::Up,Key::Down}) {
            auto& k=state(way,key);
            if(k.down && !k.told && !k.held && t-k.since>=HoldSeconds-1e-9){k.held=true;last_=t;hold(key,t);}
        }
        follow(t);
        if(open() && !waiting() && t-last_>=CloseSeconds-1e-9){set(Page::Closed);say("closed by itself after 5 s");}
    }
    // Continuation 15, settled point 6: while the brightness page is shown, its number and its bar follow the screen's
    // brightness as it is read at each poll, whoever moved it. A move is logged once, when a poll finds it standing still. On
    // the other pages it is read only until each of the menu's writes was read back, for that write's line in the log.
    void follow(double t) {
        const bool shown=view_.page==Page::Brightness;
        if(!screen_ || (!shown && sets_.empty()) || t<=followed_+1e-9)return;
        followed_=t;
        const double before=shown_,now=look(t);
        if(now==before)sayMoved();
        if(!shown || now==view_.brightness)return;
        view_.brightness=now;screen_->show(view_);
    }
    // The volume buttons on the brightness page (continuation 13, settled points 2 and 3; continuation 14, settled points 1
    // and 2). VolumeKeys tells each step there at once as a click, and learns only at a later step that the last two were
    // iOS's repeat of a held button. The hold then takes away its own two clicks and nothing else: the brightness becomes
    // what it would be had they never happened. So the menu keeps, while a volume touch goes on there, the brightness before
    // it (BASE) and what moved it since, in order (OPS): the touch's clicks, another way's clicks, a value set from outside.
    // One click of volume KEY. Not taken (another way works the menu now): kept as a click that moved nothing.
    void clickBar(Key key,double t) {
        const bool taken=begin(Way::Volume,key,t);
        if(suspended())return;
        if(!base_)base_=look(t);
        const auto before=ops_.size();
        if(taken){mine_=true;pressed(Way::Volume,key,t);mine_=false;}
        if(std::none_of(ops_.begin()+static_cast<std::ptrdiff_t>(before),ops_.end(),[](const Op& o){return o.mine;}))ops_.push_back({true,0,{}});
    }
    // The oldest click kept is a click for good: the button that is held now went down after it.
    void keepFirstClick() {
        if(!base_)return;
        const auto first=std::find_if(ops_.begin(),ops_.end(),[](const Op& o){return o.mine;});
        if(first==ops_.end())return;
        double v=*base_;
        for(auto o=ops_.begin();o!=first;++o)v=o->outside?*o->outside:next(v,o->step);
        base_=next(v,first->step);ops_.erase(ops_.begin(),first+1);
    }
    // The hold: the kept clicks are taken back.
    void takeClicksBack(double t) {
        if(!base_ || !screen_)return;
        look(t);
        double v=*base_;
        for(const auto& o:ops_)if(!o.mine)v=o.outside?*o.outside:next(v,o.step);
        forgetClicks();sayMoved();
        if(std::fabs(shown_-v)>1e-9)write(v,t);
        view_.brightness=v;screen_->show(view_);
        say("the bar back to "+percent(v)+", as if that hold's clicks had not been");
    }
    // The touch is over, or was dropped: its clicks stay.
    void forgetClicks(){base_.reset();ops_.clear();}
    // The way that works the menu now, if any.
    std::optional<Way> owner() const {return owner_;}
private:
    struct State { bool down=false,held=false,told=false; double since=0,before=0; };
    Screen* screen_=nullptr;
    View view_;
    std::array<std::array<State,2>,3> keys_{};
    std::optional<Way> owner_;
    double last_=0,now_=0; // NOW: the latest time told, for giveBack.
    // The screen's brightness as the menu knows it (look()): SHOWN, what the screen shows; OURS, the menu wrote it; SET, the
    // menu's last written value, at WROTEAT; WAY, the values the screen goes through to it, in order, from the last one read back
    // to SET (empty once SET was read back); MOVED, someone else moved it since and the log has not said so; OWN, the person's
    // own, given back at the end. SETS, each value written and not read back yet, for the log: AT, when; HAD, the screen may have
    // given it before; OTHERS, what was read since.
    double shown_=0,set_=0,wroteAt_=0,followed_=-1;
    bool known_=false,ours_=false,moved_=false,mine_=false;
    std::vector<double> way_;
    struct Set { double value,at; bool had; std::vector<double> others; };
    std::vector<Set> sets_;
    std::optional<double> own_;
    struct Op { bool mine; int step; std::optional<double> outside; };
    std::optional<double> base_;
    std::vector<Op> ops_;
    unsigned causes_=0;
    bool wentBack_=false;
    static std::size_t index(Key k){return k==Key::Up?0:1;}
    // Continuation 12, settled point 2: the session ended and the screen keeps its end text; the first touch of a volume
    // button goes back, as Go back does (once: the screen is leaving). Other causes do nothing. Only begin() reaches it,
    // which only the volume buttons call; the controllers' keys (keyDown) do nothing while the menu is suspended.
    void endedKey(Key key) {
        if(!(causes_&static_cast<unsigned>(Cause::Ended)) || wentBack_ || !screen_)return;
        wentBack_=true;
        screen_->log(std::string("menu: the session ended: volume ")+(key==Key::Up?"up":"down")+" goes back, as Go back does");
        screen_->goBack();
    }
    State& state(Way way,Key key){return keys_[static_cast<std::size_t>(way)][index(key)];}
    static std::string percent(double v){return std::to_string(static_cast<int>(std::lround(v*100)))+"%";}
    // A key of WAY goes down: taken when no other way works the menu, and no other key of WAY is down (round 10: the
    // Android arm's rule, ViewerInputs at bc6a6b6).
    bool claim(Way way,Key key) {
        const char* name=key==Key::Up?"up":"down";
        if(owner_ && *owner_!=way) {
            if(screen_)screen_->log(std::string("menu: a key of ")+wayName(way)+" ("+name+") is not taken: a key of "+wayName(*owner_)+" is down; that way"
                +" works the menu until its keys are up");
            return false;
        }
        if(owner_) {
            if(screen_)screen_->log(std::string("menu: a second key of ")+wayName(way)+" ("+name+") is not taken: its other key is down");
            return false;
        }
        owner_=way;return true;
    }
    // A key is down that has not acted yet: the menu waits for it.
    bool waiting() const {
        for(const auto& way:keys_)for(const auto& k:way)if(k.down && !k.held)return true;
        return false;
    }
    // WAY's keys are all up: no way works the menu.
    void release(Way way) {
        if(!owner_ || *owner_!=way)return;
        for(const auto& k:keys_[static_cast<std::size_t>(way)])if(k.down)return;
        owner_.reset();
    }
    void say(const std::string& what){if(screen_)screen_->log("menu: "+what+" ("+describe(view_)+")");}
    void set(Page page){view_.page=page;if(page!=Page::Main)view_.refused=false;if(screen_)screen_->show(view_);}
    void mark(int step) {
        const int n=static_cast<int>(Entries.size());
        const int at=static_cast<int>(std::find(Entries.begin(),Entries.end(),view_.marked)-Entries.begin());
        view_.marked=Entries[static_cast<std::size_t>(((at+step)%n+n)%n)];
        if(screen_)screen_->show(view_);
    }
    void at(double t){now_=std::max(now_,t);}
    static bool same(double a,double b){return std::fabs(a-b)<=BrightnessSame;}
    // READ is on the way to the menu's last value at T (BrightnessSettle); what lies before it no longer is.
    bool onTheWay(double read,double t) {
        if(t-wroteAt_>BrightnessSettle+1e-9){way_.clear();return false;}
        for(std::size_t i=0;i<way_.size();++i) {
            const bool here=same(read,way_[i]);
            if(!here && (i+1==way_.size() || same(read,way_[i+1]) || read<std::min(way_[i],way_[i+1]) || read>std::max(way_[i],way_[i+1])))continue;
            way_.erase(way_.begin(),way_.begin()+static_cast<std::ptrdiff_t>(i));
            if(way_.size()==1)way_.clear(); // The menu's last value itself: nothing older can come any more.
            return true;
        }
        return false;
    }
    // Each write's line in the log, once: how long until the screen first gave the value back, and what it gave before that.
    void measure(double read,double t) {
        const auto back=std::find_if(sets_.begin(),sets_.end(),[&](const Set& w){return same(w.value,read);});
        if(back!=sets_.end()) {
            for(auto w=sets_.begin();w!=back;++w)measured(*w,"never read back, a later one was read first");
            measured(*back,"read back after "+std::to_string(std::lround((t-back->at)*1000))+" ms"+(back->had?" (or later: the screen had that value shortly before too)":""));
            sets_.erase(sets_.begin(),back+1);
        }
        for(auto& w:sets_)if(w.others.empty() || !same(w.others.back(),read))w.others.push_back(read);
        while(!sets_.empty() && t-sets_.front().at>BrightnessMeasure+1e-9) {
            measured(sets_.front(),"not read back in "+std::to_string(std::lround(BrightnessMeasure*1000))+" ms");sets_.erase(sets_.begin());
        }
    }
    void measured(const Set& w,const std::string& what) {
        std::string line="menu: brightness set to "+percent(w.value)+": "+what;
        for(std::size_t i=0;i<w.others.size();++i)line+=(i?", ":"; read before that: ")+percent(w.others[i]);
        if(screen_)screen_->log(line);
    }
    // What the screen shows, read at T before any write of this call (continuation 14, settled point 1). The menu's own
    // value while the read gives it back, or gives one on the way to it (onTheWay); anything else was set by someone else, the
    // person or the phone: from then on that is the screen's, and the person's own, followed to the exact value (a slider's last
    // hundredth is not lost: continuation 15, settled point 6). A value of the menu's that is read only after such a move is
    // still the menu's, never the person's own (continuation 16, settled point 2).
    double look(double t) {
        if(!screen_)return view_.brightness;
        const double read=std::clamp(screen_->brightness(),0.0,1.0);
        if(!known_){known_=true;ours_=false;shown_=read;way_.clear();return read;}
        measure(read,t);
        const bool way=onTheWay(read,t);
        if(ours_ && (way || same(read,shown_)))return shown_;
        if(way){if(same(read,set_)){ours_=true;shown_=set_;}return shown_;}
        if(!ours_ && same(read,shown_)) {
            if(read!=shown_){shown_=read;if(own_)own_=read;if(base_)outside(read);}
            return shown_;
        }
        ours_=false;shown_=read;
        if(own_){own_=read;moved_=true;}
        if(base_)outside(read);
        return read;
    }
    // Set from outside during a volume touch there; a move that goes on is one, with its latest value.
    void outside(double value) {
        if(!ops_.empty() && ops_.back().outside)ops_.back().outside=value;
        else ops_.push_back({false,0,value});
    }
    void write(double value,double t) {
        if(way_.empty() || t-wroteAt_>BrightnessSettle+1e-9)way_={shown_};
        else if(!ours_)way_.push_back(shown_);
        way_.push_back(value);
        const bool had=std::any_of(way_.begin(),way_.end()-1,[&](double v){return same(v,value);});
        sets_.push_back({value,t,had,{}});
        known_=ours_=true;shown_=set_=value;wroteAt_=t;screen_->setBrightness(value);
    }
    // Round 10 (finding 12 of the second reading): the person or the phone (auto-brightness) moved it, said once.
    void sayMoved() {
        if(!moved_)return;
        moved_=false;
        screen_->log("menu: the brightness was moved to "+percent(shown_)+" outside the menu, by the person or the phone, since the menu's "+percent(set_)
            +"; "+percent(shown_)+" is now the brightness given back at the end");
    }
    // The next tenth above or below V (0.47 goes to 0.5 or 0.4), kept from BrightnessFloor to 1 (the floor's next step up is
    // 10%, as on the Android arm); STEP 0 moves nothing.
    static double next(double v,int step) {
        if(!step)return v;
        const double tenths=v/BrightnessStep;
        return std::clamp((step>0?std::floor(tenths+1e-9)+1:std::ceil(tenths-1e-9)-1)*BrightnessStep,BrightnessFloor,1.0);
    }
    // From the screen as it is (continuation 14, settled point 5): the bar's own value while nobody moved it since.
    void stepBrightness(int step,double t) {
        const double from=look(t);
        view_.brightness=next(from,step);
        if(base_)ops_.push_back({mine_,step,{}});
        if(screen_) {
            sayMoved();
            if(!own_)own_=from;
            write(view_.brightness,t);screen_->show(view_);
        }
        say(step>0?"brightness up":"brightness down");
    }
    void openMain(Key key) {
        view_.marked=Entry::Recenter;set(Page::Main);
        say(std::string("opened with ")+(key==Key::Up?"up":"down"));
    }
    // The next key that acts clears a refused recenter's reason and does what it does on that page (continuation 13, settled
    // point 1; the Android arm's action() clears its failure first). A hold leaves the main page (set() clears it) or asks
    // again.
    void press(Key key,double t) {
        view_.refused=false;
        switch(view_.page) {
            case Page::Closed:openMain(key);return;
            case Page::Main:mark(key==Key::Up?-1:1);say(key==Key::Up?"up":"down");return;
            case Page::Brightness:stepBrightness(key==Key::Up?1:-1,t);return;
        }
    }
    void hold(Key key,double t) {
        switch(view_.page) {
            case Page::Closed:openMain(key);return;
            case Page::Main:
                if(key==Key::Down){set(Page::Closed);say("closed with a hold of down");return;}
                if(view_.marked==Entry::Recenter) {
                    const Recenter answer=screen_?screen_->recenter():Recenter{};
                    if(answer.requested){set(Page::Closed);say("recenter chosen");return;}
                    // Continuation 13, settled point 1, as the Android arm (ViewerMenu.java 102-126 at e28c10d: the page is
                    // kept with its failure; ViewerMenuView draws the reason under Recenter): no recenter; the main page
                    // stays, Recenter marked, the band's own first line for the state under it in both eyes, and the menu's
                    // own five seconds close it. The log keeps this one line with the state.
                    view_.refused=true;view_.line=answer.line;set(Page::Main);
                    if(screen_)screen_->log("menu: recenter chosen, not requested: head tracking is not active ("+answer.state+"); the reason under Recenter, the menu stays");
                    return;
                }
                view_.brightness=screen_?look(t):0.5;set(Page::Brightness);say("brightness chosen");return;
            case Page::Brightness:
                if(key==Key::Down){set(Page::Main);say("back with a hold of down");}
                return;
        }
    }
};
// Where the menu's parts lie inside one eye's menu box (EyeElement::Menu, in that box's coordinates system), by the look approved on
// 2026-12-22: the mode's badge; the main page's two rows one under the other, or the brightness page's line over its bar of ten steps,
// lit from the left up to the brightness; at the foot what each volume button does (CUE, a drawing). Drawn the same in both eyes
// (inBothEyes moves the box by half the panel). The heights are shares of the box, ours.
// The notice, when there is one, is a strip of its own just under the box, above the band's usual place, as wide as the band
// (EyeLayout's PoseBand), so three of its lines hold the notices at 12 points or more (round 11, settled point 7), and four a sentence 1.4 times as long.
// Continuation 13: a refused recenter's reason lies inside the Recenter row, under its word (REFUSEDTITLE, REFUSED: three lines of 12
// points); that row is then the higher of the two.
// Continuation 14, settled point 9: the band is as high as its text (EyeLayout's bandInBothEyes), so a longer language's band
// may reach the menu; the menu then stands higher by as much, box and notice together, never over the panel's top. BOX is
// the menu's usual place, BANDTOP where the band begins now (the panel's height when it draws nothing).
inline constexpr double NoticeTop=1.028,NoticeHeight=0.326;
inline EyeRect menuAbove(const View& view,EyeRect box,double bandTop) {
    const double bottom=box.y+(view.notice==Notice::None?1.0:NoticeTop+NoticeHeight)*box.height;
    box.y-=std::clamp(bottom-bandTop,0.0,std::max(box.y,0.0));
    return box;
}
struct Labelled { EyeRect icon{},text{}; }; // A row's, a strip's: the symbol at its left and the text beside it.
struct Parts {
    EyeRect badge{},title{},track{},cue{},notice{},refusedTitle{},refused{};
    std::array<EyeRect,2> rows{};std::array<EyeRect,10> steps{},lit{};
    double unit=1; // One point on the iPhone 8 Plus, in the box's units.
    Labelled labelled(const EyeRect& row,double icon) const {
        const double side=icon*unit,pad=10*unit;
        return {{row.x+pad,row.y+(row.height-side)/2,side,side},{row.x+2*pad+side,row.y,row.width-3*pad-side,row.height}};
    }
};
inline Parts parts(const View& view,const EyeRect& box) {
    Parts p;const EyeRect menu=eyePlace(EyeElement::Menu),band=eyePlace(EyeElement::PoseBand);
    // The eye's width and left edge from the box (EyeLayout's Menu share of the eye), then the band's share of them.
    const double eye=box.width/menu.width,left=box.x-menu.x*eye,h=box.height,x=box.x+0.06*box.width,w=0.88*box.width;
    p.unit=eye/368;
    const auto across=[&](double top,double height){return EyeRect{x,box.y+top*h,w,height*h};};
    p.badge={box.x+0.28*box.width,box.y+0.04*h,0.44*box.width,0.11*h};
    const double first=view.refused?0.385:0.315;
    p.rows={across(0.175,first),across(0.205+first,0.63-first)};
    p.title=p.rows[0];p.cue=across(0.86,0.11);
    p.track={x,p.rows[1].y+0.2*p.rows[1].height,w,0.5*p.rows[1].height};
    const double gap=4*p.unit,step=(w-9*gap)/10;
    for(std::size_t i=0;i<p.steps.size();++i) {
        p.steps[i]=p.lit[i]={x+static_cast<double>(i)*(step+gap),p.track.y,step,p.track.height};
        p.lit[i].width*=std::clamp(10*view.brightness-static_cast<double>(i),0.0,1.0);
    }
    p.notice={left+band.x*eye,box.y+NoticeTop*h,band.width*eye,NoticeHeight*h};
    const auto& row=p.rows[0];const double word=0.32*row.height,between=3*p.unit;
    p.refusedTitle={x,row.y,w,word};
    p.refused={x,row.y+word+between,w,row.height-word-between};
    return p;
}
// A game controller as the two keys (the iPhone's way, see above): its Menu button held, with the directional pad's up or
// down, is the design's volume up or volume down; a press and a hold are told apart as for the buttons (our choice of
// combination: every extended gamepad has a Menu button, Apple's GCExtendedGamepad buttonMenu; Options is optional).
// STATE is read from one controller at a time (round 8, R7-7: the app follows the controller whose Menu button went down
// first, until that controller's keys are all up; another controller's buttons are not mixed in); a key is down while its
// combination is. A controller that leaves with a key down makes no press: cancel().
class Controller {
public:
    explicit Controller(Menu& menu):menu_(menu){}
    void state(bool menuButton,bool padUp,bool padDown,double t) {
        const bool up=menuButton && padUp,down=menuButton && padDown;
        if(up!=up_){up_=up;if(up)menu_.keyDown(Way::Controller,Key::Up,t);else menu_.keyUp(Way::Controller,Key::Up,t);}
        if(down!=down_){down_=down;if(down)menu_.keyDown(Way::Controller,Key::Down,t);else menu_.keyUp(Way::Controller,Key::Down,t);}
        menu_.tick(t);
    }
    void cancel() {
        if(up_)menu_.cancel(Way::Controller,Key::Up);
        if(down_)menu_.cancel(Way::Controller,Key::Down);
        up_=down_=false;
    }
private:
    Menu& menu_;
    bool up_=false,down_=false;
};
// The computer's menu keys (MENU_KEY on the pose channel, PoseMenuKeys.hpp): the pose worker hands each key over as it
// arrives, stamped then on the menu's clock (CLOCK), and the screen applies them on its menu timer at those times, so a
// press and a hold are timed from each message's arrival, not from the timer's next pass (round 9: what
// docs/pose-channel-menu-keys.md tells the computer's side). Two changes that arrive together are a press however long
// the key was down on the computer. A key whose channel ended while pressed is cancelled.
class MessageKeys {
public:
    using Clock=std::function<double()>;
    explicit MessageKeys(Clock clock=steadySeconds):clock_(std::move(clock)){}
    void push(Key key,bool pressed,bool cancelled) {
        const double at=clock_?clock_():0;
        std::lock_guard<std::mutex> lock(mutex_);queue_.push_back({key,pressed,cancelled,at});
    }
    void apply(Menu& menu,double t) {
        std::deque<Item> items;{std::lock_guard<std::mutex> lock(mutex_);items.swap(queue_);}
        for(const auto& i:items) {
            const double at=std::min(i.at,t);
            if(i.cancelled)menu.cancel(Way::Computer,i.key);else if(i.pressed)menu.keyDown(Way::Computer,i.key,at);else menu.keyUp(Way::Computer,i.key,at);
        }
        menu.tick(t);
    }
private:
    struct Item { Key key; bool pressed,cancelled; double at; };
    Clock clock_;
    std::mutex mutex_;
    std::deque<Item> queue_;
};
}
