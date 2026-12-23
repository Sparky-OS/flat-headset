// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../Session/Pose.hpp"
// How a card in the viewer looks, by what it says (row 762i, continuation 19; the look approved on 2026-12-22), apart from UIKit:
// Desktop.mm draws the tone it is given.
namespace flatheadset {
enum class EyeTone { Plain, Warning, Failure }; // Breeze Blue; the amber of something still working otherwise than asked; the red of what ended or is not there.
inline EyeTone toneOf(pose::StatusText text) {
    using T=pose::StatusText;
    switch(text) {
        case T::Pending: case T::Active: case T::Paused: case T::Recenter:return EyeTone::Plain;
        case T::Stale:return EyeTone::Warning;
        case T::Unavailable: case T::Stopped: case T::NoSensor: case T::Version: case T::Denied: case T::PcMissing: case T::Timing: case T::Lost:
        case T::Invalid: case T::Disconnected:break;
    }
    return EyeTone::Failure;
}
}
