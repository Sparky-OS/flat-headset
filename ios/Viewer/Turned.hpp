// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CustomViewer.hpp"
#include <optional>
// Which way round the phone is held, as its window's scene says (row 762i, continuation 19): the Computers page may be held upright, a
// desktop never is. HomeLeft: the Home button is on the left, Apple's landscapeLeft.
namespace flatheadset {
enum class Turned { Upright, HomeLeft, HomeRight };
// The side a Custom profile must be made for: upright, any, and the desktop then opens the way round its profile was made.
inline std::optional<custom::Orientation> sideOf(Turned turned) {
    if(turned==Turned::Upright)return {};
    return turned==Turned::HomeLeft?custom::Orientation::LandscapeLeft:custom::Orientation::LandscapeRight;
}
// HELLO's display rotation (Android's Surface values): the Home button on the left is ROTATION_270, 3; on the right, and before the phone
// was turned, ROTATION_90, 1. KRdp takes its mounting from its own option.
inline std::uint16_t displayRotation(Turned turned){return turned==Turned::HomeLeft?3:1;}
}
