// SPDX-License-Identifier: GPL-3.0-or-later
#import "Theme.h"
// The cells of the list pages (row 1307's drawings): text that wraps and grows with the person's text size, so any language fits.
// TITLE, TEXT: either may be nil. The colours are the asset catalog's.
UITableViewCell* FHCell(UIImage* image,UIColor* tint,NSString* title,NSString* text);
// The same, that is not pressed; a FAILURE on a red ground.
UITableViewCell* FHCard(UIImage* image,UIColor* tint,NSString* title,NSString* text,BOOL failure);
// The mode's own card: the head-tracked mode's deep blue, or the flat mode's stripe.
UITableViewCell* FHModeCell(BOOL tracked,NSString* title,NSString* text);
// A section's heading, or its FOOTER. UIKit's own grey is under 4.5:1 on a light page and its headings are in capitals.
UIView* FHHeading(NSString* text,BOOL footer);
// Under CELL's text, along its bottom: how far something is, from 0 to 1.
void FHBar(UITableViewCell* cell,double done);
void FHBusy(UITableViewCell* cell);
// The one button at a page's foot.
UIButtonConfiguration* FHFootButton(NSString* title,UIImage* image,BOOL stop);
// A button on a black page of the viewer, worked by hand with the phone out of it. MAIN: the way on.
UIButtonConfiguration* FHViewerButton(NSString* title,BOOL main);
