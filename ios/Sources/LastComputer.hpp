// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <exception>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
// The computer the phone was last linked to, linked again by itself (row 762i, continuation 16, settled point 1), and what the
// Computers screen does about it (continuation 17, settled points 1 to 5), apart from UIKit so the host's tests drive the code
// the app runs. Until continuation 16 it was a variable of the running app, so after iOS had ended the app the list waited for a
// tap and Catch answered that the computer is not paired.
// Kept across starts, in the app's own settings (STORE; Computers.mm keeps it in NSUserDefaults): the identity the computer
// announces (its KDE Connect id) and the name it announced with it, which the status says while it is looked for. Never a
// password, a pin or a certificate: trust stays KDE Connect's and is read at every link.
// ComputersScreen decides, from what Computers.mm reports, and Computers.mm (ComputersHands) does it. The rules:
//   In view: the screen's view is in a window, no other page is on top of it, and the app was not left. A link by itself begins
//   only then, because the link reads the screen it is shown on. A computer found at another moment stays in the list.
//   Each time the screen comes into view (it opens; a page over it closes; the person comes back to the app) the last computer is
//   looked for, and one already in the list is linked at once. Not while a link lives.
//   What says that it is looked for ends after LookSeconds, whatever is on top by then.
//   Catch with no link looks again, and waits: for the computer to be found, or for its link. It says to pair only when there is no
//   last computer.
//   The last computer is forgotten when its pairing is gone and for nothing else.
//   After Disconnect nothing is linked by itself until the screen comes into view again or Catch is pressed.
namespace flatheadset {
struct LastComputer { std::string id,name; };
class LastComputerStore {
public:
    virtual ~LastComputerStore()=default;
    virtual LastComputer load()=0; // An empty id: none.
    virtual void save(const LastComputer& computer)=0;
    virtual void clear()=0;
};
// Why a link was refused or ended. PairingGone: the phone holds no pin for the computer, or the computer says that it is not
// paired or asks to pair. NoIdentity: KDE Connect has no identity on the phone yet. Unreadable: the keychain did not answer.
// PairingChanged: another pin or identity than the link began with. Viewer: the viewer profile was refused.
enum class LinkFailure { PairingGone, NoIdentity, Unreadable, PairingChanged, Viewer, Network, Session };
// An exception that knows its kind; any other is what its catcher says it was.
struct LinkRefusal : std::runtime_error {
    LinkFailure kind;
    LinkRefusal(LinkFailure k,const std::string& reason):std::runtime_error(reason),kind(k){}
};
inline LinkFailure failureOf(const std::exception& error,LinkFailure otherwise) {
    const auto* refusal=dynamic_cast<const LinkRefusal*>(&error);
    return refusal?refusal->kind:otherwise;
}
// Looking for the last computer.
class Relink {
public:
    // How long the status says that it looks for the computer, before it says that it was not found (ours, not measured on his
    // network). One found later is still linked by itself, without a Catch.
    static constexpr double LookSeconds=10;
    explicit Relink(LastComputerStore& store):store_(store){}
    // The computer that is looked for from T on (seconds on a steady clock), or none.
    std::optional<LastComputer> look(double t) {
        const auto computer=store_.load();
        wanted_=!computer.id.empty();said_=false;until_=t+LookSeconds;
        catch_=catch_ && wanted_; // Looked for again while a Catch waits: it still does.
        return looking();
    }
    // While its computer is looked for and that is what the status says.
    std::optional<LastComputer> looking() const {
        if(!wanted_ || said_)return {};
        return store_.load();
    }
    // At T: the computer that was not found in time, told once. A Catch that waited for it ends with that sentence.
    std::optional<LastComputer> notFound(double t) {
        if(!wanted_ || said_ || t<until_-1e-9)return {};
        said_=true;catch_=false;return store_.load();
    }
    // Computer ID was found on the network: true when it is the one to link now, without a tap.
    bool found(const std::string& id){return wanted_ && !id.empty() && store_.load().id==id;}
    // A link begins, by itself or by a tap: nothing is looked for any more. True when a Catch waited for this computer.
    bool linking(const std::string& id) {
        const bool waited=catch_ && store_.load().id==id;
        wanted_=catch_=false;return waited;
    }
    // The computer proved who it is and is trusted: from now on it is the last one.
    void linked(const LastComputer& computer){if(!computer.id.empty())store_.save(computer);}
    // Its pairing was removed, on the phone or by the computer.
    void untrusted(const std::string& id){if(store_.load().id==id)store_.clear();}
    // The person pressed Disconnect, left the app or closed the screen, or the screen says something else that went wrong.
    void stop(){wanted_=catch_=false;}
    // Catch was pressed with no link: true when it waits for the computer looked for.
    bool catchWaits(){if(looking())catch_=true;return catch_;}
private:
    LastComputerStore& store_;
    bool wanted_=false,said_=false,catch_=false;
    double until_=0;
};
// What the screen's status says. Reason: the sentence of the failure that was just reported, which the glue has.
enum class Say { Looking, NotFound, Choose, PairFirst, PairInKdeConnect, Reason };
// What the Computers screen does when it is told to (Computers.mm; the test's stand-in).
struct ComputersHands {
    virtual ~ComputersHands()=default;
    // COMPUTER: the one looked for or not found. LISTED: there are computers in the list to choose from.
    virtual void say(Say what,const LastComputer& computer,bool listed)=0;
    virtual void tickIn(double seconds)=0; // Report tick() that much later, whatever is on top by then.
    virtual void search()=0;               // Look for services on the network (again).
    virtual void link(const std::string& id)=0;
    virtual void catchDesktop()=0;
};
class ComputersScreen {
public:
    ComputersScreen(LastComputerStore& store,ComputersHands& hands):relink_(store),hands_(hands){}
    // The screen opened (its view is loaded and not shown yet).
    void opened(double t){look(t);opening_=true;}
    // Its view is in the window with no page on top: it opened, or the page over it closed.
    void cameIntoView(double t) {
        covered_=false;
        if(away_)return; // iOS lets a page go while the app is left; active() comes.
        if(!opening_ || !relink_.looking())lookAgain(t);
        else {hands_.search();linkListed();} // Opened a moment ago: that look goes on.
        opening_=false;
    }
    // Another page is on top of it, or it goes.
    void covered(){covered_=true;}
    // The Home button, another app: the link closes, or, STOPPING, goes on until the computer was told that its session ends.
    void left(bool stopping){away_=true;stopping_=stopping;relink_.stop();}
    // The app is active: the person came back, or only an alert or Control Centre went.
    void active(double t) {
        const bool back=away_;away_=false;
        if(covered_)return; // cameIntoView() comes when the page on top closes.
        if(back)lookAgain(t);else hands_.search();
    }
    // The link is over and the list is empty (the services are looked for anew).
    void closed(){linked_=stopping_=false;list_.clear();}
    // The session left behind ended and the computer was told: only now is there no link.
    void stopped(double t){if(!away_ && !covered_)lookAgain(t);}
    // The person's Disconnect, or Done.
    void disconnected(){relink_.stop();}
    // KDE Connect's identity on the phone could not be read (KIND, whose sentence the glue has): nothing can be linked.
    void noIdentity(LinkFailure kind){identity_=kind;failed({},kind);}
    void searchFailed(){failed({},LinkFailure::Network);}
    // Computer ID is on the network, or no longer.
    void found(const std::string& id) {
        list_.insert(id);
        if(!linked_ && inView() && relink_.found(id)){hands_.link(id);return;}
        if(!linked_ && !relink_.looking())hands_.say(Say::Choose,{},true);
    }
    void lost(const std::string& id){list_.erase(id);}
    void tapped(const std::string& id){hands_.link(id);}
    // A link to computer ID began: its thread runs. True: a Catch waited for it.
    bool linkBegan(const std::string& id){linked_=true;stopping_=false;return relink_.linking(id);}
    // It proved who it is and is trusted.
    void linkMade(const LastComputer& computer){relink_.linked(computer);}
    // It could not begin (another link, if there is one, lives on), or it ended.
    void linkRefused(const std::string& id,LinkFailure kind){failed(id,kind);}
    void linkFailed(const std::string& id,LinkFailure kind){linked_=stopping_=false;failed(id,kind);}
    void catchPressed(double t) {
        if(linked_ && !stopping_){hands_.catchDesktop();return;}
        if(identity_){failed({},*identity_);return;}
        if(const auto last=relink_.looking()) { // The status may have said something else meanwhile.
            relink_.catchWaits();hands_.say(Say::Looking,*last,!list_.empty());return;
        }
        if(!look(t)){hands_.say(Say::PairFirst,{},!list_.empty());return;}
        relink_.catchWaits();hands_.search();linkListed();
    }
    void tick(double t){if(const auto gone=relink_.notFound(t))hands_.say(Say::NotFound,*gone,!list_.empty());}
private:
    Relink relink_;
    ComputersHands& hands_;
    std::set<std::string> list_;
    std::optional<LinkFailure> identity_;
    // LINKED: a link's thread runs. STOPPING: the one the app was left with, which only ends its session.
    bool opening_=false,covered_=true,away_=false,linked_=false,stopping_=false;
    bool inView() const {return !covered_ && !away_;}
    bool look(double t) {
        const auto last=identity_?std::nullopt:relink_.look(t);
        if(!last)return false;
        hands_.say(Say::Looking,*last,!list_.empty());hands_.tickIn(Relink::LookSeconds+0.1);
        return true;
    }
    void lookAgain(double t) {
        const bool looks=(!linked_ || stopping_) && look(t);
        hands_.search();
        if(looks)linkListed();
    }
    // The one looked for is in the list already.
    void linkListed() {
        const auto last=relink_.looking();
        if(last && !linked_ && list_.count(last->id))hands_.link(last->id);
    }
    void failed(const std::string& id,LinkFailure kind) {
        relink_.stop();
        if(kind==LinkFailure::PairingGone)relink_.untrusted(id);
        hands_.say(kind==LinkFailure::PairingGone || kind==LinkFailure::NoIdentity?Say::PairInKdeConnect:Say::Reason,{},!list_.empty());
    }
};
}
