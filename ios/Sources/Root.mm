// SPDX-License-Identifier: GPL-3.0-or-later
#import "Root.h"
#import "Computers.h"
#include "../Session/SessionLog.hpp"
using namespace flatheadset;
@interface FHRootController () <UINavigationControllerDelegate>
@end
@implementation FHRootController
- (instancetype)initWithTarget:(LaunchTarget)target {
    self=[super initWithNibName:nil bundle:nil];
    if(self){self.delegate=self;self.navigationBar.prefersLargeTitles=YES;[self open:trackedAt(target)];}
    return self;
}
- (FHComputersController*)computers {return (FHComputersController*)self.viewControllers.firstObject;}
- (void)open:(BOOL)tracked {
    SessionLog::shared().write(tracked?"opened in iStereoVR":"opened the Computers screen");
    FHComputersController* page=[[FHComputersController alloc] initTracked:tracked];
    __weak FHRootController* weak=self;page.onMode=^(BOOL chosen){[weak show:chosen];};
    self.viewControllers=@[page];
}
// The Computers page in the mode asked for. Already there in that mode: nothing changes. In the other mode: that page closes, with its
// link, any session and whatever stands over it, and this one opens.
- (void)show:(BOOL)tracked {
    if(self.computers.tracked==tracked)return;
    if(self.presentedViewController) {
        __weak FHRootController* weak=self;
        [self dismissViewControllerAnimated:NO completion:^{[weak show:tracked];}];
        return;
    }
    [self.computers closeComputers];[self open:tracked];
}
- (void)showTarget:(LaunchTarget)target {if(target!=LaunchTarget::None)[self show:trackedAt(target)];}
- (void)viewerChanged {[self.computers viewerChanged];}
// A navigation controller does not ask the screens it shows for their orientations (Apple's UINavigationController page); its delegate
// can. Answering with the shown screen's own lets a Custom viewer's desktop keep the side its profile was made in (round 4, finding 18).
- (UIInterfaceOrientationMask)navigationControllerSupportedInterfaceOrientations:(UINavigationController*)navigation {return self.topViewController.supportedInterfaceOrientations;}
// The Computers page may be held upright and the pages it opens may not: the window turns with the page shown. Apple's
// requestGeometryUpdate(_:errorHandler:) is the way to ask for it; only a phone shows what iOS does.
- (void)navigationController:(UINavigationController*)navigation didShowViewController:(UIViewController*)page animated:(BOOL)animated {
    [self setNeedsUpdateOfSupportedInterfaceOrientations];
    UIWindowSceneGeometryPreferencesIOS* turned=[[UIWindowSceneGeometryPreferencesIOS alloc] initWithInterfaceOrientations:page.supportedInterfaceOrientations];
    [self.view.window.windowScene requestGeometryUpdateWithPreferences:turned errorHandler:^(NSError* error){
        SessionLog::shared().write(std::string("iOS did not turn the window for the page shown: ")+(error.localizedDescription.UTF8String ?: "unknown"));
    }];
}
- (UIViewController*)childViewControllerForStatusBarHidden {return self.topViewController;}
- (UIViewController*)childViewControllerForHomeIndicatorAutoHidden {return self.topViewController;}
@end
