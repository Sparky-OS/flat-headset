// SPDX-License-Identifier: GPL-3.0-or-later
// Authored syntax-test doubles, inferred from MotionSensor.mm's call sites. NOT an Apple SDK.
#pragma once
#ifndef FH_OBJC_SYNTAX_ONLY
#error These test doubles must never enter a product build
#endif
#include <UIKit/UIKit.h>
#include <ctime>
// Values deliberately carry no API/ABI promise.
using CMAttitudeReferenceFrame = NSUInteger;
enum : NSUInteger { CMAttitudeReferenceFrameXArbitraryZVertical = 2, CMAttitudeReferenceFrameXMagneticNorthZVertical = 4 };
struct CMQuaternion { double x, y, z, w; };
struct CMAcceleration { double x, y, z; };
using CMMagneticFieldCalibrationAccuracy = int;
struct CMCalibratedMagneticField { CMAcceleration field; CMMagneticFieldCalibrationAccuracy accuracy; };
@interface CMAttitude : NSObject
@property(readonly) CMQuaternion quaternion;
@end
@interface CMDeviceMotion : NSObject
@property(readonly) CMAttitude* attitude;
@property(readonly) CMAcceleration gravity;
@property(readonly) CMCalibratedMagneticField magneticField;
@property(readonly) double timestamp;
@end
using NSQualityOfService = NSInteger;
enum : NSInteger { NSQualityOfServiceUserInteractive = 0x21, NSQualityOfServiceBackground = 0x09 };
@interface NSOperationQueue : NSObject
@property NSInteger maxConcurrentOperationCount;
@property(copy) NSString* name;
@property NSQualityOfService qualityOfService;
@end
@interface CMMotionManager : NSObject
+ (CMAttitudeReferenceFrame)availableAttitudeReferenceFrames;
@property(readonly) BOOL deviceMotionAvailable;
@property(readonly) BOOL deviceMotionActive;
@property double deviceMotionUpdateInterval;
- (void)startDeviceMotionUpdatesUsingReferenceFrame:(CMAttitudeReferenceFrame)frame toQueue:(NSOperationQueue*)queue withHandler:(void (^)(CMDeviceMotion*, NSError*))handler;
- (void)stopDeviceMotionUpdates;
@end
struct NSOperatingSystemVersion { NSInteger majorVersion, minorVersion, patchVersion; };
using NSProcessInfoThermalState = NSInteger;
@interface NSProcessInfo : NSObject
@property(class,readonly) NSProcessInfo* processInfo;
@property(readonly) NSOperatingSystemVersion operatingSystemVersion;
@property(readonly) NSProcessInfoThermalState thermalState;
@property(readonly,getter=isLowPowerModeEnabled) BOOL lowPowerModeEnabled;
@end
// Darwin's clock, absent from Linux's headers.
constexpr clockid_t CLOCK_UPTIME_RAW = CLOCK_MONOTONIC_RAW;
uint64_t clock_gettime_nsec_np(clockid_t);
