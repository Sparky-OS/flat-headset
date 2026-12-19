// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#import <UIKit/UIKit.h>
// Authored stand-ins for Apple's AV Foundation (round 8), only what Desktop.mm uses to read the volume buttons; SDK names:
// AVAudioSession (sharedInstance, setCategory:error:, setActive:error:, outputVolume), AVAudioSessionCategoryAmbient.
using AVAudioSessionCategory = NSString*;
extern AVAudioSessionCategory AVAudioSessionCategoryAmbient;
@interface AVAudioSession : NSObject
+ (AVAudioSession*)sharedInstance;
- (BOOL)setCategory:(AVAudioSessionCategory)category error:(NSError**)error;
- (BOOL)setActive:(BOOL)active error:(NSError**)error;
@property(readonly) float outputVolume;
@end
