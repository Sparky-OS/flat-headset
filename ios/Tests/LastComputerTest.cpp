// SPDX-License-Identifier: GPL-3.0-or-later
// The computer last linked, linked again without a tap (Sources/LastComputer.hpp; row 762i, continuation 16, settled point 1).
// SCREEN stands in for the Computers screen (Sources/Computers.mm), its calls of Relink in the same order; SETTINGS for the
// app's settings, which outlive the app. A computer found, a link, its trust and the time are the test's. Not covered here:
// Bonjour, TLS, the Keychain and UIKit, which need a phone.
#include "../Sources/LastComputer.hpp"
#include <cstdio>
#include <set>
#include <string>
#include <vector>
using namespace flatheadset;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());if(!ok)++failures;}
struct Settings : LastComputerStore {
    LastComputer kept;
    LastComputer load() override {return kept;}
    void save(const LastComputer& c) override {kept=c;}
    void clear() override {kept={};}
};
const LastComputer Desk{"a1b2c3","Studio"},Other{"d4e5f6","Laptop"};
// One run of the app: made at its start, gone when iOS ends it.
struct App {
    Relink relink;double now=0;
    std::set<std::string> trusted{Desk.id,Other.id}; // The pairings KDE Connect keeps on the phone.
    std::string status,linked,linking;int caught=0;bool action=false;std::vector<LastComputer> list;
    explicit App(Settings& s):relink(s){}
    void look(){list.clear();status="finding";if(const auto last=relink.look(now))status="Looking for "+last->name;}
    void open(){look();} // viewDidLoad: a plain start and the quick action alike.
    void link(const LastComputer& c) {
        const bool waited=relink.linking(c.id);
        if(!trusted.count(c.id)){relink.untrusted(c.id);unpaired();return;}
        linking=c.id;status="Connecting";if(waited)press();
    }
    void found(const LastComputer& c){list.push_back(c);if(linking.empty() && linked.empty() && relink.found(c.id))link(c);else if(linked.empty() && !relink.looking())status="Choose";}
    void unpaired(){relink.stop();status="Pair in KDE Connect";linking.clear();linked.clear();}
    // The link's thread: the computer proved who it is and still trusts the phone, or says that it does not.
    void answered(const LastComputer& c,bool trusts=true) {
        if(linking!=c.id)return;
        if(!trusts){relink.untrusted(c.id);unpaired();return;}
        linked=c.id;linking.clear();relink.linked(c);status="Paired";
        if(action){action=false;++caught;}
    }
    void press(){ // Catch.
        if(!linked.empty()){++caught;return;}
        if(!linking.empty()){action=true;return;}
        if(relink.catchWaits())return;
        status="Pair with this computer before catching its desktop.";
    }
    void wait(double seconds){now+=seconds;if(const auto gone=relink.notFound(now))status=gone->name+" was not found. "+(list.empty()?"finding":"Choose");}
    void leave(){relink.stop();linked.clear();linking.clear();action=false;list.clear();status="disconnected";} // The Home button.
    void comeBack(){look();}
    void disconnect(){relink.stop();linked.clear();linking.clear();action=false;list.clear();status="disconnected";}
};
}
int main() {
    Settings settings;
    {   // The first link is a tap, as ever; nothing is looked for before one.
        App app(settings);app.open();
        check(app.status=="finding","no computer was ever linked: the list, as today");
        app.found(Desk);check(app.linking.empty() && app.status=="Choose","one found: not linked without a tap");
        app.press();check(app.caught==0 && app.status=="Pair with this computer before catching its desktop.","Catch with no link and nothing looked for: said, as today");
        app.link(Desk);check(settings.kept.id.empty(),"a tap: not remembered before the computer proved who it is");
        app.answered(Desk);app.press();check(app.caught==1 && settings.kept.id==Desk.id && settings.kept.name==Desk.name,"linked and trusted: its identity and its name are kept, Catch works");
        // The app alive, as round 15: the Home button, back, linked again.
        app.leave();app.comeBack();check(app.status=="Looking for Studio","back in the app: looked for, by its name");
        app.found(Desk);app.answered(Desk);app.press();check(app.caught==2,"the app alive: linked again without a tap, Catch works");
        app.leave();
    }
    {   // iOS ended the app; the person does what the band says: the icon, iStereoVR, Catch, at any moment.
        for(const char* when:{"after the link","while it is linking","before it is found"}) {
            App app(settings);app.open();check(app.status=="Looking for Studio","after iOS ended the app: looked for, by its name");
            const std::string w=when;
            if(w[0]=='b'){app.press();check(app.caught==0 && app.status=="Looking for Studio","   Catch pressed before it is found: it waits, the status goes on");}
            app.wait(3);app.found(Other);check(app.linking.empty() && app.linked.empty(),"   another computer found first: not linked");
            check(app.status=="Looking for Studio","   and the status still says what is looked for");
            app.found(Desk);if(w[0]=='w')app.press();
            app.answered(Desk);if(w[0]=='a')app.press();
            check(app.linked==Desk.id && app.caught==1,std::string("   linked without a tap; Catch pressed once, ")+when+": the desktop is caught once (got "+std::to_string(app.caught)+")");
        }
    }
    {   // Not there: the list is as today, and nothing is promised; found later, it is still linked, and Catch is not pressed for the person.
        App app(settings);app.open();app.found(Other);app.press();app.wait(5);
        check(app.status=="Looking for Studio" && app.list.size()==1,"absent, 5 s: still looked for; the list has the others");
        app.wait(5);check(app.status=="Studio was not found. Choose","absent, 10 s: said, with the list as today");
        app.press();check(app.status=="Pair with this computer before catching its desktop." && app.caught==0,"Catch then: said, as today");
        app.found(Desk);app.answered(Desk);check(app.linked==Desk.id && app.caught==0,"found after that: linked, and no Catch the person no longer waits for");
        check(settings.kept.id==Desk.id,"it is kept meanwhile");
        App tap(settings);tap.open();tap.found(Other);tap.link(Other);tap.answered(Other);tap.found(Desk);
        check(tap.linked==Other.id && settings.kept.id==Other.id,"the person taps another while it is looked for: that one is linked and is the last from then on");
        settings.save(Desk);
    }
    {   // Its pairing is gone: on the phone, or by the computer's own word. Forgotten, and said as today.
        App removed(settings);removed.trusted.erase(Desk.id);removed.open();removed.press();removed.found(Desk);
        check(removed.status=="Pair in KDE Connect" && settings.kept.id.empty() && removed.caught==0,"present but removed from the phone's pairings: said as today, forgotten, nothing caught");
        App next(settings);next.open();next.found(Desk);check(next.status=="Choose" && next.linking.empty(),"the next start: the list as today, not linked");
        settings.save(Desk);
        App refused(settings);refused.open();refused.found(Desk);refused.press();refused.answered(Desk,false);
        check(refused.status=="Pair in KDE Connect" && settings.kept.id.empty() && refused.caught==0,"present, but it no longer trusts the phone: the same");
        settings.save(Desk);
        App other(settings);other.trusted.erase(Other.id);other.open();other.found(Other);other.link(Other);check(settings.kept.id==Desk.id,"another computer's pairing gone: the last one is not forgotten");
    }
    {   // Disconnect is the person's: not linked again until the screen opens or the person comes back.
        App app(settings);app.open();app.found(Desk);app.answered(Desk);app.disconnect();app.found(Desk);
        check(app.linked.empty() && app.linking.empty(),"after Disconnect: not linked by itself");
        app.leave();app.comeBack();app.found(Desk);check(app.linking==Desk.id,"after the person comes back to the app: linked again");
        App early(settings);early.open();early.disconnect();early.found(Desk);
        check(early.linking.empty() && early.linked.empty(),"Disconnect pressed while it is looked for: not linked when it is found");
        App changed(settings);changed.open();changed.press();changed.found(Other);changed.link(Other);changed.answered(Other);
        check(changed.linked==Other.id && changed.caught==0,"a Catch waits for the last one and the person taps another: linked, and that Catch is not done on it");
        settings.save(Desk);
        App twice(settings);twice.open();twice.press();twice.look();twice.found(Desk);twice.answered(Desk);
        check(twice.caught==1,"looked for again while a Catch waits (the session left behind ended meanwhile): it still waits, and is done once");
    }
    std::printf("%s\n",failures?(std::to_string(failures)+" checks failed").c_str():"last computer: all checks passed");
    return failures?1:0;
}
