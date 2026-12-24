// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#import <UIKit/UIKit.h>
// Authored stand-ins for Apple's AV Foundation, only what Desktop.mm uses to read the volume buttons; SDK names:
// AVAudioSession (sharedInstance, setCategory:error:, setActive:error:, outputVolume), AVAudioSessionCategoryAmbient.
using AVAudioSessionCategory = NSString*;
extern AVAudioSessionCategory AVAudioSessionCategoryAmbient;
// The audio output in use (SDK names: AVAudioSession currentRoute, AVAudioSessionRouteDescription outputs,
// AVAudioSessionPortDescription portType and UID).
@interface AVAudioSessionPortDescription : NSObject
@property(readonly) NSString* portType;
@property(readonly) NSString* UID;
@end
@interface AVAudioSessionRouteDescription : NSObject
@property(readonly) NSArray<AVAudioSessionPortDescription*>* outputs;
@end
@interface AVAudioSession : NSObject
+ (AVAudioSession*)sharedInstance;
- (BOOL)setCategory:(AVAudioSessionCategory)category error:(NSError**)error;
- (BOOL)setActive:(BOOL)active error:(NSError**)error;
@property(readonly) float outputVolume;
@property(readonly) AVAudioSessionRouteDescription* currentRoute;
@end
// The volume is read again after an audio route change and an interruption (SDK names: NSNotification's userInfo,
// AVAudioSessionRouteChangeNotification with AVAudioSessionRouteChangeReasonKey, AVAudioSessionInterruptionNotification
// with AVAudioSessionInterruptionTypeKey, AVAudioSessionInterruptionType's began and ended, NSNumber's unsignedLongValue
// and unsignedIntegerValue). The two numbers below are this stub's own: Desktop.mm compares the type by its name only.
@interface NSNotification : NSObject
@property(readonly) NSDictionary* userInfo;
@end
@interface NSNumber (FHRound9Syntax)
@property(readonly) unsigned long unsignedLongValue;
@property(readonly) NSUInteger unsignedIntegerValue;
@end
extern NSString* AVAudioSessionRouteChangeNotification;
extern NSString* AVAudioSessionRouteChangeReasonKey;
extern NSString* AVAudioSessionRouteChangePreviousRouteKey; // An AVAudioSessionRouteDescription.
extern NSString* AVAudioSessionInterruptionNotification;
extern NSString* AVAudioSessionInterruptionTypeKey;
enum AVAudioSessionInterruptionType : NSUInteger {
    AVAudioSessionInterruptionTypeBegan = 1,
    AVAudioSessionInterruptionTypeEnded = 0,
};
