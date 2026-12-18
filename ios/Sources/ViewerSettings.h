// SPDX-License-Identifier: GPL-3.0-or-later
#import <UIKit/UIKit.h>
#include "../Viewer/Viewer.hpp"
#include "../Viewer/FitProfiles.hpp"
#include "../Session/HeadsetVideo.hpp"
@interface FHViewerSettings : NSObject
+ (std::shared_ptr<const flatheadset::Viewer>)viewerForScreen:(UIScreen*)screen;
// The fitted viewer's values for this phone's screen (FitProfiles.hpp), before the hidden Catch settings change any.
+ (FHFit)builtInFitForScreen:(UIScreen*)screen;
+ (NSString*)name;
+ (void)importLink:(NSString*)link from:(UIViewController*)parent;
+ (void)chooseFrom:(UIViewController*)parent changed:(void (^)(void))changed;
// The Custom viewer (row 1106): profiles kept per viewer and phone in Documents/viewer-profiles.json, the person's own
// data, written only by "Save profile" and never over a file that cannot be read. PHONEMODEL is uname's machine
// (iPhone10,5); the panel is the screen's native size, landscape.
+ (NSString*)phoneModel;
+ (std::vector<flatheadset::custom::Profile>)profilesOrError:(NSString**)error;
+ (BOOL)saveProfile:(const flatheadset::custom::Profile&)profile replaced:(BOOL*)replaced error:(NSString**)error;
+ (void)useCustom:(NSString*)name;
+ (NSString*)customName;
// The headset video's codec (row 1077): Automatic, the default (HEVC when the computer offers it and this phone
// decodes it in hardware, otherwise H.264, said once), or the person's own HEVC or H.264. Stored as "codec"; the
// earlier "hevc" key keeps its meaning (HeadsetVideo::storedCodec).
+ (flatheadset::HeadsetVideo::Codec)codec;
+ (NSString*)codecName;
+ (void)useH264;
+ (void)chooseCodecFrom:(UIViewController*)parent changed:(void (^)(void))changed;
@end
