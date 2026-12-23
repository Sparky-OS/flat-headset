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
// The cards that say how the desktop itself stands (approved drawings 10 to 12 and 17): the mode's badge, a mark, the sentence.
enum class EyeMark { Busy, Stopped, Warning, Failure }; // Something goes on; it ended as asked; H.264 instead of HEVC; it failed.
struct EyeCard { EyeTone tone=EyeTone::Plain;EyeMark mark=EyeMark::Busy; };
enum class Desk { Waiting, Notice, Question, Stopped, Failed };
inline EyeCard cardOf(Desk what) {
    switch(what) {
        case Desk::Waiting:break;
        case Desk::Notice:return {EyeTone::Warning,EyeMark::Warning};
        case Desk::Question: case Desk::Failed:return {EyeTone::Failure,EyeMark::Failure};
        case Desk::Stopped:return {EyeTone::Plain,EyeMark::Stopped};
    }
    return {};
}
}
