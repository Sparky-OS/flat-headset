// SPDX-License-Identifier: GPL-3.0-or-later
#import <UIKit/UIKit.h>
#include "../Viewer/Viewer.hpp"
#include "../Viewer/FitProfiles.hpp"
#include "../Viewer/Turned.hpp"
#include "../Session/HeadsetVideo.hpp"
#include "ViewerMenu.hpp"
#include <stdexcept>
// A Custom viewer refused at a Catch: what() is the sentence for the person, in their language when it has one.
struct FHViewerRefusal : std::runtime_error { using std::runtime_error::runtime_error; };
extern NSString* const FHViewerChosen; // Another viewer is in use: told to the whole program.
@interface FHViewerSettings : NSObject
+ (std::shared_ptr<const flatheadset::Viewer>)viewerForScreen:(UIScreen*)screen;
// The fitted viewer's values for this phone's screen (FitProfiles.hpp), before the hidden Catch settings change any.
+ (FHFit)builtInFitForScreen:(UIScreen*)screen;
+ (NSString*)name;
+ (void)importLink:(NSString*)link from:(UIViewController*)parent changed:(void (^)(void))changed;
// MODE with its LINK is the viewer in use from now on; NO, and nothing changed, when it cannot be on SCREEN.
+ (BOOL)use:(NSInteger)mode link:(NSString*)link on:(UIScreen*)screen;
+ (void)showFailureFrom:(UIViewController*)parent;
// For the sheet (ViewerSheets.mm): the link in use, or an empty text; the list; what the fitted viewer's fit is; the Custom viewer's page.
+ (NSString*)link;
+ (flatheadset::ViewerMenu)menuOf:(const flatheadset::custom::ProfileFile&)file on:(UIScreen*)screen;
+ (NSString*)fitNoteOn:(UIScreen*)screen;
+ (UIViewController*)customPageFrom:(const flatheadset::custom::ProfileFile&)file in:(UIWindow*)window saved:(void (^)(void))saved;
+ (void)chooseFrom:(UIViewController*)parent changed:(void (^)(void))changed;
// The Custom viewer (row 1106): profiles kept per viewer and phone in Documents/viewer-profiles.json, the person's own
// data, written only by "Save profile" and never over a file that cannot be read. PHONEMODEL is uname's machine
// (iPhone10,5); the panel is the screen's native size, landscape.
+ (NSString*)phoneModel;
// Which way round WINDOW's scene is, and the landscape a Custom profile made there records.
+ (flatheadset::Turned)turnedOf:(UIWindow*)window;
+ (flatheadset::custom::Orientation)orientationOf:(UIWindow*)window;
// The profiles file. ERROR is the sentence when the whole file cannot be read (what failed, why, what to do); a profile
// the reader cannot take is in the result's skipped list, kept, and named by skippedSentence.
+ (flatheadset::custom::ProfileFile)profileFileOrError:(NSString**)error;
+ (NSString*)skippedSentence:(const flatheadset::custom::ProfileFile&)file;
// Checked by the reader's own rules before anything is written (round 4): a name the app saves is a name it reads.
+ (BOOL)saveProfile:(const flatheadset::custom::Profile&)profile replaced:(BOOL*)replaced error:(NSString**)error;
+ (NSString*)sentenceForReason:(flatheadset::custom::Reason)reason;
+ (void)useCustom:(NSString*)name;
+ (NSString*)customName;
// The viewer for a Catch in WINDOW: its screen, and for a Custom viewer the side the phone is turned to. A Custom
// profile that cannot be used throws FHViewerRefusal with the sentence the person reads.
+ (std::shared_ptr<const flatheadset::Viewer>)viewerForWindow:(UIWindow*)window;
// The headset video's codec (row 1077): Automatic, the default (HEVC when the computer offers it and this phone
// decodes it in hardware, otherwise H.264, said once), or the person's own HEVC or H.264. Stored as "codec"; the
// earlier "hevc" key keeps its meaning (HeadsetVideo::storedCodec).
+ (flatheadset::HeadsetVideo::Codec)codec;
+ (NSString*)codecName;
+ (void)useCodec:(flatheadset::HeadsetVideo::Codec)codec;
+ (void)useH264;
+ (void)chooseCodecFrom:(UIViewController*)parent changed:(void (^)(void))changed;
@end
