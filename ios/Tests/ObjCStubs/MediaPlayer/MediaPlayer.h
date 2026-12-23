// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#import <UIKit/UIKit.h>
// Authored stand-ins for Apple's Media Player (continuation 19), only what Desktop.mm uses to set the phone's volume; SDK names:
// MPVolumeView; UISlider's setValue:animated:; UIControl's sendActionsForControlEvents:; UIView's subviews.
enum : NSUInteger { UIControlEventValueChanged = 4096 };
@interface MPVolumeView : UIView
@end
@interface UISlider : UIView
- (void)setValue:(float)value animated:(BOOL)animated;
- (void)sendActionsForControlEvents:(NSUInteger)events;
@end
@interface UIView (FHRound19Syntax)
@property(readonly,copy) NSArray<UIView*>* subviews;
@end
