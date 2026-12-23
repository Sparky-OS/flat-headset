// SPDX-License-Identifier: GPL-3.0-or-later
#import <UIKit/UIKit.h>
#import <MetalKit/MetalKit.h>
#include "Pattern.hpp"
#include "Launch.hpp"
#include "../Viewer/ProfileLink.hpp"
#include "../Session/SessionLog.hpp"
#include <string>
#include <sys/utsname.h>
#import "ViewerSettings.h"
#import "Computers.h"
#import "Theme.h"
#include <vector>

@interface FHViewController : UIViewController <MTKViewDelegate, UINavigationControllerDelegate>
- (void)showTarget:(flatheadset::LaunchTarget)target;
@end
// The link and the quick action may arrive before the first screen is there (a cold start); see Launch.hpp.
static flatheadset::LaunchRouter launchRouter;

@implementation FHViewController {
    MTKView *_metalView;
    id<MTLCommandQueue> _queue;
    id<MTLRenderPipelineState> _pipeline;
    id<MTLTexture> _pattern;
    UILabel *_failure;
}

- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskLandscape; }
// A navigation controller does not ask the screens it shows for their orientations (Apple's UINavigationController page);
// its delegate can. Answering with the shown screen's own lets a Custom viewer's desktop keep the side its profile was
// made in (round 4, finding 18); every other screen answers as before.
- (UIInterfaceOrientationMask)navigationControllerSupportedInterfaceOrientations:(UINavigationController *)navigation {
    UIViewController* shown=navigation.topViewController;
    return shown?shown.supportedInterfaceOrientations:UIInterfaceOrientationMaskLandscape;
}
- (BOOL)prefersStatusBarHidden { return YES; }
- (BOOL)prefersHomeIndicatorAutoHidden { return YES; }

- (void)failWithKey:(NSString *)key {
    _metalView.paused = YES;
    _metalView.delegate = nil;
    [_metalView removeFromSuperview];
    if (!_failure) {
        _failure = [[UILabel alloc] initWithFrame:self.view.bounds];
        _failure.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
        _failure.textColor = UIColor.whiteColor;
        _failure.textAlignment = NSTextAlignmentCenter;
        _failure.numberOfLines = 0;
        [self.view addSubview:_failure];
    }
    _failure.text = NSLocalizedString(key, nil);
}

- (void)showComputers {[self showComputersTracked:NO];}
// The Computers screen in the mode asked for. Already there in that mode: nothing changes. In the other mode: that
// screen closes (its link and any session stop) and this one opens.
- (void)showComputersTracked:(BOOL)tracked {
    UIViewController* shown=self.presentedViewController;
    if(shown) {
        FHComputersController* computers=nil;
        if([shown isKindOfClass:UINavigationController.class])computers=(FHComputersController*)((UINavigationController*)shown).viewControllers.firstObject;
        if([computers isKindOfClass:FHComputersController.class] && computers.tracked==tracked)return;
        __weak FHViewController* weak=self;
        [self dismissViewControllerAnimated:NO completion:^{[weak showComputersTracked:tracked];}];
        return;
    }
    flatheadset::SessionLog::shared().write(tracked?"opened in iStereoVR":"opened the Computers screen");
    UINavigationController* navigation=[[UINavigationController alloc] initWithRootViewController:[[FHComputersController alloc] initTracked:tracked]];
    navigation.modalPresentationStyle=UIModalPresentationFullScreen;
    navigation.delegate=self;
    [self presentViewController:navigation animated:YES completion:nil];
}
- (void)showTarget:(flatheadset::LaunchTarget)target {
    if(target!=flatheadset::LaunchTarget::None)[self showComputersTracked:target==flatheadset::LaunchTarget::IStereoVR];
}
- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    // A cold start by the link or the quick action: the screen it asked for, once the first screen is there.
    [self showTarget:launchRouter.ready()];
}

- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor = UIColor.blackColor;
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    if (!device) { [self failWithKey:@"metal_unavailable"]; return; }
    _metalView = [[MTKView alloc] initWithFrame:self.view.bounds device:device];
    _metalView.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    _metalView.colorPixelFormat = MTLPixelFormatBGRA8Unorm;
    _metalView.autoResizeDrawable = NO;
    _metalView.paused = YES;
    _metalView.enableSetNeedsDisplay = YES;
    _metalView.delegate = self;
    [self.view addSubview:_metalView];
    UIButton* computers=[UIButton buttonWithType:UIButtonTypeSystem];
    [computers setTitle:NSLocalizedString(@"computers",nil) forState:UIControlStateNormal];
    computers.frame=CGRectMake(20,20,220,48);computers.backgroundColor=[UIColor colorWithWhite:0 alpha:0.8];
    [computers addTarget:self action:@selector(showComputers) forControlEvents:UIControlEventTouchUpInside];
    [self.view addSubview:computers];
    _queue = [device newCommandQueue];
    // Fullscreen triangle. Exact texel read: no resampling, lens correction or eye stretch.
    NSError *error = nil;
    id<MTLLibrary> library = [device newDefaultLibrary];
    MTLRenderPipelineDescriptor *descriptor = [[MTLRenderPipelineDescriptor alloc] init];
    descriptor.vertexFunction = [library newFunctionWithName:@"fullPanel"];
    descriptor.fragmentFunction = [library newFunctionWithName:@"patternPixel"];
    descriptor.colorAttachments[0].pixelFormat = _metalView.colorPixelFormat;
    if (!_queue || !descriptor.vertexFunction || !descriptor.fragmentFunction) {
        NSLog(@"Flat Headset renderer initialization failed: %@", error);
        [self failWithKey:@"renderer_failed"];
        return;
    }
    _pipeline = [device newRenderPipelineStateWithDescriptor:descriptor error:&error];
    if (!_pipeline) {
        NSLog(@"Flat Headset pipeline failed: %@", error);
        [self failWithKey:@"renderer_failed"];
    }
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    if (_failure || !self.view.window || self.view.bounds.size.width < self.view.bounds.size.height) { return; }
    // Screen nativeBounds are physical pixels, unlike UIKit points and scale=3 backing stores.
    CGRect native = self.view.window.screen.nativeBounds;
    CGSize pixels = CGSizeMake(MAX(native.size.width, native.size.height), MIN(native.size.width, native.size.height));
    if (!CGSizeEqualToSize(_metalView.drawableSize, pixels) || !_pattern) {
        _metalView.drawableSize = pixels;
        [self rebuildPattern:pixels];
    }
    [_metalView setNeedsDisplay];
}

