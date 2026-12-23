// SPDX-License-Identifier: GPL-3.0-or-later
#import <UIKit/UIKit.h>
// The Computers page in one of the program's two modes: Flat Headset, or iStereoVR, the tracked mode, which asks
// the computer for head orientation and opens the pose channel in the same RDP session.
@interface FHComputersController : UIViewController
- (instancetype)initTracked:(BOOL)tracked;
@property(nonatomic,readonly) BOOL tracked;
@property(nonatomic,readonly) UITableView* tableView;
@property(nonatomic,copy) void (^onMode)(BOOL tracked); // The switch at the top was turned.
- (void)closeComputers; // The link and any session end: the other mode opens in this page's place.
- (void)viewerChanged;  // Elsewhere: the page shows the viewer in use.
@end
