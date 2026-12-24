// SPDX-License-Identifier: GPL-3.0-or-later
#import <UIKit/UIKit.h>
#include "Launch.hpp"
#include "../Viewer/ProfileLink.hpp"
#include "../Session/SessionLog.hpp"
#include <string>
#include <sys/utsname.h>
#import "Root.h"
#import "Theme.h"
#import "ViewerSettings.h"
#import "VolumeWatch.h"

// The link and the quick action may arrive before the first screen is there (a cold start); see Launch.hpp.
static flatheadset::LaunchRouter launchRouter;

@interface FHAppDelegate : UIResponder <UIApplicationDelegate>
@property(nonatomic, strong) UIWindow *window;
@property(nonatomic, strong) FHVolumeHome *volume;
@end
@implementation FHAppDelegate
// The log lives in the app's Documents folder, which Info.plist shows in the Files app; it is kept out of backups.
- (void)openLog {
    NSString* folder=NSSearchPathForDirectoriesInDomains(NSDocumentDirectory,NSUserDomainMask,YES).firstObject;
    if(!folder.length){NSLog(@"Flat Headset keeps no log: no Documents folder");return;}
    const std::string path=std::string(folder.UTF8String)+"/flat-headset.log";
    auto& log=flatheadset::SessionLog::shared();log.open(path);
    struct utsname machine{};uname(&machine);NSDictionary* info=NSBundle.mainBundle.infoDictionary;
    NSString* line=[NSString stringWithFormat:@"Flat Headset %@ (build %@) started on iOS %@, %s",info[@"CFBundleShortVersionString"],info[@"CFBundleVersion"],UIDevice.currentDevice.systemVersion,machine.machine];
    if(!log.write(line.UTF8String ?: "Flat Headset started")){NSLog(@"Flat Headset keeps no log: %s cannot be written",path.c_str());return;}
    for(const std::string& file:{path,flatheadset::SessionLog::previous(path)})
        [[NSURL fileURLWithPath:[NSString stringWithUTF8String:file.c_str()]] setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];
}
- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options {
    [self openLog];
    self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    self.window.tintColor = FHColor(@"AccentColor");
    // The first page is the one the start asked for: the other mode is never shown first.
    UIApplicationShortcutItem* shortcut=options[UIApplicationLaunchOptionsShortcutItemKey];NSURL* link=options[UIApplicationLaunchOptionsURLKey];
    launchRouter.request(flatheadset::startTarget(shortcut.type.UTF8String ?: "",link.absoluteString.UTF8String ?: ""));
    self.window.rootViewController = [[FHRootController alloc] initWithTarget:launchRouter.ready()];
    [self.window makeKeyAndVisible];
    self.volume = [[FHVolumeHome alloc] initIn:self.window];
    // Started by the iStereoVR quick action: handled here, so NO tells iOS not to call
    // application:performActionForShortcutItem:completionHandler: for it again (Apple, application(_:willFinishLaunchingWithOptions:)).
    return shortcut==nil;
}
- (FHRootController*)root {return (FHRootController*)self.window.rootViewController;}
- (BOOL)route:(flatheadset::LaunchTarget)target {
    if(target==flatheadset::LaunchTarget::None)return NO;
    [self.root showTarget:launchRouter.request(target)];
    return YES;
}
// The quick action while the app runs or returns from the background.
- (void)application:(UIApplication *)application performActionForShortcutItem:(UIApplicationShortcutItem *)shortcutItem completionHandler:(void (^)(BOOL))completionHandler {
    completionHandler([self route:flatheadset::shortcutTarget(shortcutItem.type.UTF8String ?: "")]);
}
- (BOOL)application:(UIApplication *)application openURL:(NSURL *)url options:(NSDictionary *)options {
    const std::string input=url.absoluteString.UTF8String ?: "";
    const auto target=flatheadset::linkTarget(input);
    if(target==flatheadset::LaunchTarget::None) {
        try {
            const auto link=flatheadset::profileFromHandoff(input);
            UIViewController* parent=self.window.rootViewController;
            while(parent.presentedViewController)parent=parent.presentedViewController;
            if([parent isKindOfClass:UIAlertController.class])return NO;
            [FHViewerSettings importLink:[NSString stringWithUTF8String:link.c_str()] from:parent changed:^{[self.root viewerChanged];}];
            return YES;
        }catch(...){return NO;}
    }
    return [self route:target];
}
- (void)applicationDidBecomeActive:(UIApplication *)application {
    [self.root.topViewController.view setNeedsLayout];
}
@end

int main(int argc, char *argv[]) {
    @autoreleasepool { return UIApplicationMain(argc, argv, nil, NSStringFromClass(FHAppDelegate.class)); }
}
