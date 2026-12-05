// SPDX-License-Identifier: GPL-3.0-or-later
#import <UIKit/UIKit.h>
#include "../Session/DecoderChoice.hpp"
#include "../Session/HeadsetVideo.hpp"
#include "../Session/PoseLink.hpp"
#include "../Viewer/Viewer.hpp"
#include "CatchSettings.hpp"
// The desktop in the viewer. Everything drawn over the picture for the person wearing the viewer is drawn once in
// each eye's half at the same place (EyeLayout.hpp, row 1078); no Stop is drawn during a session: leaving the app
// with the Home button stops it (FHComputersController). Go back and the decoder choice's buttons are worked by hand
// with the phone out of the viewer and are not part of the eyes' picture.
@interface FHDesktopController : UIViewController
- (instancetype)initWithFrames:(std::shared_ptr<flatheadset::Frames>)frames decoderChoice:(std::shared_ptr<flatheadset::DecoderChoice>)choice viewer:(std::shared_ptr<const flatheadset::Viewer>)viewer headset:(std::shared_ptr<flatheadset::HeadsetVideo>)headset catchSettings:(const flatheadset::CatchSettings&)settings;
- (void)showSessionStatus:(NSString*)status terminal:(BOOL)terminal;
// iStereoVR: the pose channel's link and its latest state; the band's tap asks to recenter.
- (void)usePose:(std::shared_ptr<flatheadset::PoseLink>)pose;
- (void)showPoseState:(flatheadset::pose::State)state reason:(flatheadset::pose::Reason)reason source:(uint16_t)source rate:(uint16_t)rate;
@property(nonatomic,copy) void (^onStop)(void);
// HEVC was chosen and the computer offered none: the notice shown per eye, offered again after going back.
@property(nonatomic,copy) void (^onCodecNotice)(NSString* notice);
@end
