// SPDX-License-Identifier: GPL-3.0-or-later
#import <UIKit/UIKit.h>
#include "Launch.hpp"
// The app's one stack of pages, the Computers page of the mode in use at its foot. The switch on that page, the Home Screen quick action
// and the two links choose the mode; opened from its icon the app is in Flat Headset.
@interface FHRootController : UINavigationController
- (instancetype)initWithTarget:(flatheadset::LaunchTarget)target;
- (void)showTarget:(flatheadset::LaunchTarget)target;
// The viewer was changed elsewhere (a link).
- (void)viewerChanged;
@end
