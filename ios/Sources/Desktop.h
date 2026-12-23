// SPDX-License-Identifier: GPL-3.0-or-later
#import <UIKit/UIKit.h>
#include "../Session/DecoderChoice.hpp"
#include "../Session/HeadsetVideo.hpp"
#include "../Session/PoseLink.hpp"
#include "../Viewer/Viewer.hpp"
#include "CatchSettings.hpp"
#include "OsdMenu.hpp"
// The desktop in the viewer. Everything drawn over the picture for the person wearing the viewer is drawn once in
// each eye's half at the same place (EyeLayout.hpp, row 1078); no Stop is drawn during a session: leaving the app
// with the Home button stops it (FHComputersController). Go back and the decoder choice's buttons are worked by hand
// with the phone out of the viewer and are not part of the eyes' picture.
@interface FHDesktopController : UIViewController
- (instancetype)initWithFrames:(std::shared_ptr<flatheadset::Frames>)frames decoderChoice:(std::shared_ptr<flatheadset::DecoderChoice>)choice viewer:(std::shared_ptr<const flatheadset::Viewer>)viewer headset:(std::shared_ptr<flatheadset::HeadsetVideo>)headset catchSettings:(const flatheadset::CatchSettings&)settings;
// TERMINAL: the session ended; FAILED: otherwise than by a stop.
- (void)showSessionStatus:(NSString*)status terminal:(BOOL)terminal failed:(BOOL)failed;
// iStereoVR: the pose channel's link and the menu keys its computer sends (MENU_KEY, round 8), and the link's latest
// state. The menu recenters; the band only says the state.
- (void)usePose:(std::shared_ptr<flatheadset::PoseLink>)pose menuKeys:(std::shared_ptr<flatheadset::osd::MessageKeys>)menuKeys;
// The person's recenter was cancelled before it was sent: the computer's pose receiver is unavailable (PoseBand.hpp).
- (void)recenterCancelled;
- (void)showPoseState:(flatheadset::pose::State)state reason:(flatheadset::pose::Reason)reason source:(uint16_t)source rate:(uint16_t)rate;
// The app was left (the Home button, another app): the person's own brightness comes back and the volume is no longer
// read. Called by FHComputersController before it takes this screen away (round 9, settled point 4: one log line, the
// same whichever of the two background observers iOS calls first), and by this screen's own observer.
- (void)appWasLeft;
@property(nonatomic,copy) void (^onStop)(void);
// HEVC was chosen and the computer offered none: the notice shown per eye, offered again after going back.
@property(nonatomic,copy) void (^onCodecNotice)(NSString* notice);
@end
