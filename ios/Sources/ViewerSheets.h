// SPDX-License-Identifier: GPL-3.0-or-later
#import <UIKit/UIKit.h>
// The Viewer and the Codec as sheets over the page they are opened from (row 1307's drawings 07 to 09). A choice is in use at once, and
// CHANGED tells the page; the sheet stays until Done, so another can be tried.
void FHOpenViewerSheet(UIViewController* parent,void (^changed)(void));
void FHOpenCodecSheet(UIViewController* parent,void (^changed)(void));
