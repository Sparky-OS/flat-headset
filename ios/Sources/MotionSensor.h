// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../Session/Pose.hpp"
#include <functional>
#include <memory>
#include <string>
namespace flatheadset {
// iStereoVR's sensor: Core Motion's fused attitude (CMMotionManager device motion) in the pose channel's terms
// (Session/Motion.hpp). Source 15 is the xArbitraryZVertical frame, source 11 xMagneticNorthZVertical; each is
// offered only when availableAttitudeReferenceFrames() lists it. Readings go to OFFER on Core Motion's own queue.
// RECORD (optional, the hidden Catch setting "recordMotion"): every reading's attitude and gravity are appended to
// that file in the motion file's format (Tests/make_head_motion.py), without the head path, for step C.
// DISPLAY_ROTATION is read on the main thread when the session starts (the panel is landscape only: home side right
// is Android's ROTATION_90, 1; home side left ROTATION_270, 3); KRdp takes its mounting from its own option.
std::shared_ptr<pose::Sensor> makeMotionSensor(std::function<void(const pose::Reading&)> offer,std::uint16_t displayRotation,std::string record={});
// The phone's clock for the pose channel: CLOCK_UPTIME_RAW in nanoseconds, the clock of CMLogItem.timestamp.
std::uint64_t motionClock();
}
