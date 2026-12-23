// SPDX-License-Identifier: GPL-3.0-or-later
// What the Computers page draws in each state it can be in (Sources/ComputersPage.hpp; row 762i, continuation 19): one place that says how
// things stand, whatever the state; the button at the foot; which way round the phone is held. Computers.mm draws it, and
// Tests/ComputersGlueTest.mm works it.
#include "../Sources/ComputersPage.hpp"
#include "../Viewer/Turned.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
using namespace flatheadset;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());if(!ok)++failures;}
using K=StatusLine::Kind;using R=PageRow::Kind;using H=PageSection::Heading;
const LastComputer Desk{"a","Workstation"},Other{"b","Laptop"};
// The page in one line: each section's rows, "*" where how things stand is said, "~" busy, "+" linked, "r" ready.
std::string drawn(const ComputersPage& p) {
    std::string s;const char* names[]={"mode","pairing","failure","status","computer","viewer","codec"};
    for(const auto& section:p.sections) {
        s+=section.heading==H::Computers?"Computers(":section.heading==H::Setup?"Setup(":"(";
        for(const auto& r:section.rows){s+=names[static_cast<int>(r.kind)];if(r.kind==R::Computer)s+=" "+r.computer.name;if(r.says)s+="*";if(r.busy)s+="~";if(r.linked)s+="+";if(r.ready)s+="r";s+=&r==&section.rows.back()?"":",";}
        s+=")";
    }
    return s+(p.stop?" Stop":" Catch")+(p.disconnect?" Disconnect":"")+(p.viewerLocked?" locked":"");
}
void is(const std::string& what,const StatusLine& line,const ComputersState& state,const std::string& expected) {
    const auto got=drawn(pageOf(line,state));check(got==expected,what+(got==expected?"":": got "+got+", expected "+expected));
}
const std::string Setup="Setup(viewer,codec)";
}
int main() {
    ComputersState none,found;found.computers={Desk,Other};
    ComputersState looks=none;looks.looking=true;
    ComputersState begins=found;begins.link=true;begins.linked=Desk;
    ComputersState linked=begins;linked.made=true;
    ComputersState asked=linked;asked.underWay=true;
    // The drawings' states, by their numbers.
    is("01 no pairing",lineOf(Say::PairInKdeConnect,false),none,"(mode)(pairing*)"+Setup+" Catch");
    is("02 searching",lineOf(Say::Choose,false),none,"(mode)Computers(status*~)"+Setup+" Catch");
    is("   the last computer is looked for: it can be stopped",lineOf(Say::Looking,false),looks,"(mode)Computers(status*~)"+Setup+" Catch Disconnect");
    is("   found, none linked",lineOf(Say::Choose,true),found,"(mode)Computers(status*,computer Workstation,computer Laptop)"+Setup+" Catch");
    is("   a link is being made",lineOf(Say::Connecting,true),begins,"(mode)Computers(computer Workstation*~,computer Laptop)"+Setup+" Catch Disconnect locked");
    is("03, 04 paired",lineOf(SessionStatus::Idle),linked,"(mode)Computers(computer Workstation*+,computer Laptop)"+Setup+" Catch Disconnect locked");
    is("05 a desktop is on its way",lineOf(SessionStatus::Permission),asked,"(mode)Computers(computer Workstation*~+,computer Laptop)"+Setup+" Stop Disconnect locked");
    is("06 a desktop failed, the link lives",lineOf(SessionStatus::Failed),linked,"(mode)(failure*)Computers(computer Workstation+r,computer Laptop)"+Setup+" Catch Disconnect locked");
    is("   the link failed",lineOf(Say::NoAnswer,true),found,"(mode)(failure*)Computers(computer Workstation,computer Laptop)"+Setup+" Catch");
    is("   the computer asks for its pairing under a link",lineOf(SessionStatus::Untrusted),linked,"(mode)(pairing*)Computers(computer Workstation+,computer Laptop)"+Setup+" Catch Disconnect locked");
    is("   a failure while another desktop is asked for",lineOf(SessionStatus::Failed),asked,"(mode)(failure*)Computers(computer Workstation+,computer Laptop)"+Setup+" Stop Disconnect locked");
    is("   not found",lineOf(Say::NotFound,false),looks,"(mode)Computers(status*)"+Setup+" Catch Disconnect");
    is("   after Disconnect",lineOf(SessionStatus::Stopped),none,"(mode)Computers(status*)"+Setup+" Catch");
    {   // Its announcement went from the network, the link did not.
        ComputersState gone=linked;gone.computers={Other};
        is("   linked to a computer that is no longer listed",lineOf(SessionStatus::Idle),gone,"(mode)Computers(computer Workstation*+,computer Laptop)"+Setup+" Catch Disconnect locked");
    }
    // Every status in every state: said in one place, which is there; and a failure is always a card.
    const Say all[]={Say::Looking,Say::NotFound,Say::Choose,Say::Connecting,Say::PairFirst,Say::PairInKdeConnect,Say::NoAnswer,Say::BrokeOff,Say::NoSearch,Say::SearchRefused,Say::OtherIdentity,Say::PairingChanged,Say::Unreadable,Say::SeveralIdentities,Say::Keychain,Say::LinkEnded,Say::Session,Say::Viewer,Say::CatchRefused};
    const SessionStatus statuses[]={SessionStatus::Untrusted,SessionStatus::Unavailable,SessionStatus::Idle,SessionStatus::Asking,SessionStatus::Waiting,SessionStatus::Permission,SessionStatus::Starting,SessionStatus::Connecting,SessionStatus::Connected,SessionStatus::Refused,SessionStatus::Invalid,SessionStatus::Certificate,SessionStatus::Failed,SessionStatus::Timeout,SessionStatus::NoAnswer,SessionStatus::Stopped};
    std::vector<StatusLine> lines;for(const auto s:all)for(const bool listed:{false,true})lines.push_back(lineOf(s,listed));for(const auto s:statuses)lines.push_back(lineOf(s));
    int wrong=0;
    for(const auto& line:lines)for(const auto& state:{none,looks,found,begins,linked,asked}) {
        int says=0,busy=0,bars=0,cards=0;
        for(const auto& s:pageOf(line,state).sections)for(const auto& r:s.rows){says+=r.says;busy+=r.busy;bars+=r.done>=0;cards+=r.kind==R::Failure;}
        if(says!=1 || busy!=(line.kind==K::Working) || bars!=(line.done>=0) || cards!=(line.kind==K::Failure))++wrong;
    }
    check(!wrong,"every sentence in every state stands in one place, busy only while something goes on, a failure on its card ("+std::to_string(wrong)+" wrong)");
    {   // Which sentence is what. Stated one by one: a new status takes its place here on purpose.
        int failed=0,pairing=0;for(const auto s:all){failed+=lineOf(s,true).kind==K::Failure;pairing+=lineOf(s,true).kind==K::Pairing;}
        check(failed==13 && pairing==2,"thirteen sentences of the screen are failures and two a pairing that is missing (got "+std::to_string(failed)+", "+std::to_string(pairing)+")");
        failed=0;for(const auto s:statuses)failed+=lineOf(s).kind==K::Failure;
        check(failed==7 && lineOf(SessionStatus::Untrusted).kind==K::Pairing && lineOf(SessionStatus::Stopped).kind==K::Told && lineOf(SessionStatus::Idle).kind==K::Paired,"seven of a desktop's statuses are failures; stopped is not one (got "+std::to_string(failed)+")");
        double last=0;bool rises=true;for(const auto s:{SessionStatus::Asking,SessionStatus::Waiting,SessionStatus::Permission,SessionStatus::Starting,SessionStatus::Connecting,SessionStatus::Connected}){rises=rises && lineOf(s).done>last;last=lineOf(s).done;}
        check(rises && last==1,"the bar goes forward with each step and is full with the desktop");
    }
    {   // The button at the foot, his phone (414 x 736, no insets) and one with a notch, held each way.
        for(const auto& v:{std::array<double,5>{414,736,0,0,0},{736,414,0,0,0},{390,844,0,0,34},{844,390,47,47,21}})for(const double wanted:{34.0,50.0,96.0}) {
            const auto f=footPlace(v[0],v[1],v[2],v[3],v[4],wanted);
            check(f.x>=v[2]+20-1e-9 && f.x+f.width<=v[0]-v[3]-20+1e-9 && f.y+f.height<=v[1]-v[4]-(v[4]?0:12)+1e-9 && f.height>=50 && f.height>=wanted && f.covered>=v[1]-f.y && std::abs(f.x+f.width/2-(v[2]+(v[0]-v[2]-v[3])/2))<1e-9,
                "the foot's button on "+std::to_string(static_cast<int>(v[0]))+" x "+std::to_string(static_cast<int>(v[1]))+", text "+std::to_string(static_cast<int>(wanted))+" high: inside, centred, as high as its text, the list ends above it");
        }
    }
    check(!sideOf(Turned::Upright) && *sideOf(Turned::HomeLeft)==custom::Orientation::LandscapeLeft && *sideOf(Turned::HomeRight)==custom::Orientation::LandscapeRight,"held upright, a Custom viewer of either side serves; on its side, that side's");
    check(displayRotation(Turned::Upright)==1 && displayRotation(Turned::HomeLeft)==3 && displayRotation(Turned::HomeRight)==1,"the computer is told the side the phone is on, and before it was turned the one with the Home button on the right");
    std::printf("%s\n",failures?(std::to_string(failures)+" checks failed").c_str():"computers page: all checks passed");
    return failures?1:0;
}
