// SPDX-License-Identifier: GPL-3.0-or-later
#import <UIKit/UIKit.h>
#include "../Viewer/CustomViewer.hpp"
// The Custom viewer's two pages (row 1106): the picture's place set by touch, then the calibration scene, its curve and
// "Save profile". What a touch moves, the pictures' places and sizes, the scene and the profile file are decided in
// Viewer/CustomViewer.hpp; these pages turn touches into panel pixels and draw with the Custom viewer's Metal fragment.
@interface FHCustomViewerController : UIViewController
// GEOMETRY to start from (a new viewer's whole panel, or the profile in use); NAME, the profile's name when it has one;
// SAVED runs after the profile is written, with the name it was saved under.
- (instancetype)initWithGeometry:(const flatheadset::custom::Geometry&)geometry name:(NSString*)name saved:(void (^)(NSString* name))saved;
@end
