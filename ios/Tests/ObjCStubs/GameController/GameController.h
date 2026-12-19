// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#import <UIKit/UIKit.h>
// Authored stand-ins for Apple's Game Controller framework (round 7), only what Desktop.mm reads; SDK names: GCController
// (controllers, extendedGamepad), GCExtendedGamepad (buttonMenu, dpad), GCControllerDirectionPad (up, down),
// GCControllerButtonInput (pressed, getter isPressed).
@interface GCControllerButtonInput : NSObject
@property(readonly, getter=isPressed) BOOL pressed;
@end
@interface GCControllerDirectionPad : NSObject
@property(readonly) GCControllerButtonInput* up;
@property(readonly) GCControllerButtonInput* down;
@end
@interface GCExtendedGamepad : NSObject
@property(readonly) GCControllerButtonInput* buttonMenu;
@property(readonly) GCControllerDirectionPad* dpad;
@end
@interface GCController : NSObject
+ (NSArray<GCController*>*)controllers;
@property(readonly) GCExtendedGamepad* extendedGamepad;
@end
