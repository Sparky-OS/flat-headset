// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include "EyeLayout.hpp"
// iStereoVR's on-screen menu (row 762i, continuation 7), apart from UIKit so the host's tests and the rig drive the code
// the app runs. Daniel, 2026-12-19: "how to recenter - time to introduce a OSD menu that the user access using the
// volume buttons. Why a menu? because we also need to control brightness (the flatheadset function stays as is). We
// also must allow the user to do that with some combination from controllers keys."; "the buttons - outter button
// (volume +) is the one that opens the menu, second function is menu up, when holded for some time is select (open a sub
// menu, or recenter). Volume own also bring the menu, but once open holding it for some time closes (also as any osd
// after some 5 sec it also goes away), when in sub menus this goes back one level."; "in VR mode, inside the brightness
// sub menu, a bar is shown and clicks adjust it"; "by clicks I mean single presses on volume plus and volume down".
// The two keys are the design's volume up and volume down. Which hardware presses them is the screen's: an iPhone app has
// no supported way to take the volume buttons without changing the phone's volume (Apple's AVAudioSession outputVolume:
// "Only the user can directly set the system volume"; AVCaptureEventInteraction: "You can only use this API for capture
// use cases"), so on the iPhone the keys come from a game controller (Controller below); see ios/README.md.
namespace flatheadset::osd {
enum class Key { Up, Down };
enum class Page { Closed, Main, Brightness };
enum class Entry { Recenter, Brightness };
inline constexpr std::array<Entry,2> Entries{Entry::Recenter,Entry::Brightness};
// A key held this long is a hold (it acts at that moment, while still held); released sooner it is a press. Apple's own
// long press: UILongPressGestureRecognizer's minimumPressDuration, "The default duration is 0.5 seconds" (our choice to
// take it; the Android lane's figure, when it has one, is taken the same on both phones).
inline constexpr double HoldSeconds=0.5;
// Open with no key for this long, the menu closes by itself ("as any osd after some 5 sec it also goes away").
inline constexpr double CloseSeconds=5.0;
// One press moves the brightness a tenth, on a grid of tenths from 0 to 1 (UIScreen's brightness; our choice).
inline constexpr double BrightnessStep=0.1;
// What the menu shows, the same in both eyes: the page, the entry marked on the main page, the brightness on its page.
struct View { Page page=Page::Closed; Entry marked=Entry::Recenter; double brightness=0; };
inline bool operator==(const View& a,const View& b){return a.page==b.page && a.marked==b.marked && a.brightness==b.brightness;}
// What the menu does: draws itself, recenters, reads and sets the screen's brightness, and says each act for the log.
struct Screen {
    virtual ~Screen()=default;
    virtual void show(const View& view)=0;
    virtual void recenter()=0;
    virtual double brightness()=0;
    virtual void setBrightness(double value)=0;
    virtual void log(const std::string& line)=0;
};
inline const char* pageName(Page p){return p==Page::Closed?"closed":p==Page::Main?"main":"brightness";}
inline const char* entryName(Entry e){return e==Entry::Recenter?"recenter":"brightness";}
inline std::string describe(const View& v) {
    std::string s=pageName(v.page);
    if(v.page==Page::Main)s+=std::string(", ")+entryName(v.marked)+" marked";
    if(v.page==Page::Brightness)s+=", "+std::to_string(static_cast<int>(std::lround(v.brightness*100)))+"%";
    return s;
}
// The menu. Times are seconds on one steady clock. Either key opens the closed menu, by a press or a hold, and does nothing
// else with that touch. On the main page: up moves the mark up, down moves it down (both go round); a hold of up chooses
// the marked entry (recenter: the request goes and the menu closes; brightness: its page); a hold of down closes. On the
// brightness page: up raises it a step, down lowers it a step, a hold of down goes back to the main page, a hold of up does
// nothing. Five seconds with no key, open, closes it.
class Menu {
public:
    void attach(Screen* screen){screen_=screen;if(screen_)screen_->show(view_);}
    const View& view() const {return view_;}
    bool open() const {return view_.page!=Page::Closed;}
    void keyDown(Key key,double t) {
        auto& k=keys_[index(key)];
        if(k.down)return;
        k.down=true;k.since=t;k.held=false;last_=t;
    }
    void keyUp(Key key,double t) {
        auto& k=keys_[index(key)];
        if(!k.down)return;
        tick(t);
        k.down=false;last_=t;
        if(!k.held)press(key,t);
    }
    // Called often (each drawn frame): a key down for HoldSeconds is a hold; an open menu left alone closes.
    void tick(double t) {
        for(const Key key:{Key::Up,Key::Down}) {
            auto& k=keys_[index(key)];
            if(k.down && !k.held && t-k.since>=HoldSeconds-1e-9){k.held=true;last_=t;hold(key,t);}
        }
        if(open() && !keys_[0].down && !keys_[1].down && t-last_>=CloseSeconds-1e-9){set(Page::Closed);say("closed by itself after 5 s");}
    }
private:
    struct State { bool down=false,held=false; double since=0; };
    Screen* screen_=nullptr;
    View view_;
    std::array<State,2> keys_{};
    double last_=0;
    static std::size_t index(Key k){return k==Key::Up?0:1;}
    void say(const std::string& what){if(screen_)screen_->log("menu: "+what+" ("+describe(view_)+")");}
    void set(Page page){view_.page=page;if(screen_)screen_->show(view_);}
    void mark(int step) {
        const int n=static_cast<int>(Entries.size());
        const int at=static_cast<int>(std::find(Entries.begin(),Entries.end(),view_.marked)-Entries.begin());
        view_.marked=Entries[static_cast<std::size_t>(((at+step)%n+n)%n)];
        if(screen_)screen_->show(view_);
    }
    // To the next tenth above or below (0.47 goes to 0.5 or 0.4), kept from 0 to 1.
    void stepBrightness(int step) {
        const double tenths=view_.brightness/BrightnessStep;
        const double next=step>0?std::floor(tenths+1e-9)+1:std::ceil(tenths-1e-9)-1;
        view_.brightness=std::clamp(next*BrightnessStep,0.0,1.0);
        if(screen_){screen_->setBrightness(view_.brightness);screen_->show(view_);}
        say(step>0?"brightness up":"brightness down");
    }
    void openMain(Key key) {
        view_.marked=Entry::Recenter;set(Page::Main);
        say(std::string("opened with ")+(key==Key::Up?"up":"down"));
    }
    void press(Key key,double) {
        switch(view_.page) {
            case Page::Closed:openMain(key);return;
            case Page::Main:mark(key==Key::Up?-1:1);say(key==Key::Up?"up":"down");return;
            case Page::Brightness:stepBrightness(key==Key::Up?1:-1);return;
        }
    }
    void hold(Key key,double) {
        switch(view_.page) {
            case Page::Closed:openMain(key);return;
            case Page::Main:
                if(key==Key::Down){set(Page::Closed);say("closed with a hold of down");return;}
                if(view_.marked==Entry::Recenter){set(Page::Closed);say("recenter chosen");if(screen_)screen_->recenter();return;}
                view_.brightness=screen_?std::clamp(screen_->brightness(),0.0,1.0):0.5;set(Page::Brightness);say("brightness chosen");return;
            case Page::Brightness:
                if(key==Key::Down){set(Page::Main);say("back with a hold of down");}
                return;
        }
    }
};
// Where the menu's parts lie inside one eye's menu box (EyeElement::Menu, in that box's coordinates system): the main
// page's two rows one under the other; the brightness page's line over its bar, the bar filled from the left to the
// brightness. Drawn the same in both eyes (inBothEyes moves the box by half the panel).
struct Parts { std::array<EyeRect,2> rows{}; EyeRect title{},track{},fill{}; };
inline Parts parts(const View& view,const EyeRect& box) {
    Parts p;
    const double padX=0.06*box.width,padY=0.07*box.height,x=box.x+padX,w=box.width-2*padX,rowH=(box.height-3*padY)/2;
    for(std::size_t i=0;i<2;++i)p.rows[i]={x,box.y+padY+static_cast<double>(i)*(rowH+padY),w,rowH};
    p.title=p.rows[0];
    p.track={x,p.rows[1].y+0.25*rowH,w,0.5*rowH};
    p.fill={p.track.x,p.track.y,p.track.width*std::clamp(view.brightness,0.0,1.0),p.track.height};
    return p;
}
// A game controller as the two keys (the iPhone's way, see above): its Menu button held, with the directional pad's up or
// down, is the design's volume up or volume down; a press and a hold are told apart as for the buttons (our choice of
// combination: every extended gamepad has a Menu button, Apple's GCExtendedGamepad buttonMenu; Options is optional).
// STATE is read from every connected controller each drawn frame; a key is down while its combination is.
class Controller {
public:
    explicit Controller(Menu& menu):menu_(menu){}
    void state(bool menuButton,bool padUp,bool padDown,double t) {
        const bool up=menuButton && padUp,down=menuButton && padDown;
        if(up!=up_){up_=up;if(up)menu_.keyDown(Key::Up,t);else menu_.keyUp(Key::Up,t);}
        if(down!=down_){down_=down;if(down)menu_.keyDown(Key::Down,t);else menu_.keyUp(Key::Down,t);}
        menu_.tick(t);
    }
private:
    Menu& menu_;
    bool up_=false,down_=false;
};
}
