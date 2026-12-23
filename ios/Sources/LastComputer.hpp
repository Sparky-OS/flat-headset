// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <exception>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "../Session/SessionControl.hpp"
// The computer the phone was last linked to, linked again by itself (row 762i, continuation 16, settled point 1), and what the
// Computers screen does about it (continuations 17 and 18), apart from UIKit so the host's tests drive the code the app runs. Until continuation 16 it was a variable of the running app, so after iOS had ended the app the list waited for a
// tap and Catch answered that the computer is not paired.
// Kept across starts, in the app's own settings (STORE; Computers.mm keeps it in NSUserDefaults): the identity the computer
// announces (its KDE Connect id) and the name it announced with it, which the status says while it is looked for. Never a
// password, a pin or a certificate: trust stays KDE Connect's and is read at every link.
// ComputersScreen decides, from what Computers.mm reports, and Computers.mm (ComputersHands) does it, each without a condition of
// its own. The rules:
//   In view: the screen's view is in a window, no other page is on top of it, and the app was not left. A link by itself begins
//   only then, because the link reads the screen it is shown on. A computer found at another moment stays in the list.
//   Each time the screen comes into view (it opens; a page over it closes; the person comes back to the app) KDE Connect's
//   identity is read, the last computer is looked for, and one already in the list is linked at once. Not while a link lives.
//   Without an identity nothing is looked for. A Catch reads it again; once it is there, the search starts and that Catch waits.
//   What says that it is looked for ends after LookSeconds, whatever is on top by then.
//   Catch with no link looks again, and waits: for the computer to be found, or for its link. It says to pair only when there is no
//   last computer.
//   Each announcement of a computer is kept with its addresses while the search it was seen in lasts, and a link tries them all.
//   After a link to the last computer failed, the next announcement of it links it again.
//   The sentence of a failure stands until the person acts on this screen or a link begins. So does the reason of a Catch that was
//   refused: the link's own "Paired. Tap Catch" does not take its place (continuation 19).
//   A computer is called what it said when it proved itself; the name on the network is anybody's, and shows only for a computer
//   never linked. An address that answered with another identity is not tried again by itself in the same search (continuation 19).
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
    // The name computer ID had when it was linked last, or none; kept for each computer ever linked, until its pairing is gone.
    virtual std::string nameOf(const std::string& id)=0;
    virtual void setName(const std::string& id,const std::string& name)=0; // An empty name: forgotten.
};
// Why a link was refused or ended. PairingGone: the phone holds no pin for the computer, or the computer says that it is not
// paired or asks to pair. NoIdentity: KDE Connect has no identity on the phone yet. Unreadable: the keychain does not answer now and
// may at the next Catch. SeveralIdentities, Keychain: it answered with something no new Catch changes.
// PairingChanged: KDE Connect's own identity or its pin of the computer is another than the link began with. OtherIdentity: what
// answered at the computer's addresses holds another certificate than that pin. Viewer: the viewer profile was refused. Network:
// nothing answered. BrokeOff: something took the connection at the computer's address and did not finish the link. Session: a link that
// was made ended by an error. NoSearch, SearchRefused: Bonjour did not start, and in the second case iOS says that its policy denied it.
enum class LinkFailure { PairingGone, NoIdentity, Unreadable, SeveralIdentities, Keychain, PairingChanged, OtherIdentity, Viewer, Network, BrokeOff, Session, NoSearch, SearchRefused };
// An exception that knows its kind; any other is what its catcher says it was.
struct LinkRefusal : std::runtime_error {
    LinkFailure kind;
    std::vector<std::string> strangers; // With OtherIdentity: the addresses that answered so.
    LinkRefusal(LinkFailure k,const std::string& reason):std::runtime_error(reason),kind(k){}
};
inline LinkFailure failureOf(const std::exception& error,LinkFailure otherwise) {
    const auto* refusal=dynamic_cast<const LinkRefusal*>(&error);
    return refusal?refusal->kind:otherwise;
}
// What a failure's line in the log begins with; the reason follows in the program's words.
inline std::string failureLog(LinkFailure kind,const std::string& reason) {
    return std::string(kind==LinkFailure::PairingGone?"pairing is missing: ":kind==LinkFailure::Session?"the link that was made ended by an error: ":"the link to the computer failed: ")+reason;
}
// What the keychain was asked for, and what its answer means (STATUS: Security's OSStatus). Only "no such item" is an identity or a
// pairing that is not there, and only "interaction not allowed" (Apple: "Interaction with the Security Server is not allowed.") is one
// that may be read a moment later; every other error stays what it is however often it is asked. Group: the app's own access.
enum class KeychainItem { Identity, Pairing, Group };
inline constexpr long KeychainSuccess=0,KeychainItemNotFound=-25300,KeychainNotNow=-25308; // errSecSuccess, errSecItemNotFound, errSecInteractionNotAllowed (Computers.mm asserts them).
inline void requireKeychain(KeychainItem item,long status) {
    if(status==KeychainSuccess)return;
    const bool identity=item==KeychainItem::Identity;
    if(item==KeychainItem::Group)throw LinkRefusal(status==KeychainNotNow?LinkFailure::Unreadable:LinkFailure::Keychain,"the keychain group shared with KDE Connect: keychain "+std::to_string(status));
    if(status==KeychainItemNotFound)throw identity?LinkRefusal(LinkFailure::NoIdentity,"KDE Connect has no identity on this phone")
        :LinkRefusal(LinkFailure::PairingGone,"KDE Connect holds no pairing with this computer");
    throw LinkRefusal(status==KeychainNotNow?LinkFailure::Unreadable:LinkFailure::Keychain,std::string(identity?"KDE Connect's identity":"KDE Connect's pairing")+" cannot be read: keychain "+std::to_string(status));
}
// KDE Connect keeps one identity on a phone; which of several is the one the computers know, nothing tells.
inline void requireOneIdentity(unsigned long count) {
    if(!count)throw LinkRefusal(LinkFailure::NoIdentity,"KDE Connect has no identity on this phone");
    if(count!=1)throw LinkRefusal(LinkFailure::SeveralIdentities,"the keychain holds "+std::to_string(count)+" KDE Connect identities");
}
// What a service on the network says about itself, read as a computer; none when it is not one to list: no identity, the phone's OWN,
// another version of the protocol than 8, no address, or a port KDE Connect does not use. A name that is missing, longer than 128
// characters or holds a control character is its identity. Texts are UTF-8.
inline std::optional<LastComputer> announced(const std::string& id,const std::string& version,const std::string& name,std::size_t addresses,long port,const std::string& own) {
    if(id.empty() || id==own || version!="8" || !addresses || port<1716 || port>1764)return {};
    std::size_t length=0;bool plain=!name.empty();
    for(std::size_t i=0;i<name.size();++i) {
        const auto c=static_cast<unsigned char>(name[i]);
        if((c&0xC0)!=0x80)++length;
        if(c<0x20 || c==0x7F || (c==0xC2 && i+1<name.size() && static_cast<unsigned char>(name[i+1])<0xA0))plain=false; // C0, delete, C1.
    }
    return LastComputer{id,plain && length<=128?name:id};
}
// The computer is reached at the first of ADDRESSES where CONNECT gives a connection and PROVE does not throw: the pin decides who
// the computer is, never who announced last. FORGET closes a connection that was not it. Anything that answered with another
// identity is told when none was the computer; otherwise that something took a connection and did not finish it, with its reason, or that
// nothing answered. Returns early when CANCELED.
inline void reachComputer(const std::vector<std::string>& addresses,const std::function<bool(const std::string&)>& connect,
                          const std::function<void()>& prove,const std::function<void()>& forget,const std::function<bool()>& canceled) {
    std::optional<LinkRefusal> other,broke;
    for(const auto& address:addresses) {
        if(canceled())return;
        if(!connect(address))continue;
        try {prove();return;}
        catch(const LinkRefusal& refusal) {
            if(refusal.kind!=LinkFailure::OtherIdentity)throw;
            if(!other)other=refusal;
            other->strangers.push_back(address);
        }
        catch(const std::exception& error){broke=LinkRefusal(LinkFailure::BrokeOff,error.what());}
        forget();
    }
    if(other)throw *other;
    if(broke)throw *broke;
    throw LinkRefusal(LinkFailure::Network,"No address of the computer answered");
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
    bool wanted() const {return wanted_;} // It would be linked by itself, said or not.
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
    void linked(const LastComputer& computer){if(!computer.id.empty()){store_.save(computer);store_.setName(computer.id,computer.name);}}
    // Its pairing was removed, on the phone or by the computer.
    void untrusted(const std::string& id){if(store_.load().id==id)store_.clear();store_.setName(id,{});}
    // What COMPUTER is called: the name it proved itself with, or, never linked, the one it announces.
    LastComputer called(LastComputer computer) const {
        const auto last=store_.load();const std::string proved=last.id==computer.id && !last.name.empty()?last.name:store_.nameOf(computer.id);
        if(!proved.empty())computer.name=proved;
        return computer;
    }
    // It is the one to link, looked for or not.
    bool isLast(const std::string& id) const {return !id.empty() && store_.load().id==id;}
    LastComputer last() const {return store_.load();}
    // The person pressed Disconnect, left the app or closed the screen, or the screen says something else that went wrong.
    void stop(){wanted_=catch_=false;}
    // Catch was pressed with no link: true when it waits for the computer looked for.
    bool catchWaits(){if(looking())catch_=true;return catch_;}
private:
    LastComputerStore& store_;
    bool wanted_=false,said_=false,catch_=false;
    double until_=0;
};
// What the screen's status says. Viewer, CatchRefused: the viewer's or the Catch's own sentence, which the glue has. The others have
// one sentence each.
enum class Say { Looking, NotFound, Choose, Connecting, PairFirst, PairInKdeConnect, NoAnswer, BrokeOff, NoSearch, SearchRefused, OtherIdentity, PairingChanged, Unreadable, SeveralIdentities, Keychain, LinkEnded, Session, Viewer, CatchRefused };
inline Say sayOf(LinkFailure kind) {
    switch(kind) {
        case LinkFailure::PairingGone: case LinkFailure::NoIdentity:return Say::PairInKdeConnect;
        case LinkFailure::Unreadable:return Say::Unreadable;
        case LinkFailure::SeveralIdentities:return Say::SeveralIdentities;
        case LinkFailure::Keychain:return Say::Keychain;
        case LinkFailure::BrokeOff:return Say::BrokeOff;
        case LinkFailure::NoSearch:return Say::NoSearch;
        case LinkFailure::SearchRefused:return Say::SearchRefused;
        case LinkFailure::PairingChanged:return Say::PairingChanged;
        case LinkFailure::OtherIdentity:return Say::OtherIdentity;
        case LinkFailure::Viewer:return Say::Viewer;
        case LinkFailure::Network:return Say::NoAnswer;
        case LinkFailure::Session:break;
    }
    return Say::Session;
}
// Bonjour's own word that iOS's policy denied it. Apple, TN3179: "If you're using Bonjour, check whether your operation is waiting with
// the kDNSServiceErr_PolicyDenied (-65570) error." No other number says so.
inline constexpr long BonjourPolicyDenied=-65570;
inline LinkFailure searchFailure(long error){return error==BonjourPolicyDenied?LinkFailure::SearchRefused:LinkFailure::NoSearch;}
// The desktop is asked for or shown: from the Catch until an answer that ends it.
inline bool desktopUnderWay(SessionStatus s) {
    return s==SessionStatus::Asking || s==SessionStatus::Waiting || s==SessionStatus::Permission || s==SessionStatus::Starting || s==SessionStatus::Connecting || s==SessionStatus::Connected;
}
// What the screen does with a new status of the desktop session. TEXT: the status's own sentence, the failure's by its kind, or why HEVC
// could not be used, which is offered again as a question. SAY: it becomes the status line. OPEN: the desktop's page opens. ENDS: on
// that page the status is its last; FAILED: and it ended otherwise than by a stop.
struct SessionView { enum class Text { Status, Failure, Hevc } text=Text::Status;bool say=true,open=false,ends=true,failed=false; };
// How the screen stands, for what it draws (ComputersPage.hpp). LINK: one lives, with LINKED; MADE: that computer proved itself. LOOKING:
// the last computer is looked for, or would be linked by itself. UNDERWAY: a desktop is asked for or shown.
struct ComputersState { std::vector<LastComputer> computers;LastComputer linked;bool link=false,made=false,looking=false,underWay=false; };
// What the Computers screen does when it is told to (Computers.mm; the test's stand-in).
struct ComputersHands {
    virtual ~ComputersHands()=default;
    // COMPUTER: the one the sentence is about, or empty. LISTED: there are computers in the list to choose from.
    virtual void say(Say what,const LastComputer& computer,bool listed)=0;
    virtual void tickIn(double seconds)=0; // Report tick() that much later, whatever is on top by then.
    virtual void readIdentity()=0;         // Read KDE Connect's identity and report identityHeld() or noIdentity().
    virtual void search()=0;               // Look for services on the network (again).
    virtual void changed()=0;              // Draw state() again.
    virtual void link(const LastComputer& computer,const std::vector<std::string>& addresses)=0; // Try them in this order.
    virtual bool catchDesktop()=0;         // Ask the link that lives for the desktop. False: refused, its reason is what CatchRefused says.
    virtual void stopDesktop()=0;          // End the desktop asked for or shown; the link lives on.
    virtual void leftLinkClosed()=0;       // The link the app was left with is over: end it here, and report stopped().
    virtual void disconnect()=0;           // End the link and report closed().
    virtual void closeQuestions()=0;       // Those this screen itself has open; a page above it keeps its own.
    virtual void openViewerMenu()=0;
};
class ComputersScreen {
public:
    ComputersScreen(LastComputerStore& store,ComputersHands& hands):relink_(store),hands_(hands){}
    // The list, in the order the computers were found.
    std::vector<LastComputer> computers() const {std::vector<LastComputer> all;for(const auto& c:list_)all.push_back(c.computer);return all;}
    ComputersState state() const {
        ComputersState s;s.computers=computers();s.link=live();s.made=s.link && made_;s.looking=relink_.wanted() || !retry_.empty();s.underWay=s.link && desktop_;
        if(s.link)s.linked=calledInList(linking_);
        return s;
    }
    // The screen opened (its view is loaded and not shown yet).
    void opened(double t){look(t);opening_=true;readIdentity();}
    // Its view is in the window with no page on top: it opened, or the page over it closed.
    void cameIntoView(double t) {
        covered_=false;
        if(away_)return; // iOS lets a page go while the app is left; active() comes.
        const bool first=opening_;opening_=false;
        if(!first)readIdentity(); // Read a moment ago as it opened.
        if(first && relink_.looking()){search();linkListed();} // That look goes on.
        else lookAgain(t);
    }
    // Another page is on top of it, or (GONE) the screen itself goes and with it its link.
    void covered(bool gone){covered_=true;catchAsked_=false;if(gone)hands_.disconnect();}
    // The Home button, another app. True: a desktop was asked for on the link, which goes on until the computer was told that it ends
    // (stopped() or linkFailed() comes). False: the link closes.
    bool left(){away_=true;stopping_=linked_ && made_ && desktop_;stop();return stopping_;}
    // The app is active: the person came back, or only an alert (iOS's question about the local network) or Control Centre went.
    void active(double t) {
        const bool back=away_;away_=false;
        if(covered_)return; // cameIntoView() comes when the page on top closes.
        if(back){readIdentity();lookAgain(t);}else search();
    }
    // The link is over and the list is empty (the services are looked for anew).
    void closed(){linked_=stopping_=newer_=desktop_=refused_=false;stands_.reset();list_.clear();hands_.changed();if(!covered_)hands_.closeQuestions();}
    // The session left behind ended and the computer was told: only now is there no link.
    void stopped(double t){if(inView())lookAgain(t);}
    // The person's Disconnect, or Done.
    void disconnected(){stop();}
    // KDE Connect's identity on the phone was read. The first time only the search waited for it; after one that was missing the last
    // computer is looked for, and a Catch that asked for it waits.
    void identityHeld(double t) {
        const bool missing=identity_==Held::No,known=identity_==Held::Yes,asked=std::exchange(catchAsked_,false);
        reading_=false;identity_=Held::Yes;
        if(known || !inView())return;
        if(missing && !live()) {
            stands_.reset();
            if(!look(t))say(asked?Say::PairFirst:Say::Choose);
            else if(asked)relink_.catchWaits();
        }
        search();linkListed();
    }
    // It could not be (KIND): nothing can be linked until it is read again. A link that lives reads it by itself. A keychain that
    // does not answer once about an identity held before takes nothing away: each link asks it again and tells its answer.
    void noIdentity(LinkFailure kind) {
        reading_=false;
        if(kind==LinkFailure::Unreadable && identity_==Held::Yes)return;
        catchAsked_=false;identity_=Held::No;
        if(!live())failed({},sayOf(kind),kind);
    }
    // ERROR: NSNetServicesErrorCode.
    void searchFailed(long error){const auto kind=searchFailure(error);if(!live())failed({},sayOf(kind),kind);}
    // SERVICE on the network announces COMPUTER at ADDRESSES: a new one, or one known already.
    void found(const std::string& service,const LastComputer& computer,const std::vector<std::string>& addresses) {
        const bool empty=list_.empty();
        auto c=std::find_if(list_.begin(),list_.end(),[&](const Listed& l){return l.computer.id==computer.id;});
        if(c==list_.end())c=list_.insert(list_.end(),{computer,{}});
        // The newest first. What an earlier search saw goes once this one sees the computer; what this one saw stays, so nobody
        // who announces the same identity takes the computer's own addresses away.
        c->computer=relink_.called(computer);
        auto& seen=c->seen;seen.erase(std::remove_if(seen.begin(),seen.end(),[&](const Announcement& a){return a.search!=search_ || (a.service==service && a.addresses==addresses);}),seen.end());
        seen.insert(seen.begin(),{service,addresses,search_});
        hands_.changed();
        if(linked_) { // An address the link being made does not know.
            if(!made_ && !stopping_ && computer.id==linking_)for(const auto& a:addresses)newer_=newer_ || std::find(tried_.begin(),tried_.end(),a)==tried_.end();
            return;
        }
        const bool news=std::any_of(addresses.begin(),addresses.end(),[&](const std::string& a){return !in(strangers_,a);});
        if(news && inView() && (relink_.found(computer.id) || computer.id==retry_) && link(computer.id))return;
        if(relink_.looking())return;
        if(!stands_)say(Say::Choose);
        else if(*stands_==Say::NotFound && empty)say(Say::NotFound,relink_.last()); // With the list to choose from.
    }
    // SERVICE is no longer on the network.
    void lost(const std::string& service) {
        for(auto& c:list_)c.seen.erase(std::remove_if(c.seen.begin(),c.seen.end(),[&](const Announcement& a){return a.service==service;}),c.seen.end());
        list_.erase(std::remove_if(list_.begin(),list_.end(),[](const Listed& c){return c.seen.empty();}),list_.end());
        hands_.changed();
    }
    void tapped(const std::string& id){stands_.reset();strangers_.clear();link(id);}
    // A link to computer ID began: its thread runs. A Catch that waited for it is done on it.
    void linkBegan(const std::string& id) {
        const bool waited=relink_.linking(id);
        linked_=true;stopping_=made_=newer_=desktop_=refused_=false;linking_=id;retry_.clear();stands_.reset();
        catchOnLink_=waited || std::exchange(catchAgain_,false);
        say(Say::Connecting);
        if(catchOnLink_)catchNow();
    }
    // It proved who it is and is trusted.
    void linkMade(const LastComputer& computer) {
        made_=true;catchOnLink_=false;relink_.linked(computer);
        for(auto& c:list_)c.computer=relink_.called(c.computer);
        hands_.changed();
    }
    // The desktop session's status. HEVC: it failed because HEVC could not be used. PICTURES: it has some to show. SHOWN: its page is
    // open. ONTOP: this screen is.
    SessionView sessionChanged(SessionStatus status,bool hevc,bool pictures,bool shown,bool onTop) {
        const bool running=status==SessionStatus::Connecting || status==SessionStatus::Connected;
        if(status!=SessionStatus::Idle)desktop_=desktopUnderWay(status);
        const auto text=status!=SessionStatus::Failed?SessionView::Text::Status:hevc?SessionView::Text::Hevc:SessionView::Text::Failure;
        return {text,!(refused_ && status==SessionStatus::Idle),running && pictures && !shown && onTop,!running,!desktopUnderWay(status) && status!=SessionStatus::Idle && status!=SessionStatus::Stopped};
    }
    // It could not begin (another link, if there is one, lives on), or it ended.
    void linkRefused(const std::string& id,LinkFailure kind){catchAgain_=false;failed(id,sayOf(kind),kind);}
    // STRANGERS: its addresses where another identity answered.
    void linkFailed(const std::string& id,LinkFailure kind,const std::vector<std::string>& strangers={}) {
        // The app was left and the computer could not be told: as after a stop it was told of, the link is over.
        if(stopping_){if(kind==LinkFailure::PairingGone)relink_.untrusted(id);hands_.leftLinkClosed();return;}
        strangers_.insert(strangers_.end(),strangers.begin(),strangers.end());
        const bool newer=std::exchange(newer_,false),desktop=std::exchange(desktop_,false);
        linked_=refused_=false;
        // The computer announced another address meanwhile: that one is tried before anything is said.
        if(newer && inView() && (kind==LinkFailure::Network || kind==LinkFailure::BrokeOff || kind==LinkFailure::OtherIdentity)){catchAgain_=catchOnLink_;if(link(id))return;}
        catchAgain_=false;
        failed(id,kind==LinkFailure::Session && !desktop?Say::LinkEnded:sayOf(kind),kind);
    }
    void catchPressed(double t) {
        if(live()){catchOnLink_=!made_;catchNow();return;}
        stands_.reset();strangers_.clear();
        if(identity_==Held::No){catchAsked_=true;readIdentity();return;} // Its answer is this Catch's.
        if(const auto last=relink_.looking()) { // The status may have said something else meanwhile.
            relink_.catchWaits();say(Say::Looking,*last);return;
        }
        if(!look(t)){say(Say::PairFirst);return;}
        relink_.catchWaits();search();linkListed();
    }
    // The button at the foot: Stop while a desktop is asked for or shown, else Catch. Stopped before the link was made, nothing is under
    // way any more.
    void mainPressed(double t) {
        if(!state().underWay){catchPressed(t);return;}
        if(!made_){desktop_=catchOnLink_=false;hands_.changed();}
        hands_.stopDesktop();
    }
    // The person pulled the list down: looked again on the network. No link begins by itself for it after Disconnect.
    void refreshed() {
        if(identity_==Held::No){readIdentity();return;}
        if(!linked_ && !relink_.looking())say(Say::Choose);
        search();
    }
    // The viewer is the link's, so its menu opens only without one; the page says so under the row.
    void viewerPressed() {
        if(linked_)return;
        if(stands_)say(Say::Choose);
        hands_.openViewerMenu();
    }
    void tick(double t){if(const auto gone=relink_.notFound(t))say(Say::NotFound,*gone);}
private:
    struct Announcement { std::string service;std::vector<std::string> addresses;long search; };
    struct Listed { LastComputer computer;std::vector<Announcement> seen; };
    enum class Held { Unknown, Yes, No };
    Relink relink_;
    ComputersHands& hands_;
    std::vector<Listed> list_;
    Held identity_=Held::Unknown;
    std::optional<Say> stands_; // The sentence of a failure, until the person acts.
    // LINKING, TRIED: the computer of the link that lives or lived last, and its addresses. RETRY: the last computer, whose link failed.
    std::string linking_,retry_;
    std::vector<std::string> tried_;
    std::vector<std::string> strangers_; // Where another identity answered in this search: not tried again without the person.
    long search_=0;
    // LINKED: a link's thread runs. MADE: it proved itself. STOPPING: the one the app was left with, which only ends its session.
    // NEWER: its computer announced an address it does not know. CATCHASKED: a Catch waits for the identity. CATCHONLINK: one was
    // given to a link not made yet; CATCHAGAIN: the link begun next takes it over. DESKTOP: one was asked for on this link and has not
    // ended. REFUSED: the last Catch on it was refused, and its reason stands.
    bool opening_=false,covered_=true,away_=false,linked_=false,made_=false,stopping_=false,reading_=false,newer_=false;
    bool catchAsked_=false,catchOnLink_=false,catchAgain_=false,desktop_=false,refused_=false;
    LastComputer calledInList(const std::string& id) const {
        for(const auto& c:list_)if(c.computer.id==id)return c.computer;
        return relink_.called({id,id});
    }
    static bool in(const std::vector<std::string>& all,const std::string& one){return std::find(all.begin(),all.end(),one)!=all.end();}
    bool inView() const {return !covered_ && !away_;}
    bool live() const {return linked_ && !stopping_;}
    void say(Say what,const LastComputer& computer={}) {
        const bool failure=what!=Say::Looking && what!=Say::Choose && what!=Say::Connecting;
        stands_=failure?std::optional<Say>(what):std::nullopt;
        hands_.say(what,computer,!list_.empty());
    }
    void catchNow(){refused_=!hands_.catchDesktop();if(refused_)say(Say::CatchRefused);else{desktop_=true;hands_.changed();}}
    void readIdentity(){if(reading_)return;reading_=true;hands_.readIdentity();}
    void search(){if(identity_==Held::Yes && inView()){++search_;strangers_.clear();hands_.search();}}
    void stop(){relink_.stop();retry_.clear();catchAsked_=catchAgain_=false;}
    bool look(double t) {
        const auto last=identity_==Held::No?std::nullopt:relink_.look(t);
        if(!last)return false;
        say(Say::Looking,*last);hands_.tickIn(Relink::LookSeconds+0.1);
        return true;
    }
    void lookAgain(double t) {
        stands_.reset();
        const bool looks=!live() && look(t);
        search();
        if(looks)linkListed();
    }
    // The one looked for is in the list already.
    void linkListed(){if(const auto last=relink_.looking();last && !linked_)link(last->id);}
    // False: it is no longer in the list, or only strangers answered where it is.
    bool link(const std::string& id) {
        const auto c=std::find_if(list_.begin(),list_.end(),[&](const Listed& l){return l.computer.id==id;});
        if(c==list_.end())return false;
        std::vector<std::string> addresses;
        for(const auto& a:c->seen)for(const auto& address:a.addresses)if(!in(addresses,address) && !in(strangers_,address))addresses.push_back(address);
        if(addresses.empty())return false;
        const LastComputer computer=c->computer;tried_=addresses;
        hands_.link(computer,addresses);return true;
    }
    void failed(const std::string& id,Say what,LinkFailure kind) {
        const bool computers=kind==LinkFailure::Network || kind==LinkFailure::BrokeOff || kind==LinkFailure::OtherIdentity || kind==LinkFailure::PairingChanged || kind==LinkFailure::Session;
        relink_.stop();retry_=computers && relink_.isLast(id)?id:std::string();
        if(kind==LinkFailure::PairingGone)relink_.untrusted(id);
        say(what,calledInList(id));
    }
};
}
