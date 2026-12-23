// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "LastComputer.hpp"
#include <algorithm>
#include <vector>
// What the Computers page draws (row 762i, continuation 19; the look approved on 2026-12-22), apart from UIKit: each state it can be
// in, its sections and rows, and the one button at its foot. Computers.mm draws what it is given. The rules:
//   One place says how things stand: the row of the computer the link is with, while the link goes well; a card above the list for a
//   pairing that is missing and for a failure; else the first line of the list. Under a failure's card the row of a link that still
//   lives says that Catch asks again.
//   The button at the foot is Catch, or Stop while a desktop is asked for or shown. Catch is always offered: with no link it looks for
//   the computer and waits, and it reads KDE Connect's identity again.
//   Disconnect stands while a link lives and while the last computer is looked for.
namespace flatheadset {
// How things stand. Working: something goes on. Paired: a link lives and waits for Catch. Pairing: it is missing. Told: it is said, and
// nothing is wrong with the app. DONE: how far the way to the desktop is, from 0 to 1; under 0, nothing measures it.
struct StatusLine { enum class Kind { Working, Paired, Pairing, Failure, Told } kind=Kind::Working;double done=-1; };
// LISTED: there are computers to choose from.
inline StatusLine lineOf(Say what,bool listed) {
    using K=StatusLine::Kind;
    switch(what) {
        case Say::Looking: case Say::Connecting:return {K::Working};
        case Say::Choose:return {listed?K::Told:K::Working};
        case Say::NotFound:return {K::Told};
        case Say::PairFirst: case Say::PairInKdeConnect:return {K::Pairing};
        case Say::NoAnswer: case Say::BrokeOff: case Say::NoSearch: case Say::SearchRefused: case Say::OtherIdentity: case Say::PairingChanged: case Say::Unreadable:
        case Say::SeveralIdentities: case Say::Keychain: case Say::LinkEnded: case Say::Session: case Say::Viewer: case Say::CatchRefused:break;
    }
    return {K::Failure};
}
// The steps are the order in which a desktop comes; the shares of the bar are ours, not times.
inline StatusLine lineOf(SessionStatus status) {
    using K=StatusLine::Kind;
    switch(status) {
        case SessionStatus::Idle:return {K::Paired};
        case SessionStatus::Asking:return {K::Working,0.15};
        case SessionStatus::Waiting:return {K::Working,0.3};
        case SessionStatus::Permission:return {K::Working,0.45};
        case SessionStatus::Starting:return {K::Working,0.6};
        case SessionStatus::Connecting:return {K::Working,0.8};
        case SessionStatus::Connected:return {K::Working,1};
        case SessionStatus::Stopped:return {K::Told};
        case SessionStatus::Untrusted:return {K::Pairing};
        case SessionStatus::Refused: case SessionStatus::Invalid: case SessionStatus::Certificate: case SessionStatus::Failed: case SessionStatus::Timeout:
        case SessionStatus::NoAnswer: case SessionStatus::Unavailable:break;
    }
    return {K::Failure};
}
struct PageRow {
    // Status: the line that says how things stand, on its own. The others say it only with SAYS.
    enum class Kind { Mode, Pairing, Failure, Status, Computer, Viewer, Codec } kind;
    LastComputer computer{};
    // BUSY: something goes on. LINKED: the computer proved itself on the link that lives. READY: it is, and no desktop is under way.
    bool says=false,busy=false,linked=false,ready=false;
    double done=-1;
};
struct PageSection { enum class Heading { None, Computers, Setup } heading=Heading::None;std::vector<PageRow> rows; };
struct ComputersPage {
    std::vector<PageSection> sections;
    bool stop=false,disconnect=false,viewerLocked=false; // STOP: the button at the foot is Stop. VIEWERLOCKED: the viewer is the link's.
};
inline ComputersPage pageOf(const StatusLine& line,const ComputersState& state) {
    using K=StatusLine::Kind;using R=PageRow::Kind;using H=PageSection::Heading;
    ComputersPage page;page.stop=state.underWay;page.disconnect=state.link || state.looking;page.viewerLocked=state.link;
    page.sections.push_back({H::None,{{R::Mode}}});
    if(line.kind==K::Pairing || line.kind==K::Failure)page.sections.push_back({H::None,{{line.kind==K::Pairing?R::Pairing:R::Failure,{},true}}});
    PageSection list{H::Computers,{}};
    const bool card=line.kind==K::Pairing || line.kind==K::Failure,onLink=state.link && !card,busy=line.kind==K::Working;
    const bool listed=std::any_of(state.computers.begin(),state.computers.end(),[&](const LastComputer& c){return c.id==state.linked.id;});
    if(!card && !onLink)list.rows.push_back({R::Status,{},true,busy,false,false,line.done});
    const auto row=[&](const LastComputer& c) {
        const bool its=state.link && c.id==state.linked.id;
        list.rows.push_back({R::Computer,c,its && onLink,its && onLink && busy,its && state.made,its && state.made && line.kind==K::Failure && !state.underWay,its && onLink?line.done:-1});
    };
    if(state.link && !listed)row(state.linked); // Its announcement went from the network, the link did not.
    for(const auto& c:state.computers)row(c);
    if(!list.rows.empty())page.sections.push_back(list);
    page.sections.push_back({H::Setup,{{R::Viewer},{R::Codec}}});
    return page;
}
// The button at the foot, on a page of WIDTH x HEIGHT points with the safe area's insets; WANTED: the height its text takes.
struct FootPlace { double x,y,width,height,covered; }; // COVERED: how much of the page's bottom it takes from the list.
inline FootPlace footPlace(double width,double height,double left,double right,double bottom,double wanted) {
    const double h=std::max(50.0,wanted),w=std::min(width-left-right-40,560.0),y=height-std::max(bottom,12.0)-h;
    return {left+(width-left-right-w)/2,y,w,h,height-y+12};
}
}
