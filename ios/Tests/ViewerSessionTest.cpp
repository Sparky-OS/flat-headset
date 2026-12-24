// SPDX-License-Identifier: GPL-3.0-or-later
#include "../Session/SessionControl.hpp"
#include <cassert>
#include <iostream>
using namespace flatheadset;
int main() {
    const std::string peer(64,'a'),local(64,'b'),rdp(64,'c');
    const auto caps=packet("kdeconnect.virtualmonitor",{{"protocolVersion",2},{"action","capabilities"},{"supports_remote_desktop",true},{"supports_virt_mon",true},{"nativePanelVersion",1}});
    for(const auto* profile:{"none","shinecon-fit-d","cardboard-default","custom"})for(bool altered:{false,true}){
        SessionControl control("paired-device",peer,local,"192.0.2.1",{1920,1080,60000,profile});
        assert(control.request(0).is_null());
        bool rejected=false;try{control.authorize(local);}catch(const std::exception&){rejected=true;}assert(rejected);
        control.authorize(peer);control.receive(caps,0);auto request=control.request(1);
        assert(request["body"]["panel"]["lensProfile"]==profile);
        auto reply=packet("kdeconnect.virtualmonitor.request",{{"protocolVersion",2},{"action","connect"},{"sessionId",request["body"]["sessionId"]},{"protocol","rdp"},{"security","nla"},{"certificateHash","sha256"},{"status","ready"},{"port",3389},{"username","test"},{"password","test-only"},{"certificateFingerprint",rdp},{"panel",request["body"]["panel"]}});
        if(altered)reply["body"]["panel"]["lensProfile"]="different-profile";
        control.receive(reply,2);auto grant=control.takeGrant();
        if(altered){assert(!grant && control.status()==SessionStatus::Invalid);}
        else {assert(grant && grant->valid());control.revoke();assert(!grant->valid());}
    }
    bool rejected=false;try{SessionControl bad("peer",peer,local,"192.0.2.1",{1920,1080,60000,"invented"});}catch(const std::exception&){rejected=true;}assert(rejected);
    // iStereoVR: the tracked panel asks for head orientation under its own name; the flat panel never does.
    // KRdp's panel service returns "tracking" in its confirmed panel, so an echo without it is refused.
    for(bool tracked:{false,true})for(bool dropped:{false,true}){
        PanelSize size{1920,1080,60000,"shinecon-fit-d"};size.tracked=tracked;
        SessionControl control("paired-device",peer,local,"192.0.2.1",size);
        control.authorize(peer);control.receive(caps,0);auto request=control.request(1);
        const auto& panel=request["body"]["panel"];
        assert(panel.contains("tracking")==tracked && (!tracked || panel["tracking"]=="orientation"));
        assert(panel["name"]==(tracked?"iStereoVR":"Flat Headset") && panel["identity"]==local);
        auto reply=packet("kdeconnect.virtualmonitor.request",{{"protocolVersion",2},{"action","connect"},{"sessionId",request["body"]["sessionId"]},{"protocol","rdp"},{"security","nla"},{"certificateHash","sha256"},{"status","ready"},{"port",3389},{"username","panel"},{"password","test-only"},{"certificateFingerprint",rdp},{"panel",panel}});
        if(dropped && tracked)reply["body"]["panel"].erase("tracking");
        control.receive(reply,2);auto grant=control.takeGrant();
        assert(dropped && tracked?!grant:static_cast<bool>(grant));
    }
    std::cout<<"PASS: all four profile IDs require paired identity; exact echo accepted, altered echo refused, revocation invalidates grant; iStereoVR's panel asks for tracking and refuses an echo without it; no sockets opened\n";
}
