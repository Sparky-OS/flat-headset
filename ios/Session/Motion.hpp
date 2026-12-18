// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
// Core Motion's fused attitude in the pose channel's terms (the Android arm's "device-to-world" quaternion, xyzw):
// device x to the right of the screen, y to its top, z out of the screen; world Z up (Apple, "Getting processed
// device-motion data" and CMAttitudeReferenceFrame; Android, SensorManager.getRotationMatrix).
//
// Apple's pages say what CMAttitude is ("the orientation of a body relative to a given frame of reference") and what a
// CMQuaternion is (a rotation of theta about {x,y,z}), but not in which direction it turns: device to reference or
// reference to device. This mapping reads it as device to reference (our reading, not Apple's words). The phone tests
// that reading at every session with the same CMDeviceMotion's gravity ("expressed in the device's reference frame"):
// turned into the world, gravity must point down Z. The check is a test result written to the log; it never picks a
// direction at run time.
namespace flatheadset::motion {
// The two reference frames the contract's sources map to:
// 15, Android's game rotation vector (no magnetometer, yaw may drift) <- xArbitraryZVertical (accelerometer and gyroscope).
// 11, Android's rotation vector (world X east, Y north) <- xMagneticNorthZVertical (X magnetic north, so Y west),
//     turned a quarter turn about Z so north lands on Y.
enum class Frame { XArbitraryZVertical, XMagneticNorthZVertical };
using Quaternion=std::array<double,4>; // x, y, z, w
inline Quaternion multiply(const Quaternion& a,const Quaternion& b) {
    return {a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1], a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0],
            a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3], a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]};
}
inline Quaternion conjugate(const Quaternion& q){return {-q[0],-q[1],-q[2],q[3]};}
inline std::array<double,3> rotate(const Quaternion& q,const std::array<double,3>& v) {
    const auto r=multiply(multiply(q,{v[0],v[1],v[2],0}),conjugate(q));return {r[0],r[1],r[2]};
}
inline std::array<float,4> toWire(const Quaternion& attitude,Frame frame) {
    Quaternion q=attitude;
    if(frame==Frame::XMagneticNorthZVertical){const double h=std::sqrt(0.5);q=multiply({0,0,h,h},q);}
    const double n=std::sqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]);
    if(!std::isfinite(n) || n<1e-9)return {NAN,NAN,NAN,NAN};
    return {static_cast<float>(q[0]/n),static_cast<float>(q[1]/n),static_cast<float>(q[2]/n),static_cast<float>(q[3]/n)};
}
// Degrees between the reading's gravity turned into the world by ATTITUDE (device to reference when TURN is true,
// the other direction when false) and the world's down. About 0 for the right direction.
inline double gravityAngle(const Quaternion& attitude,const std::array<double,3>& gravity,bool deviceToReference) {
    const auto world=rotate(deviceToReference?attitude:conjugate(attitude),gravity);
    const double n=std::sqrt(world[0]*world[0]+world[1]*world[1]+world[2]*world[2]);
    if(!(n>1e-6))return NAN;
    const double c=std::max(-1.0,std::min(1.0,-world[2]/n));
    return std::acos(c)*180.0/M_PI;
}
// The interval asked of Core Motion for the RATE the computer selected, in seconds: the Android arm's rule
// (StereoPoseController.java, requestedPeriodUs = min(10000, 1000000/rate)), so the sensor runs at 100 Hz or faster
// and the publisher sends the newest reading at the selected rate. With exactly 1/rate asked for 60, an iPhone 8 Plus
// counted 33.5 readings a second (row 1091); whether Core Motion granted that interval or the readings were thinned on
// their way is not known until the phone's gap counters are read. Apple documents no rule for the interval it grants
// ("capped to minimum and maximum values ... check the timestamps ... to determine the true update interval").
inline double updateInterval(std::uint16_t rate){return rate?std::min(0.01,1.0/rate):0.01;}
// CMLogItem.timestamp: "the amount of time in seconds since the device booted" (Google's Cardboard SDK names the
// clock: CLOCK_UPTIME_RAW on iOS). The channel carries nanoseconds of that same clock.
inline std::uint64_t timestampNs(double seconds){return seconds>0 && std::isfinite(seconds)?static_cast<std::uint64_t>(std::llround(seconds*1e9)):0;}
// The accuracy field (-1 to 3, Android's SENSOR_STATUS values: 0 unreliable, 1 low, 2 medium, 3 high). Core Motion
// gives an accuracy only for the calibrated magnetic field (CMMagneticFieldCalibrationAccuracy: uncalibrated -1,
// low 0, medium 1, high 2), so the magnetometer source carries it one step up; the arbitrary frame has none, and
// sends -1, "no status from the source" (our reading of the field for a source without one).
inline std::int16_t accuracy(Frame frame,int magneticCalibration=INT_MIN) {
    if(frame!=Frame::XMagneticNorthZVertical || magneticCalibration<-1 || magneticCalibration>2)return -1;
    return static_cast<std::int16_t>(magneticCalibration+1);
}
}
