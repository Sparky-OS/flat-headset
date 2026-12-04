// SPDX-License-Identifier: GPL-3.0-or-later
#import <UIKit/UIKit.h>
// The Computers screen in one of the program's two modes: Flat Headset, or iStereoVR, the tracked mode, which asks
// the computer for head orientation and opens the pose channel in the same RDP session.
@interface FHComputersController : UITableViewController
- (instancetype)initTracked:(BOOL)tracked;
@property(nonatomic,readonly) BOOL tracked;
@end
