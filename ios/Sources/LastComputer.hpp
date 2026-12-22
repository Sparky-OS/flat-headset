// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <optional>
#include <string>
#include <utility>
// The computer the phone was last linked to, linked again by itself (row 762i, continuation 16, settled point 1), apart from
// UIKit so the host's tests drive the code the app runs. Until then it was a variable of the running app, so after iOS had ended
// the app the list waited for a tap and Catch answered that the computer is not paired.
// Kept across starts, in the app's own settings (STORE; Computers.mm keeps it in NSUserDefaults): the identity the computer
// announces (its KDE Connect id) and the name it announced with it, which the status says while it is looked for. Never a
// password, a pin or a certificate: trust stays KDE Connect's and is read at every link. It is linked without a tap each time
// the Computers screen opens (a plain start and the quick action alike) and each time the person comes back to the app; not
// after the person pressed Disconnect, until the next of these. A computer whose pairing is gone is forgotten.
// A Catch pressed while it is looked for, or while its link is being made, waits for the link; so the acts the band names
// (leave the app, the icon, iStereoVR, Catch) work however fast a person makes them.
namespace flatheadset {
struct LastComputer { std::string id,name; };
class LastComputerStore {
public:
    virtual ~LastComputerStore()=default;
    virtual LastComputer load()=0; // An empty id: none.
    virtual void save(const LastComputer& computer)=0;
    virtual void clear()=0;
};
class Relink {
public:
    // How long the status says that it looks for the computer, before it says that it was not found (ours, not measured on his
    // network). One found later is still linked by itself, without a Catch.
    static constexpr double LookSeconds=10;
    explicit Relink(LastComputerStore& store):store_(store){}
    // The Computers screen opened, or the person came back to the app, at T (seconds on a steady clock). The computer that is
    // looked for now, or none.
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
    void untrusted(const std::string& id){if(store_.load().id==id){store_.clear();wanted_=catch_=false;}}
    // The person pressed Disconnect, left the app or closed the screen, or the screen says something else that went wrong.
    void stop(){wanted_=catch_=false;}
    // Catch was pressed with no link: true when it waits for the computer looked for.
    bool catchWaits(){if(looking())catch_=true;return catch_;}
private:
    LastComputerStore& store_;
    bool wanted_=false,said_=false,catch_=false;
    double until_=0;
};
}