- (void)rebuildPattern:(CGSize)size {
    if (_failure) { return; }
    if (size.width < 2 || size.height < 1 || size.width > 16384 || size.height > 16384) {
        [self failWithKey:@"renderer_failed"]; return;
    }
    const auto width = static_cast<uint32_t>(size.width);
    const auto height = static_cast<uint32_t>(size.height);
    const size_t stride = static_cast<size_t>(width) * 4;
    std::vector<uint8_t> pixels(stride * height);
    if (!flatheadset::makePattern(width, height, pixels.data(), stride, pixels.size())) {
        [self failWithKey:@"renderer_failed"]; return;
    }
    MTLTextureDescriptor *descriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
        width:width height:height mipmapped:NO];
    descriptor.usage = MTLTextureUsageShaderRead;
    descriptor.storageMode = MTLStorageModeShared;
    _pattern = [_metalView.device newTextureWithDescriptor:descriptor];
    if (!_pattern) { [self failWithKey:@"renderer_failed"]; return; }
    [_pattern replaceRegion:MTLRegionMake2D(0, 0, width, height) mipmapLevel:0 withBytes:pixels.data() bytesPerRow:stride];
}

- (void)mtkView:(MTKView *)view drawableSizeWillChange:(CGSize)size {
    // Layout sets the final physical size; avoid generating an intermediate points-sized texture.
}

- (void)drawInMTKView:(MTKView *)view {
    if (!_pipeline || !_pattern || _failure) { return; }
    MTLRenderPassDescriptor *pass = view.currentRenderPassDescriptor;
    id<CAMetalDrawable> drawable = view.currentDrawable;
    if (!pass || !drawable) { return; } // iOS can temporarily withhold a drawable while backgrounded.
    if (drawable.texture.width != _pattern.width || drawable.texture.height != _pattern.height) {
        [self failWithKey:@"renderer_failed"]; return;
    }
    id<MTLCommandBuffer> command = [_queue commandBuffer];
    id<MTLRenderCommandEncoder> encoder = [command renderCommandEncoderWithDescriptor:pass];
    if (!command || !encoder) { [self failWithKey:@"render_failed"]; return; }
    [encoder setRenderPipelineState:_pipeline];
    [encoder setFragmentTexture:_pattern atIndex:0];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [encoder endEncoding];
    [command presentDrawable:drawable];
    __weak FHViewController *controller = self;
    [command addCompletedHandler:^(id<MTLCommandBuffer> completed) {
        if (completed.status == MTLCommandBufferStatusError) {
            NSLog(@"Flat Headset Metal command failed: %@", completed.error);
            dispatch_async(dispatch_get_main_queue(), ^{ [controller failWithKey:@"render_failed"]; });
        }
    }];
    [command commit];
}
@end

@interface FHAppDelegate : UIResponder <UIApplicationDelegate>
@property(nonatomic, strong) UIWindow *window;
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
    self.window.rootViewController = [[FHViewController alloc] init];
    [self.window makeKeyAndVisible];
    // Started by the iStereoVR quick action: handled here, so NO tells iOS not to call
    // application:performActionForShortcutItem:completionHandler: for it again (Apple, application(_:willFinishLaunchingWithOptions:)).
    UIApplicationShortcutItem* shortcut=options[UIApplicationLaunchOptionsShortcutItemKey];
    if(shortcut){[self route:flatheadset::shortcutTarget(shortcut.type.UTF8String ?: "")];return NO;}
    return YES;
}
- (BOOL)route:(flatheadset::LaunchTarget)target {
    if(target==flatheadset::LaunchTarget::None)return NO;
    [(FHViewController*)self.window.rootViewController showTarget:launchRouter.request(target)];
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
            [FHViewerSettings importLink:[NSString stringWithUTF8String:link.c_str()] from:parent];
            return YES;
        }catch(...){return NO;}
    }
    return [self route:target];
}
- (void)applicationDidBecomeActive:(UIApplication *)application {
    [self.window.rootViewController.view setNeedsLayout];
}
@end

int main(int argc, char *argv[]) {
    @autoreleasepool { return UIApplicationMain(argc, argv, nil, NSStringFromClass(FHAppDelegate.class)); }
}
