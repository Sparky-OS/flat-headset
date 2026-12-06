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
// The headset video's codec (row 1077): Automatic, the default (HEVC when the computer offers it and this phone
// decodes it in hardware, otherwise H.264, said once), or the person's own HEVC or H.264. Stored as "codec"; the
// earlier "hevc" key keeps its meaning (HeadsetVideo::storedCodec).
+ (flatheadset::HeadsetVideo::Codec)codec;
+ (NSString*)codecName;
+ (void)useH264;
+ (void)chooseCodecFrom:(UIViewController*)parent changed:(void (^)(void))changed;
@end
