// SPDX-License-Identifier: GPL-3.0-or-later
// The computer last linked, linked again without a tap, and every decision of the Computers screen about it (Sources/
// LastComputer.hpp; row 762i, continuations 16 to 18). App stands in for
// Sources/Computers.mm: it reports the same events to the app's own ComputersScreen and does what that tells it; SETTINGS for the
// app's settings, which outlive the app. A computer on the network, a link, its trust, the page on top and the time are the
// test's. As in the app, a link needs the screen it is shown on: one that begins with none is refused. Computers.mm itself is
// run by Tests/ComputersGlueTest.mm; Bonjour, the Keychain and UIKit need a phone.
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
    std::map<std::string,Pin> pins{{Desk.id,Pin::Held},{Other.id,Pin::Held}};Pin identity=Pin::Held; // IDENTITY: KDE Connect's own.
    std::string status="finding",linked,linking;int caught=0,links=0,reads=0,searches=0,menus=0;bool action=false,window=false,searching=false,reading=false;
    std::vector<LastComputer> network;std::vector<double> timers; // NETWORK: what is there.
    std::vector<std::string> said,tried; // TRIED: the addresses of the link begun last.
    explicit App(Settings& s):screen(s,*this){}
    std::vector<LastComputer> list() const {return screen.computers();}
    // What the screen has it do.
    void show(const std::string& text){status=text;said.push_back(text);}
    void say(Say what,const LastComputer& c,bool listed) override {
        const std::string choose=listed?"Choose":"finding";
        switch(what) {
            case Say::Looking:show("Looking for "+c.name);break;
            case Say::NotFound:show(c.name+" was not found. "+choose);break;
            case Say::Choose:show(choose);break;
            case Say::Connecting:show("Connecting");break;
            case Say::PairFirst:show(PairFirst);break;
            case Say::PairInKdeConnect:show(PairThere);break;
            case Say::NoAnswer:show("no answer");break;
            case Say::NoSearch:show("no search");break;
            case Say::OtherIdentity:show("another identity than "+c.name+"'s");break;
            case Say::PairingChanged:show("pairing changed");break;
            case Say::Unreadable:show("keychain");break;
            case Say::Session:show("session failed");break;
            case Say::Viewer:show("viewer");break;
            case Say::ViewerLocked:show("disconnect first");break;
            default:show("Pairing failed. [reason]");break; // What round 17 said of every kind.
        }
    }
    void tickIn(double seconds) override {timers.push_back(now+seconds);}
    void readIdentity() override {++reads;reading=true;} // Another thread reads it; answered a moment later (find()).
    void search() override {++searches;searching=true;} // What is there is found a moment later (find()).
    void listChanged() override {}
    void openViewerMenu() override {++menus;}
    void disconnect() override {close();}
    void link(const LastComputer& computer,const std::vector<std::string>& addresses) override {
        const std::string id=computer.id;++links;
        const Pin pin=pins.count(id)?pins[id]:Pin::None;
        if(pin!=Pin::Held){screen.linkRefused(id,pin==Pin::None?LinkFailure::PairingGone:LinkFailure::Unreadable);return;}
        if(!window){screen.linkRefused(id,LinkFailure::Viewer);return;}
        linked.clear();linking=id;action=false;tried=addresses;screen.linkBegan(id);
    }
    void catchDesktop() override {if(!linked.empty())++caught;else action=true;}
    // What happens to the app and to the person's fingers.
    void open(){screen.opened(now);appear();} // viewDidLoad: a plain start and the quick action alike; then the view shows.
    void appear(){window=true;screen.cameIntoView(now);find();}
    void cover(){window=false;screen.covered(false);} // The Custom viewer page, the desktop.
    void find() {
        if(reading){reading=false;if(identity==Pin::Held)screen.identityHeld(now);else screen.noIdentity(identity==Pin::None?LinkFailure::NoIdentity:LinkFailure::Unreadable);}
        if(!searching)return;
        searching=false;const auto there=network;for(const auto& c:there)resolve(c);
    }
    void resolve(const LastComputer& c){announce(c.id,c,c.id+":1");}
    void announce(const std::string& service,const LastComputer& c,const std::string& address){screen.found(service,c,{address});}
    void found(const LastComputer& c){network.push_back(c);resolve(c);} // It is switched on while the services are looked for.
    void gone(const LastComputer& c) {
        network.erase(std::remove_if(network.begin(),network.end(),[&](const LastComputer& l){return l.id==c.id;}),network.end());screen.lost(c.id);
    }
    void tap(const LastComputer& c){screen.tapped(c.id);}
    // The link's thread: the computer proved who it is and still trusts the phone, or it ends with an exception.
    void answered(const LastComputer& c) {
        if(linking!=c.id)return;
        linked=c.id;linking.clear();screen.linkMade(c);show("Paired");
        if(action){action=false;++caught;}
    }
    void ended(const std::string& id,LinkFailure why){linked.clear();linking.clear();action=false;screen.linkFailed(id,why);}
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
    void close(){linked.clear();linking.clear();action=false;searching=false;screen.closed();status="disconnected";}
    void leave(bool stopping=false){screen.left(stopping);if(!stopping)close();} // The Home button; STOPPING: a desktop session ends first.
    void told(){close();screen.stopped(now);find();} // The computer was told: the link left behind is over.
    void comeBack(){screen.active(now);find();}
    void disconnect_(){screen.disconnected();close();} // The person's Disconnect.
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
        check(app.status==Looking && app.list().size()==1,"absent, 5 s: still looked for; the list has the others");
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
        check(app.links==0 && app.list().size()==1 && settings.kept.id==Desk.id,"found while another page is on top: in the list, no link begins (got "+std::to_string(app.links)+", \""+app.status+"\")");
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
        App control(settings);control.open();control.disconnect_();control.network={Desk};control.comeBack();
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
            if(s=="after a failed link"){at.found(Desk);at.ended(Desk.id,LinkFailure::Network);at.gone(Desk);}
            if(s=="after Disconnect")at.disconnect_();
            if(s[0]=='b'){at.leave();at.comeBack();}
            at.press();const bool told=!at.said.empty() && at.status==Looking;at.wait(10.2);
            check(told && at.status==Missing+" finding",std::string("Catch, the computer absent, ")+state+": \"Looking for\", then \"was not found\" (got \""+(at.said.empty()?std::string():at.said.front())+"\", then \""+at.status+"\")");
        }
    }
    {   // Settled point 3: Catch after "was not found" and after a link by itself that failed looks again.
        App app(settings);app.open();app.wait(11);check(app.status==Missing+" finding","absent: said");
        app.network={Desk};app.press();app.answered(Desk);
        check(app.linked==Desk.id && app.caught==1,"switched on, then Catch: found, linked and caught once (got \""+app.status+"\", "+std::to_string(app.caught)+")");
        App failed(settings);failed.open();failed.found(Desk);failed.ended(Desk.id,LinkFailure::Network);
        check(failed.status=="no answer" && settings.kept.id==Desk.id,"a link by itself that failed: its own reason, and it is still remembered (got \""+failed.status+"\")");
        failed.wait(20);check(failed.status=="no answer" && failed.links==1,"   the reason stays, nothing is tried behind the person's back");
        failed.press();check(failed.linking==Desk.id,"   Catch: linked again from the list");
        failed.answered(Desk);check(failed.caught==1,"   and the desktop is caught");
        App none(settings);settings.clear();none.open();none.press();check(none.status==PairFirst,"no last computer: Catch says to pair first");settings.save(Desk);
        App cut(settings);cut.open();cut.found(Desk);cut.answered(Desk);cut.ended(Desk.id,LinkFailure::Session);
        cut.press();cut.answered(Desk);check(cut.caught==1,"a link lost after it was made: Catch links it again and catches");
    }
    {   // Settled point 4: forgotten only when its pairing is gone.
        App removed(settings);removed.pins[Desk.id]=Pin::None;removed.open();removed.press();removed.found(Desk);
        check(removed.status==PairThere && settings.kept.id.empty() && removed.caught==0,"present but removed from the phone's pairings: said as today, forgotten, nothing caught");
        removed.press();check(removed.status==PairFirst && removed.caught==0,"   Catch then says to pair first");
        App next(settings);next.open();next.found(Desk);check(next.status=="Choose" && next.linking.empty(),"the next start: the list as today, not linked");
        settings.save(Desk);
        App refused(settings);refused.open();refused.found(Desk);refused.press();refused.ended(Desk.id,LinkFailure::PairingGone);
        check(refused.status==PairThere && settings.kept.id.empty() && refused.caught==0,"present, but it no longer trusts the phone: the same");
        refused.wait(20);check(refused.status==PairThere,"   and nothing is looked for after it");
        settings.save(Desk);
        App other(settings);other.pins[Other.id]=Pin::None;other.open();other.found(Other);other.tap(Other);check(settings.kept.id==Desk.id && other.status==PairThere,"another computer's pairing gone: the last one is not forgotten");
        other.wait(20);check(other.status==PairThere,"   and that sentence stays: the last one is not looked for under it");
        App locked(settings);locked.pins[Desk.id]=Pin::Unreadable;locked.open();locked.found(Desk);
        check(settings.kept.id==Desk.id && locked.status=="keychain","a keychain that cannot be read: its reason, nothing forgotten (got \""+locked.status+"\")");
        locked.pins[Desk.id]=Pin::Held;locked.press();locked.answered(Desk);check(locked.caught==1,"   it answers again: Catch links and catches");
        const std::pair<LinkFailure,const char*> kinds[]={{LinkFailure::Unreadable,"keychain"},{LinkFailure::PairingChanged,"pairing changed"},{LinkFailure::OtherIdentity,"another identity than Studio's"},
            {LinkFailure::NoIdentity,"Pair in KDE Connect"},{LinkFailure::Viewer,"viewer"},{LinkFailure::Network,"no answer"},{LinkFailure::Session,"session failed"}};
        for(const auto& [kind,sentence]:kinds) {
            App kept(settings);kept.open();kept.found(Desk);kept.ended(Desk.id,kind);
            check(settings.kept.id==Desk.id && kept.status==sentence,"a link ended by failure "+std::to_string(static_cast<int>(kind))+": not forgotten, in its own words (got \""+kept.status+"\")");
            settings.save(Desk);
        }
        // The search was refused.
        App search(settings);search.open();search.screen.searchFailed();search.wait(11);
        check(search.status=="no search" && settings.kept.id==Desk.id,"the search refused: that stays, nothing forgotten");
        // The keychain's answers: only "no such item" is something that is not there.
        const auto said=[](KeychainItem item,long status){try {requireKeychain(item,status);}catch(const LinkRefusal& e){return static_cast<int>(e.kind);}return -1;};
        check(said(KeychainItem::Identity,0)==-1 && said(KeychainItem::Pairing,0)==-1 && said(KeychainItem::Identity,-25300)==static_cast<int>(LinkFailure::NoIdentity)
              && said(KeychainItem::Pairing,-25300)==static_cast<int>(LinkFailure::PairingGone),"the keychain has it, or says that there is none");
        bool others=true;for(const long status:{-25308L,-25291L,-34018L,-50L,1L})for(const auto item:{KeychainItem::Identity,KeychainItem::Pairing})others=others && said(item,status)==static_cast<int>(LinkFailure::Unreadable);
        check(others,"any other answer of the keychain (locked, not available, not entitled) is a keychain that cannot be read, for both");
    }
    {   // Continuation 18, settled point 1: KDE Connect's identity is asked for again.
        App app(settings);app.identity=Pin::None;app.open();check(app.status==PairThere,"no identity on the phone: said when the screen opens (got \""+app.status+"\")");
        app.press();check(app.reads==2 && app.said.size()==1 && app.status==PairThere,"   Catch, still none: read again, the same sentence once (got "+std::to_string(app.reads)+" reads, "+std::to_string(app.said.size())+" sentences)");
        app.said.clear();app.cover();app.appear();check(app.reads==3 && app.said.size()==1 && app.status==PairThere && settings.kept.id==Desk.id,"   in view again, still none: the same");
        app.wait(11);check(app.status==PairThere && app.searches==0,"   and nothing is looked for");
        app.leave();app.identity=Pin::Held;app.network={Desk};app.comeBack();app.find();
        check(app.linking==Desk.id,"the person pairs in KDE Connect and comes back: looked for and linked (got \""+app.status+"\")");
        App once(settings);once.identity=Pin::Unreadable;once.open();check(once.status=="keychain","the keychain fails once at the start: said");
        once.identity=Pin::Held;once.network={Desk};once.cover();once.appear();once.find();check(once.linking==Desk.id,"   it answers when the screen comes into view again: linked (got \""+once.status+"\")");
        App at(settings);at.identity=Pin::None;at.open();at.identity=Pin::Held;at.network={Desk};at.press();at.find();at.answered(Desk);
        check(at.linked==Desk.id && at.caught==1,"there at the next Catch: linked, and that Catch is done (got \""+at.status+"\", "+std::to_string(at.caught)+")");
        App held(settings);held.open();held.identity=Pin::Unreadable;held.cover();held.network={Desk};held.appear();
        check(held.linking==Desk.id,"it was held, and the keychain does not answer one later question: the look goes on, the link asks it itself (got \""+held.status+"\")");
        App none(settings);settings.clear();none.identity=Pin::None;none.open();none.identity=Pin::Held;none.network={Desk};none.comeBack();none.press();none.find();
        check(none.status==PairFirst && none.list().size()==1,"an identity, but no computer linked yet: Catch says to pair first, the search has begun (got \""+none.status+"\")");settings.save(Desk);
        App twice(settings);twice.identity=Pin::None;twice.open();twice.press();twice.screen.catchPressed(twice.now);twice.screen.catchPressed(twice.now);
        check(twice.reads==3,"Catch pressed twice before the keychain answers: asked once");
        App live(settings);live.open();live.found(Desk);live.answered(Desk);live.identity=Pin::None;live.cover();live.appear();check(live.status=="Paired" && live.linked==Desk.id,"a link lives: a missing identity is its own to find, nothing is said over it");
    }
    {   // Settled point 6: a computer that announces itself again.
        const auto has=[](const App& a,const char* address){return std::find(a.tried.begin(),a.tried.end(),address)!=a.tried.end();};
        App app(settings);app.open();app.announce("s",Desk,"old");app.ended(Desk.id,LinkFailure::Network);check(app.links==1 && app.status=="no answer","its old address does not answer: said");
        app.announce("s",Desk,"new");check(app.links==2 && has(app,"new"),"it announces a newer address after that link failed: linked by itself (got "+std::to_string(app.links)+" links, \""+app.status+"\")");
        app.answered(Desk);app.announce("s",Desk,"third");check(app.links==2,"   announced again while its link lives: that link goes on");
        App during(settings);during.open();during.press();during.announce("s",Desk,"old");during.announce("s",Desk,"new");during.ended(Desk.id,LinkFailure::Network);
        check(during.links==2 && has(during,"new") && during.status=="Connecting","announced anew while the link to the old address still tries: tried next, nothing is said between (got \""+during.status+"\")");
        during.answered(Desk);check(during.caught==1,"   and the Catch that waited is done on it");
        App same(settings);same.open();same.announce("s",Desk,"old");same.announce("s",Desk,"old");same.ended(Desk.id,LinkFailure::Network);check(same.links==1 && same.status=="no answer","announced again at the same address meanwhile: the failure is said");
        App away(settings);away.open();away.announce("s",Desk,"old");away.ended(Desk.id,LinkFailure::Network);away.cover();away.announce("s",Desk,"new");check(away.links==1,"announced under another page after a failed link: no link there");
        App tapped(settings);tapped.open();tapped.disconnect_();tapped.resolve(Other);tapped.tap(Other);tapped.ended(Other.id,LinkFailure::Network);tapped.resolve(Other);
        check(tapped.links==1 && tapped.status=="no answer","another computer, not the last one, whose link failed: not linked by itself");
        App off(settings);off.open();off.announce("s",Desk,"old");off.ended(Desk.id,LinkFailure::Network);off.disconnect_();off.announce("s",Desk,"new");check(off.links==1,"Disconnect after a failed link: nothing is linked by itself");
        for(const bool first:{true,false}) {
            App two(settings);two.open();two.cover();two.announce(first?"a":"b",Desk,first?"desk":"stranger");two.announce(first?"b":"a",Desk,first?"stranger":"desk");two.network.clear();two.appear();
            check(two.list().size()==1 && has(two,"desk") && has(two,"stranger"),std::string("a second device announces the same identity ")+(first?"after":"before")+" the paired computer: one entry, both addresses are tried");
            two.screen.lost("b");App& t=two;t.ended(Desk.id,LinkFailure::OtherIdentity);t.press();check(has(two,"desk") && !has(two,"stranger"),"   the second goes: only the computer's own is tried");
        }
        App later(settings);later.open();later.announce("s",Desk,"old");later.ended(Desk.id,LinkFailure::Network);later.cover();later.appear();later.ended(Desk.id,LinkFailure::Network);later.announce("s",Desk,"new");
        check(has(later,"new") && !has(later,"old"),"seen again in a later search: the address of the earlier one is not tried any more");
        // The addresses one after another: the pin decides.
        const auto reach=[](const std::map<std::string,std::string>& there,const std::vector<std::string>& addresses) {
            std::string at,ends;int open=0;
            try {
                reachComputer(addresses,[&](const std::string& a){if(!there.count(a))return false;at=a;++open;return true;},
                    [&]{if(there.at(at)=="stranger")throw LinkRefusal(LinkFailure::OtherIdentity,"another certificate");if(there.at(at)!="desk")throw std::runtime_error(there.at(at));},[&]{--open;},[]{return false;});
                ends="linked at "+at;
            }catch(const std::exception& e){ends=std::to_string(static_cast<int>(failureOf(e,LinkFailure::Session)))+" "+e.what();}
            return ends+(open==(ends[0]=='l'?1:0)?"":", a connection left open");
        };
        const std::string other=std::to_string(static_cast<int>(LinkFailure::OtherIdentity)),network=std::to_string(static_cast<int>(LinkFailure::Network));
        check(reach({{"a","stranger"},{"b","desk"}},{"a","b"})=="linked at b","another device answers first: the next address is tried (got \""+reach({{"a","stranger"},{"b","desk"}},{"a","b"})+"\")");
        check(reach({{"a","desk"},{"b","stranger"}},{"a","b"})=="linked at a","the computer answers first: linked there");
        check(reach({{"b","desk"}},{"a","b"})=="linked at b","an address where nothing answers is passed over");
        check(reach({{"a","TLS handshake failed"},{"b","desk"}},{"a","b"})=="linked at b","one that breaks off is passed over");
        check(reach({{"a","stranger"}},{"a","b"})==other+" another certificate","only another device answers: that is the reason (got \""+reach({{"a","stranger"}},{"a","b"})+"\")");
        check(reach({},{"a","b"})==network+" No address of the computer answered","nothing answers: that is the reason");
    }
    {   // Settled point 7: a sentence stays until the person acts.
        App app(settings);app.open();app.found(Desk);app.ended(Desk.id,LinkFailure::Session);app.found(Other);
        check(app.status=="session failed","another computer is found after a failed link: the sentence stays (got \""+app.status+"\")");
        app.screen.viewerPressed();check(app.menus==1 && app.status=="Choose","   the Viewer menu opens, and the sentence went with that act (got "+std::to_string(app.menus)+" menus, \""+app.status+"\")");
        App missing(settings);missing.open();missing.wait(11);missing.found(Other);check(missing.status==Missing+" Choose","\"was not found\" stays, now with a list to choose from (got \""+missing.status+"\")");
        App tap(settings);tap.open();tap.found(Desk);tap.ended(Desk.id,LinkFailure::Network);tap.found(Other);tap.tap(Other);check(tap.status=="Connecting","a tap: the sentence goes when the link begins");
        tap.screen.viewerPressed();check(tap.menus==0 && tap.status=="disconnect first","   a link is being made: the Viewer menu stays shut and says why");
        App control(settings);control.open();control.found(Desk);control.ended(Desk.id,LinkFailure::Network);const int before=control.searches;control.network.clear();control.comeBack();control.found(Other);
        check(control.status=="no answer","only an alert or Control Centre went: the sentence stays");check(control.searches==before+1,"   and the search begins again (iOS's question about the local network was answered)");
    }
    {   // What the second reader's six changes to the class did, unseen by round 17's rows.
        App under(settings);under.open();under.found(Desk);under.answered(Desk);under.press();under.cover();under.leave(true);under.comeBack();under.said.clear();under.told();
        check(under.said.empty() && under.links==1,"the session left behind ends while another page is on top: nothing is looked for under it (got "+std::to_string(under.said.size())+" sentences)");
        App again(settings);again.open();again.found(Desk);again.answered(Desk);again.leave(true);again.comeBack();again.resolve(Other);again.tap(Other);again.answered(Other);again.press();
        check(again.linked==Other.id && again.caught==1,"a tap while the session left behind still ends: Catch is that new link's (got \""+again.status+"\", "+std::to_string(again.caught)+")");settings.save(Desk);
        App change(settings);change.open();change.found(Desk);change.answered(Desk);change.resolve(Other);change.tap(Other);check(change.linking==Other.id,"a tap on another computer while one is linked: that one is linked");
        App longer(settings);longer.open();longer.wait(3);longer.cover();longer.wait(5);longer.appear();longer.wait(4);check(longer.status==Looking,"a page closed after 8 s: the look begins anew, 12 s after the start it still looks (got \""+longer.status+"\")");
        App refused(settings);refused.open();refused.found(Desk);refused.answered(Desk);refused.resolve(Other);refused.pins[Other.id]=Pin::None;refused.tap(Other);refused.press();
        check(refused.linked==Desk.id && refused.caught==1,"a tap on a computer that cannot be linked while another is: that link lives on, Catch is its (got "+std::to_string(refused.caught)+")");
        App shut(settings);shut.open();shut.found(Desk);shut.answered(Desk);shut.window=false;shut.screen.covered(true);check(shut.linked.empty(),"the screen itself goes: its link ends");
    }
    {   // Disconnect is the person's: not linked again until the screen comes into view again, or Catch.
        App app(settings);app.open();app.found(Desk);app.answered(Desk);app.disconnect_();app.resolve(Desk);
        check(app.linked.empty() && app.linking.empty(),"after Disconnect: not linked by itself");
        app.leave();app.comeBack();check(app.linking==Desk.id,"after the person comes back to the app: linked again");
        App early(settings);early.open();early.disconnect_();early.found(Desk);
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
