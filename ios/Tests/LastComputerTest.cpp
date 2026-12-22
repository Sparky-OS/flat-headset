// SPDX-License-Identifier: GPL-3.0-or-later
// The computer last linked, linked again without a tap, and every decision of the Computers screen about it (Sources/
// LastComputer.hpp; row 762i, continuation 16, settled point 1, and continuation 17, settled points 1 to 5). App stands in for
// Sources/Computers.mm: it reports the same events to the app's own ComputersScreen and does what that tells it; SETTINGS for the
// app's settings, which outlive the app. A computer on the network, a link, its trust, the page on top and the time are the
// test's. As in the app, a link needs the screen it is shown on: one that begins with none is refused. Not covered here:
// Bonjour, TLS, the Keychain and UIKit, which need a phone.
#include "../Sources/LastComputer.hpp"
#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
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
const std::string PairFirst="Pair with this computer before catching its desktop.",PairThere="Pair in KDE Connect",Looking="Looking for Studio",Missing="Studio was not found.";
// The phone's pairings as the keychain answers: held, none, or it does not answer.
enum class Pin { Held, None, Unreadable };
// One run of the app: made at its start, gone when iOS ends it.
struct App : ComputersHands {
    ComputersScreen screen;double now=0;
    std::map<std::string,Pin> pins{{Desk.id,Pin::Held},{Other.id,Pin::Held}};
    std::string status="finding",linked,linking,reason;int caught=0,links=0;bool action=false,window=false,searching=false;
    std::vector<LastComputer> network,list;std::vector<double> timers; // NETWORK: what is there; LIST: what the screen found.
    std::vector<std::string> said;
    explicit App(Settings& s):screen(s,*this){}
    // What the screen has it do.
    void show(const std::string& text){status=text;said.push_back(text);}
    void say(Say what,const LastComputer& c,bool listed) override {
        const std::string choose=listed?"Choose":"finding";
        switch(what) {
            case Say::Looking:show("Looking for "+c.name);break;
            case Say::NotFound:show(c.name+" was not found. "+choose);break;
            case Say::Choose:show(choose);break;
            case Say::PairFirst:show(PairFirst);break;
            case Say::PairInKdeConnect:show(PairThere);break;
            case Say::Reason:show(reason);break;
        }
    }
    void tickIn(double seconds) override {timers.push_back(now+seconds);}
    void search() override {if(window)searching=true;} // discover: only with a window; what is there is found a moment later (found()).
    void link(const std::string& id) override {
        ++links;
        const Pin pin=pins.count(id)?pins[id]:Pin::None;
        if(pin!=Pin::Held){refuse(id,pin==Pin::None?LinkRefusal(LinkFailure::PairingGone,"no pairing"):LinkRefusal(LinkFailure::Unreadable,"the keychain did not answer"));return;}
        if(!window){refuse(id,LinkRefusal(LinkFailure::Viewer,"the viewer cannot be used"));return;}
        linked.clear();linking=id;action=false;const bool waited=screen.linkBegan(id);show("Connecting");
        if(waited)catchDesktop();
    }
    void catchDesktop() override {if(!linked.empty())++caught;else action=true;}
    void refuse(const std::string& id,const LinkRefusal& why){reason=why.what();screen.linkRefused(id,failureOf(why,LinkFailure::Network));}
    // What happens to the app and to the person's fingers.
    void open(){screen.opened(now);appear();} // viewDidLoad: a plain start and the quick action alike; then the view shows.
    void appear(){window=true;screen.cameIntoView(now);find();}
    void cover(){window=false;screen.covered();} // The Custom viewer page, the desktop.
    void find(){if(!searching)return;searching=false;const auto there=network;for(const auto& c:there)resolve(c);}
    void resolve(const LastComputer& c) {
        for(const auto& l:list)if(l.id==c.id)return;
        list.push_back(c);screen.found(c.id);
    }
    void found(const LastComputer& c){network.push_back(c);resolve(c);} // It is switched on while the services are looked for.
    void gone(const LastComputer& c) {
        const auto same=[&](const LastComputer& l){return l.id==c.id;};
        network.erase(std::remove_if(network.begin(),network.end(),same),network.end());list.erase(std::remove_if(list.begin(),list.end(),same),list.end());screen.lost(c.id);
    }
    void tap(const LastComputer& c){screen.tapped(c.id);}
    // The link's thread: the computer proved who it is and still trusts the phone, or it ends with an exception.
    void answered(const LastComputer& c) {
        if(linking!=c.id)return;
        linked=c.id;linking.clear();screen.linkMade(c);show("Paired");
        if(action){action=false;++caught;}
    }
    void ended(const std::string& id,const std::exception& why){linked.clear();linking.clear();action=false;reason=why.what();screen.linkFailed(id,failureOf(why,LinkFailure::Network));}
    void press(){said.clear();screen.catchPressed(now);find();} // Catch.
    void wait(double seconds) {
        const double end=now+seconds;
        for(;;) {
            const auto next=std::min_element(timers.begin(),timers.end());
            if(next==timers.end() || *next>end+1e-9)break;
            now=*next;timers.erase(next);screen.tick(now);
        }
        now=end;
    }
    void close(){linked.clear();linking.clear();action=false;list.clear();screen.closed();status="disconnected";}
    void leave(bool stopping=false){screen.left(stopping);if(!stopping)close();} // The Home button; STOPPING: a desktop session ends first.
    void told(){close();screen.stopped(now);find();} // The computer was told: the link left behind is over.
    void comeBack(){screen.active(now);find();}
    void disconnect(){screen.disconnected();close();}
};
}
int main() {
    Settings settings;
    {   // The first link is a tap, as ever; nothing is looked for before one.
        App app(settings);app.open();
        check(app.status=="finding","no computer was ever linked: the list, as today");
        app.found(Desk);check(app.linking.empty() && app.status=="Choose","one found: not linked without a tap");
        app.press();check(app.caught==0 && app.status==PairFirst,"Catch with no link and no last computer: said, as today");
        app.tap(Desk);check(settings.kept.id.empty(),"a tap: not remembered before the computer proved who it is");
        app.answered(Desk);app.press();check(app.caught==1 && settings.kept.id==Desk.id && settings.kept.name==Desk.name,"linked and trusted: its identity and its name are kept, Catch works");
        // The app alive, as round 15: the Home button, back, linked again.
        app.network.clear();app.leave();app.comeBack();check(app.status==Looking,"back in the app: looked for, by its name");
        app.found(Desk);app.answered(Desk);app.press();check(app.caught==2,"the app alive: linked again without a tap, Catch works");
        app.leave();
    }
    {   // Between the screen's loading and its showing: what is looked for is said already, once, and its ten seconds count from there.
        App app(settings);app.screen.opened(app.now);check(app.status==Looking && !app.searching,"loaded, not shown yet: the status says what will be looked for");
        app.now=1;app.appear();check(app.said.size()==1 && app.timers.size()==1,"   shown a moment later: the same look goes on");
    }
    {   // iOS ended the app; the person does what the band says: the icon, iStereoVR, Catch, at any moment.
        for(const char* when:{"after the link","while it is linking","before it is found"}) {
            App app(settings);app.open();check(app.status==Looking,"after iOS ended the app: looked for, by its name");
            const std::string w=when;
            if(w[0]=='b'){app.press();check(app.caught==0 && app.status==Looking,"   Catch pressed before it is found: it waits, the status goes on");}
            app.wait(3);app.found(Other);check(app.linking.empty() && app.linked.empty(),"   another computer found first: not linked");
            check(app.status==Looking,"   and the status still says what is looked for");
            app.found(Desk);if(w[0]=='w')app.press();
            app.answered(Desk);if(w[0]=='a')app.press();
            check(app.linked==Desk.id && app.caught==1,std::string("   linked without a tap; Catch pressed once, ")+when+": the desktop is caught once (got "+std::to_string(app.caught)+")");
        }
    }
    {   // Not there: said after ten seconds, with the list as today; found later, it is still linked, and Catch is not pressed for the person.
        App app(settings);app.open();app.found(Other);app.press();app.wait(5);
        check(app.status==Looking && app.list.size()==1,"absent, 5 s: still looked for; the list has the others");
        app.wait(4.9);check(app.status==Looking,"absent, 9.9 s: still");
        app.wait(0.3);check(app.status==Missing+" Choose","absent, after 10 s: said, with the list as today");
        app.found(Desk);app.answered(Desk);check(app.linked==Desk.id && app.caught==0,"found after that: linked, and no Catch the person no longer waits for");
        check(settings.kept.id==Desk.id,"it is kept meanwhile");
        App tap(settings);tap.open();tap.found(Other);tap.tap(Other);tap.answered(Other);tap.found(Desk);
        check(tap.linked==Other.id && settings.kept.id==Other.id,"the person taps another while it is looked for: that one is linked and is the last from then on");
        tap.wait(20);check(tap.status=="Paired","   and nothing says later that the first was not found");
        settings.save(Desk);
    }
    {   // Continuation 17, settled point 1: found while the Custom viewer page is on top, it waits in the list, and is linked when that page closes.
        App app(settings);app.open();app.wait(2);app.cover();app.wait(3);app.found(Desk);
        check(app.links==0 && app.list.size()==1 && settings.kept.id==Desk.id,"found while another page is on top: in the list, no link begins (got "+std::to_string(app.links)+", \""+app.status+"\")");
        app.wait(1);app.appear();check(app.linking==Desk.id,"   the page closes: linked without waiting to be found again (got \""+app.status+"\")");
        app.answered(Desk);app.press();check(app.caught==1,"   and Catch works");
        // Found only after "not found" was said, still under the page.
        App late(settings);late.open();late.cover();late.wait(12);late.found(Desk);check(late.links==0,"found 12 s later under another page: no link begins");
        late.appear();late.answered(Desk);check(late.linked==Desk.id,"   linked when the page closes");
        // The Home Screen with that page on top; the page is closed later.
        App home(settings);home.open();home.cover();home.leave();home.wait(60);home.network={Desk};home.comeBack();
        check(home.links==0 && home.status!=Looking,"back from the Home Screen with another page on top: no link begins, and nothing says that it looks (got \""+home.status+"\")");
        home.wait(5);home.appear();check(home.linking==Desk.id,"   the page closes: looked for and linked (got \""+home.status+"\")");
        // A page over a computer that was found and gone again: nothing is linked from the list.
        App away(settings);away.open();away.cover();away.found(Desk);away.gone(Desk);away.appear();
        check(away.links==0 && away.status==Looking,"found and gone again under the page: looked for (got \""+away.status+"\")");
        // A page over a link that lives: it goes on, nothing begins.
        App live(settings);live.open();live.found(Desk);live.answered(Desk);live.cover();live.wait(30);live.appear();
        check(live.links==1 && live.linked==Desk.id && live.status=="Paired","a page over a computer that is linked: that link goes on");
        // Control Centre never left the app.
        App control(settings);control.open();control.disconnect();control.network={Desk};control.comeBack();
        check(control.links==0,"active again without having left: nothing is looked for by itself");
        // iOS takes the desktop's page away while the app is left; the screen shows, and the app is not active yet.
        App under(settings);under.open();under.network={Desk};under.cover();under.leave();under.window=true;under.screen.cameIntoView(under.now);under.find();
        check(under.links==0 && under.status!=Looking,"the page on top goes while the app is left: nothing begins there");
        under.comeBack();check(under.linking==Desk.id,"   back in the app: linked");
        // A tap is a tap, wherever the last computer is.
        App tapped(settings);tapped.open();tapped.found(Other);tapped.tap(Other);check(tapped.linking==Other.id,"a tap links as today");
    }
    {   // Settled point 2: what says that it is looking, ends, whatever is on top.
        App app(settings);app.open();app.wait(2);app.cover();app.wait(20);
        check(app.status==Missing+" finding","covered when the ten seconds end: \"was not found\" is what stands (got \""+app.status+"\")");
        app.said.clear();app.appear();check(app.status==Looking,"the page closes: looked for again, by its name (got \""+app.status+"\")");
        app.press();check(app.caught==0 && app.status==Looking,"   Catch then: it waits, and the status says for what");
        app.wait(10.2);check(app.status==Missing+" finding","   and that ends after its own ten seconds (got \""+app.status+"\")");
        // Every state in which Catch is taken has a sentence.
        for(const char* state:{"open","covered and back","not found","after a failed link","after Disconnect","back in the app"}) {
            App at(settings);at.open();const std::string s=state;
            if(s[0]=='c'){at.cover();at.wait(20);at.appear();}
            if(s[0]=='n')at.wait(11);
            if(s=="after a failed link"){at.found(Desk);at.ended(Desk.id,std::runtime_error("No address of the computer answered"));at.gone(Desk);}
            if(s=="after Disconnect")at.disconnect();
            if(s[0]=='b'){at.leave();at.comeBack();}
            at.press();const bool told=!at.said.empty() && at.status==Looking;at.wait(10.2);
            check(told && at.status==Missing+" finding",std::string("Catch, the computer absent, ")+state+": \"Looking for\", then \"was not found\" (got \""+(at.said.empty()?std::string():at.said.front())+"\", then \""+at.status+"\")");
        }
    }
    {   // Settled point 3: Catch after "was not found" and after a link by itself that failed looks again.
        App app(settings);app.open();app.wait(11);check(app.status==Missing+" finding","absent: said");
        app.network={Desk};app.press();app.answered(Desk);
        check(app.linked==Desk.id && app.caught==1,"switched on, then Catch: found, linked and caught once (got \""+app.status+"\", "+std::to_string(app.caught)+")");
        App failed(settings);failed.open();failed.found(Desk);failed.ended(Desk.id,std::runtime_error("No address of the computer answered"));
        check(failed.status=="No address of the computer answered" && settings.kept.id==Desk.id,"a link by itself that failed: its own reason, and it is still remembered (got \""+failed.status+"\")");
        failed.wait(20);check(failed.status=="No address of the computer answered" && failed.links==1,"   the reason stays, nothing is tried behind the person's back");
        failed.press();check(failed.linking==Desk.id,"   Catch: linked again from the list");
        failed.answered(Desk);check(failed.caught==1,"   and the desktop is caught");
        App none(settings);settings.clear();none.open();none.press();check(none.status==PairFirst,"no last computer: Catch says to pair first");settings.save(Desk);
        App cut(settings);cut.open();cut.found(Desk);cut.answered(Desk);cut.ended(Desk.id,LinkRefusal(LinkFailure::Session,"The desktop connection failed."));
        cut.press();cut.answered(Desk);check(cut.caught==1,"a link lost after it was made: Catch links it again and catches");
    }
    {   // Settled point 4: forgotten only when its pairing is gone.
        App removed(settings);removed.pins[Desk.id]=Pin::None;removed.open();removed.press();removed.found(Desk);
        check(removed.status==PairThere && settings.kept.id.empty() && removed.caught==0,"present but removed from the phone's pairings: said as today, forgotten, nothing caught");
        removed.press();check(removed.status==PairFirst && removed.caught==0,"   Catch then says to pair first");
        App next(settings);next.open();next.found(Desk);check(next.status=="Choose" && next.linking.empty(),"the next start: the list as today, not linked");
        settings.save(Desk);
        App refused(settings);refused.open();refused.found(Desk);refused.press();refused.ended(Desk.id,LinkRefusal(LinkFailure::PairingGone,"Pair in KDE Connect"));
        check(refused.status==PairThere && settings.kept.id.empty() && refused.caught==0,"present, but it no longer trusts the phone: the same");
        refused.wait(20);check(refused.status==PairThere,"   and nothing is looked for after it");
        settings.save(Desk);
        App other(settings);other.pins[Other.id]=Pin::None;other.open();other.found(Other);other.tap(Other);check(settings.kept.id==Desk.id && other.status==PairThere,"another computer's pairing gone: the last one is not forgotten");
        other.wait(20);check(other.status==PairThere,"   and that sentence stays: the last one is not looked for under it");
        App locked(settings);locked.pins[Desk.id]=Pin::Unreadable;locked.open();locked.found(Desk);
        check(settings.kept.id==Desk.id && locked.status=="the keychain did not answer","a keychain that cannot be read: its reason, nothing forgotten (got \""+locked.status+"\")");
        locked.pins[Desk.id]=Pin::Held;locked.press();locked.answered(Desk);check(locked.caught==1,"   it answers again: Catch links and catches");
        for(const auto kind:{LinkFailure::Unreadable,LinkFailure::PairingChanged,LinkFailure::NoIdentity,LinkFailure::Viewer,LinkFailure::Network,LinkFailure::Session}) {
            App kept(settings);kept.open();kept.found(Desk);kept.ended(Desk.id,LinkRefusal(kind,"why"));
            check(settings.kept.id==Desk.id && kept.status==(kind==LinkFailure::NoIdentity?PairThere:std::string("why")),"a link ended by failure "+std::to_string(static_cast<int>(kind))+": not forgotten, its reason said (got \""+kept.status+"\")");
            settings.save(Desk);
        }
        // KDE Connect's identity could not be read when the screen opened: Catch says that again and looks for nothing.
        App identity(settings);identity.open();identity.reason="Open KDE Connect first";identity.screen.noIdentity(LinkFailure::NoIdentity);identity.press();identity.wait(11);
        check(identity.status==PairThere && settings.kept.id==Desk.id && identity.caught==0,"no identity on the phone: Catch says to pair in KDE Connect; the last computer is kept");
        identity.cover();identity.appear();check(identity.status==PairThere,"   and the screen in view again still says so");
        App search(settings);search.open();search.reason="the network is not allowed";search.screen.searchFailed();search.wait(11);
        check(search.status=="the network is not allowed" && settings.kept.id==Desk.id,"the search refused: its reason stays, nothing forgotten");
    }
    {   // Disconnect is the person's: not linked again until the screen comes into view again, or Catch.
        App app(settings);app.open();app.found(Desk);app.answered(Desk);app.disconnect();app.resolve(Desk);
        check(app.linked.empty() && app.linking.empty(),"after Disconnect: not linked by itself");
        app.leave();app.comeBack();check(app.linking==Desk.id,"after the person comes back to the app: linked again");
        App early(settings);early.open();early.disconnect();early.found(Desk);
        check(early.linking.empty() && early.linked.empty(),"Disconnect pressed while it is looked for: not linked when it is found");
        early.wait(11);check(early.status.find("was not found")==std::string::npos,"   and nothing says that it was not found");
        App changed(settings);changed.open();changed.press();changed.found(Other);changed.tap(Other);changed.answered(Other);
        check(changed.linked==Other.id && changed.caught==0,"a Catch waits for the last one and the person taps another: linked, and that Catch is not done on it");
        settings.save(Desk);
    }
    {   // The app left with a desktop caught: back before the computer was told, the link left behind is no link to Catch on.
        App app(settings);app.open();app.found(Desk);app.answered(Desk);app.press();app.cover();app.leave(true);
        app.window=true;app.screen.cameIntoView(app.now);app.comeBack();
        check(app.status==Looking && app.links==1,"back while the session left behind still ends: looked for, no link begins yet (got \""+app.status+"\")");
        app.press();check(app.caught==1 && app.status==Looking,"   Catch waits");
        app.wait(1);app.told();app.answered(Desk);
        check(app.links==2 && app.caught==2,"   the computer was told: linked again, and that Catch is done once (got "+std::to_string(app.caught)+")");
        App stay(settings);stay.open();stay.found(Desk);stay.answered(Desk);stay.leave(true);stay.told();check(stay.links==1 && stay.status!=Looking,"told while the app is still left: nothing begins");
        stay.comeBack();check(stay.linking==Desk.id,"   back in the app: linked");
    }
    std::printf("%s\n",failures?(std::to_string(failures)+" checks failed").c_str():"last computer: all checks passed");
    return failures?1:0;
}
