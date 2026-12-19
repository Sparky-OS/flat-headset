// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
// MENU_KEY on Sparky.StereoDroid.Pose.1 (row 762i, continuation 8; the definition is docs/pose-channel-menu-keys.md):
// the computer tells the phone that one of the on-screen menu's two keys was pressed or released on the controller the
// person plays with. Type 7, from the computer to the phone only, and only in a session whose SELECT chose the menu keys
// capability, which only a phone that offered it in HELLO can be given. Today's peers refuse type 7 (the phone's framer,
// the Android arm's PoseWire and KRdp's decoder each fail the channel on it), so a phone or a computer without the
// capability never sees one and its session is as before.
namespace flatheadset::pose {
inline constexpr std::uint16_t MenuKeyType=7;
// Bits of HELLO's u64 at payload offset 16 (what the phone offers) and SELECT's u64 at 32 (what the computer chose).
// Bit 0 is head pose, as today; KRdp's own checks already allow bits 0 to 3 in both and read only bit 0 of HELLO.
inline constexpr std::uint64_t CapabilityHeadPose=1,CapabilityMenuKeys=2;
inline constexpr std::size_t MenuKeyPayloadSize=8;
enum class MenuKeyCode : std::uint16_t { Up=1, Down=2 };
// Released ends a press (a press or a hold, by how long it was down); Cancelled ends it with neither, for a controller that
// left the computer with the key down (R7-7's rule for a controller paired with the phone, the same on the computer).
enum class MenuKeyState : std::uint16_t { Released=0, Pressed=1, Cancelled=2 };
// The payload: u16 key at 0 (1 up, 2 down), u16 state at 2 (0 released, 1 pressed, 2 cancelled), u32 at 4 reserved, zero.
inline std::vector<std::uint8_t> menuKeyPayload(MenuKeyCode key,MenuKeyState state) {
    const auto k=static_cast<std::uint16_t>(key);const auto s=static_cast<std::uint16_t>(state);
    return {static_cast<std::uint8_t>(k),static_cast<std::uint8_t>(k>>8),static_cast<std::uint8_t>(s),static_cast<std::uint8_t>(s>>8),0,0,0,0};
}
inline bool menuKeyValid(const std::uint8_t* p,std::size_t n) {
    if(n!=MenuKeyPayloadSize)return false;
    const unsigned key=p[0]|(p[1]<<8),state=p[2]|(p[3]<<8);
    return (key==1 || key==2) && state<=2 && !(p[4]|p[5]|p[6]|p[7]);
}
inline MenuKeyCode menuKeyCode(const std::uint8_t* p){return static_cast<MenuKeyCode>(p[0]|(p[1]<<8));}
inline MenuKeyState menuKeyState(const std::uint8_t* p){return static_cast<MenuKeyState>(p[2]|(p[3]<<8));}
// What the phone hands its menu: a key pressed or released, at its arrival on the phone's clock; or, when the session
// ends with a key still pressed, that key cancelled (no press and no hold is acted from a release that never came).
struct MenuKeyEvent { MenuKeyCode key=MenuKeyCode::Up; bool pressed=false,cancelled=false; std::uint64_t receivedNs=0; };
// Each key starts released, and pressed alternates with released or cancelled: a press of a pressed key, or a release or
// cancel of a key that is not pressed, breaks the definition (the phone fails the channel as InvalidMessage, as it does
// for any message the protocol does not allow).
class MenuKeyOrder {
public:
    bool accept(MenuKeyCode key,MenuKeyState state) {
        auto& down=down_[index(key)];
        const bool pressed=state==MenuKeyState::Pressed;
        if(down==pressed)return false;
        down=pressed;return true;
    }
    bool down(MenuKeyCode key) const {return down_[index(key)];}
    void reset(){down_={false,false};}
private:
    std::array<bool,2> down_{};
    static std::size_t index(MenuKeyCode key){return key==MenuKeyCode::Up?0:1;}
};
}
