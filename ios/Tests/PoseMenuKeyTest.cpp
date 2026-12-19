// SPDX-License-Identifier: GPL-3.0-or-later
// MENU_KEY on the pose channel (docs/pose-channel-menu-keys.md) against the phone's client, byte for byte: a phone that
// offers the menu keys with a computer that chose them, with a computer that did not (KRdp today), a phone that does not
// offer them (today's bytes, kept), every refusal, and the key the channel's end cancels. It also builds against a tree
// without the menu keys (9fe392d8, for its red run): the phone's offer, the chosen SELECT and the delivered keys are then
// checked as bytes and refusals only, and fail there.
#include "../Session/Pose.hpp"
#include "../Session/PoseLink.hpp"
#include "MotionFixture.hpp"
#include <chrono>
#include <iostream>
#include <mutex>
#include <thread>
#if __has_include("../Session/PoseMenuKeys.hpp")
#define FH_MENU_KEYS 1
#endif
using namespace flatheadset;
using namespace flatheadset::pose;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::cout<<(ok?"PASS: ":"FAIL: ")<<what<<"\n";if(!ok)++failures;}
std::uint64_t get(const std::vector<std::uint8_t>& p,std::size_t at,std::size_t n){std::uint64_t v=0;for(std::size_t i=0;i<n;++i)v|=std::uint64_t(p[at+i])<<(8*i);return v;}
void put(std::vector<std::uint8_t>& p,std::size_t at,std::uint64_t v,std::size_t n){for(std::size_t i=0;i<n;++i)p[at+i]=static_cast<std::uint8_t>(v>>(8*i));}
std::array<std::uint8_t,16> bytes16(std::uint8_t base){std::array<std::uint8_t,16> a{};for(int i=0;i<16;++i)a[i]=static_cast<std::uint8_t>(base+i);return a;}
// SELECT as KRdp's Session builds it, with CAPABILITIES at payload offset 32 (KRdp writes 1).
std::vector<std::uint8_t> selectFrom(const std::vector<std::uint8_t>& hello,std::uint32_t epoch,std::uint64_t capabilities,std::uint64_t sequence=0) {
    std::vector<std::uint8_t> p(64);
    for(int i=0;i<16;++i)p[i]=static_cast<std::uint8_t>(0xa0+i);
    std::copy(hello.begin()+32,hello.begin()+48,p.begin()+16);
    put(p,32,capabilities,8);put(p,40,60,2);put(p,42,15,2);put(p,44,100,2);put(p,46,250,2);put(p,48,1,2);put(p,50,1,2);put(p,52,epoch,4);
    return encode(Type::Select,epoch,sequence,5,p);
}
// MENU_KEY from the definition: type 7, 8 bytes of payload (key, state, reserved), under EPOCH.
std::vector<std::uint8_t> menuKey(std::uint32_t epoch,std::uint64_t sequence,std::uint16_t key,std::uint16_t state,std::uint32_t reserved=0,std::size_t size=8) {
    std::vector<std::uint8_t> p(size,0);
    if(size>=2)put(p,0,key,2);
    if(size>=4)put(p,2,state,2);
    if(size>=8)put(p,4,reserved,4);
    return encode(static_cast<Type>(7),epoch,sequence,9,p);
}
// Everything the client's listeners write into is declared before the client, so it outlives it: the client's destructor
// closes the channel and cancels a key still pressed through its listener (round 8: the cut of the key order found a
// use-after-free here, KEYS having been declared after CLIENT).
struct Phone {
    std::vector<std::vector<std::uint8_t>> sent;
    std::vector<std::pair<State,Reason>> told;
    std::uint64_t now=1000000000ULL;
#ifdef FH_MENU_KEYS
    std::vector<MenuKeyEvent> keys;
#endif
    test::FixtureSensor sensor;
    Client client;
    Phone(const std::vector<test::MotionSample>& samples,bool menu)
        :sensor(samples),client(sensor,[this](const std::vector<std::uint8_t>& m){sent.push_back(m);return true;},[this](State s,Reason r){told.push_back({s,r});},
            [this]{return now;},bytes16(0x10),bytes16(0x40)) {
#ifdef FH_MENU_KEYS
        if(menu)client.acceptMenuKeys([this](const MenuKeyEvent& e){keys.push_back(e);});
#else
        (void)menu;
#endif
        client.setResumed(true);client.open();
    }
    void take(const std::vector<std::uint8_t>& m,std::uint64_t at=0){client.receive(m.data(),m.size(),at?at:now);client.pump();}
    bool failedInvalid() const {return client.closed() && !sent.empty() && get(sent.back(),6,2)==6 && get(sent.back(),32,2)==4 && get(sent.back(),34,2)==9;}
};
}
int main(int argc,char** argv) {
    if(argc!=2){std::cerr<<"usage: pose-menu-key-test head-motion.rec\n";return 2;}
    const auto samples=test::readMotion(argv[1]);
    // 1. A phone with the menu, a computer that has the menu keys.
    {
        Phone phone(samples,true),plain(samples,false);
        const auto& hello=phone.sent.at(0);
        check(get(hello,48,8)==3,"HELLO offers head pose and the menu keys: capabilities 3 (bits 0 and 1)");
        auto a=hello,b=plain.sent.at(0);put(a,48,0,8);put(b,48,0,8);
        check(a==b,"HELLO is otherwise byte for byte today's");
        phone.take(selectFrom(hello,7,3));
        check(phone.client.facts().selected && !phone.client.closed(),"a SELECT choosing capabilities 3 is taken");
        bool active=false;for(const auto& m:phone.sent)if(get(m,6,2)==6 && get(m,32,2)==1)active=true;
        check(active,"the phone reports Active, as with today's SELECT");
        phone.take(menuKey(7,1,1,1),phone.now+10);phone.take(menuKey(7,2,1,0),phone.now+20);
        phone.take(menuKey(7,3,2,1),phone.now+30);phone.take(menuKey(7,4,2,0),phone.now+40);
        check(!phone.client.closed(),"four MENU_KEY messages keep the channel open");
#ifdef FH_MENU_KEYS
        const bool ordered=phone.keys.size()==4 && phone.keys[0].key==MenuKeyCode::Up && phone.keys[0].pressed && !phone.keys[1].pressed
            && phone.keys[2].key==MenuKeyCode::Down && phone.keys[2].pressed && !phone.keys[3].pressed && phone.keys[0].receivedNs==phone.now+10 && phone.keys[3].receivedNs==phone.now+40;
        check(ordered,"the menu is handed up pressed, up released, down pressed, down released, each with its arrival time");
        const auto f=phone.client.facts();
        check(f.menuKeysOffered && f.menuKeysSelected && f.menuKeys==4,"facts: offered, chosen, 4 keys");
        check(menuKeyPayload(MenuKeyCode::Down,MenuKeyState::Cancelled)==std::vector<std::uint8_t>{2,0,2,0,0,0,0,0},"the payload of down cancelled is 02 00 02 00 00 00 00 00");
        // The computer's controller leaves with down pressed: state 2 hands the menu a cancel, no release, and the key can
        // be pressed again.
        phone.take(menuKey(7,5,2,1));phone.take(menuKey(7,6,2,2));phone.take(menuKey(7,7,2,1));phone.take(menuKey(7,8,2,0));
        check(!phone.client.closed() && phone.keys.size()==8 && phone.keys[5].cancelled && !phone.keys[5].pressed && phone.keys[5].key==MenuKeyCode::Down
              && phone.keys[6].pressed && !phone.keys[7].pressed && !phone.keys[7].cancelled,"a key cancelled by the computer (state 2) is handed as a cancel, and pressed again after");
        // The channel ends with a key pressed: the key is cancelled, never left to become a hold.
        phone.take(menuKey(7,9,1,1));phone.client.close();
        check(phone.keys.size()==10 && phone.keys[8].pressed && phone.keys[9].cancelled && phone.keys[9].key==MenuKeyCode::Up,"the channel's end cancels the key still pressed");
#else
        check(false,"the menu is handed the keys (no menu keys in this tree)");
#endif
    }
    // 2. A phone with the menu, a computer without the menu keys (KRdp today: SELECT capabilities 1).
    {
        Phone phone(samples,true);
        phone.take(selectFrom(phone.sent.at(0),7,1));
        check(phone.client.facts().selected && !phone.client.closed(),"today's SELECT (capabilities 1) is taken by a phone that offered the menu keys");
        phone.take(menuKey(7,1,1,1));
        check(phone.failedInvalid(),"a MENU_KEY in a session that did not choose them: Error, InvalidMessage");
    }
    // 3. A phone without the menu (as every phone before this round): today's bytes and refusals.
    {
        Phone phone(samples,false);
        check(get(phone.sent.at(0),48,8)==1,"without the menu, HELLO's capabilities are today's 1");
        phone.take(selectFrom(phone.sent.at(0),7,3));
        check(phone.failedInvalid(),"without the menu, a SELECT choosing the menu keys is refused as today");
        Phone other(samples,false);other.take(selectFrom(other.sent.at(0),7,1));other.take(menuKey(7,1,1,1));
        check(other.failedInvalid(),"without the menu, a MENU_KEY is refused as today (Error, InvalidMessage)");
    }
    // 4. Refusals, for a phone with the menu.
    {
        Phone before(samples,true);before.take(menuKey(0,0,1,1));
        check(before.failedInvalid(),"MENU_KEY before SELECT: refused");
        struct Bad { const char* what; std::vector<std::uint8_t> message; };
        const std::vector<Bad> bad{{"under another epoch",menuKey(8,1,1,1)},{"9 bytes",menuKey(7,1,1,1,0,9)},{"7 bytes",menuKey(7,1,1,1,0,7)},
            {"key 3",menuKey(7,1,3,1)},{"key 0",menuKey(7,1,0,1)},{"state 3",menuKey(7,1,1,3)},{"cancelled when not pressed",menuKey(7,1,1,2)},{"reserved not zero",menuKey(7,1,1,1,1)},{"released when not pressed",menuKey(7,1,2,0)}};
        for(const auto& b:bad) {
            Phone phone(samples,true);phone.take(selectFrom(phone.sent.at(0),7,3));phone.take(b.message);
            check(phone.failedInvalid(),std::string("MENU_KEY ")+b.what+": refused");
        }
        Phone twice(samples,true);twice.take(selectFrom(twice.sent.at(0),7,3));twice.take(menuKey(7,1,1,1));twice.take(menuKey(7,2,1,1));
        check(twice.failedInvalid(),"MENU_KEY pressed twice: refused");
        for(const std::uint64_t caps:{std::uint64_t(2),std::uint64_t(7),std::uint64_t(11)}) {
            Phone phone(samples,true);phone.take(selectFrom(phone.sent.at(0),7,caps));
            check(phone.failedInvalid(),"SELECT capabilities "+std::to_string(caps)+": refused");
        }
    }
#ifdef FH_MENU_KEYS
    // 5. Through PoseLink, as the app and the rig run it: the menu's listener set before the channel opens.
    {
        std::vector<std::vector<std::uint8_t>> sent;std::mutex sentMutex;std::uint64_t now=1000000000ULL;
        std::mutex keysMutex;std::vector<MenuKeyEvent> keys;  // Before the link, which calls into them until it is gone.
        auto sensor=std::make_shared<test::FixtureSensor>(samples);
        PoseLink link(sensor,[&]{return now;},[](State,Reason,std::uint16_t,std::uint16_t){});
        link.setMenuKeys([&](const MenuKeyEvent& e){std::lock_guard<std::mutex> lock(keysMutex);keys.push_back(e);});
        int channel=0;link.setResumed(true);
        link.opened(&channel,[&](const std::vector<std::uint8_t>& m){std::lock_guard<std::mutex> lock(sentMutex);sent.push_back(m);return true;});
        std::vector<std::uint8_t> hello;{std::lock_guard<std::mutex> lock(sentMutex);hello=sent.at(0);}
        check(get(hello,48,8)==3,"PoseLink: HELLO offers the menu keys");
        const auto select=selectFrom(hello,9,3);link.received(&channel,select.data(),select.size());
        const auto down=menuKey(9,1,2,1),up=menuKey(9,2,2,0);link.received(&channel,down.data(),down.size());link.received(&channel,up.data(),up.size());
        for(int i=0;i<200;++i){{std::lock_guard<std::mutex> lock(keysMutex);if(keys.size()>=2)break;}std::this_thread::sleep_for(std::chrono::milliseconds(5));}
        {std::lock_guard<std::mutex> lock(keysMutex);check(keys.size()==2 && keys[0].key==MenuKeyCode::Down && keys[0].pressed && !keys[1].pressed,"PoseLink: the worker hands the menu down pressed and released");}
        link.stop();
    }
#endif
    std::cout<<(failures?std::to_string(failures)+" checks failed\n":"pose menu keys: all checks passed\n");
    return failures?1:0;
}
