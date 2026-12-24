// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#import <UIKit/UIKit.h>
#include "OsdMenu.hpp"
// The phone's volume in the tracked mode: it passes to osd::VolumeWatch what iOS says of the
// volume, the audio route, interruptions and the app's activity, and sets the volume when that asks for it. No decision is made here.
@interface FHVolumeWatch : NSObject
// ON: the desktop's view, where Apple's volume control stands out of sight. READABLE: whether the buttons can be read, for the band.
- (instancetype)initWithMenu:(flatheadset::osd::Menu*)menu on:(UIView*)screen readable:(void (^)(BOOL heard))readable;
@property(nonatomic) BOOL visible;           // The desktop's screen is the one shown.
@property(nonatomic,readonly) BOOL listening; // The buttons are heard.
@property(nonatomic,readonly) BOOL kept;      // The volume is set back after each press.
@property(nonatomic,readonly) double raised;  // Where the volume stands if the app put it above his own; else 0.
- (void)opened;
- (void)tick:(double)t;
- (void)appLeft;
- (void)closed:(const char*)why;
- (void)endScreen;
@end
// The same for every other page of the app, for as long as it runs: it passes to osd::VolumeHome the audio route's
// changes and the app's activity, and sets the volume when that asks for it. Apple's volume control stands in WINDOW only then.
@interface FHVolumeHome : NSObject
- (instancetype)initIn:(UIWindow*)window;
@end
