// SPDX-License-Identifier: GPL-3.0-or-later
#import "Desktop.h"
#import <GameController/GameController.h>
#import <MetalKit/MetalKit.h>
#import "Text.h"
#include "EyeLayout.hpp"
#include "OsdMenu.hpp"
#include "PoseBand.hpp"
#include "Pattern.hpp"
#include "../Session/SessionLog.hpp"
#include "../Session/RateMeter.hpp"
#include <chrono>
#include <memory>
#include <utility>
#include <vector>
using namespace flatheadset;
namespace {
// What the band says for each state the pose channel tells, as the Android arm's PoseStatusView says it.
NSString* poseText(pose::StatusText text) {
    switch(text) {
        case pose::StatusText::Pending:return NSLocalizedString(@"stereopose_pending",nil);
        case pose::StatusText::Active:return NSLocalizedString(@"stereopose_active",nil);
        case pose::StatusText::Paused:return NSLocalizedString(@"stereopose_paused",nil);
        case pose::StatusText::Unavailable:return NSLocalizedString(@"stereopose_unavailable",nil);
        case pose::StatusText::Stopped:return NSLocalizedString(@"stereopose_stopped",nil);
        case pose::StatusText::NoSensor:return NSLocalizedString(@"stereopose_no_sensor",nil);
        case pose::StatusText::Version:return NSLocalizedString(@"stereopose_version",nil);
        case pose::StatusText::Denied:return NSLocalizedString(@"stereopose_denied",nil);
        case pose::StatusText::PcMissing:return NSLocalizedString(@"stereopose_pc_missing",nil);
        case pose::StatusText::Timing:return NSLocalizedString(@"stereopose_timing",nil);
        case pose::StatusText::Stale:return NSLocalizedString(@"stereopose_stale",nil);
        case pose::StatusText::Lost:return NSLocalizedString(@"stereopose_lost",nil);
        case pose::StatusText::Invalid:return NSLocalizedString(@"stereopose_invalid",nil);
        case pose::StatusText::Recenter:return NSLocalizedString(@"stereopose_recenter",nil);
        case pose::StatusText::Disconnected:return NSLocalizedString(@"stereopose_disconnected",nil);
    }
    return NSLocalizedString(@"stereopose_pending",nil);
}
NSString* poseSource(std::uint16_t source,std::uint16_t rate) {
    NSString* format=source==pose::RotationVector?NSLocalizedString(@"stereopose_source_compass",nil):NSLocalizedString(@"stereopose_source_game",nil);
    return [NSString stringWithFormat:format,static_cast<int>(rate)];
}
}

// One element for the person in the viewer: the same text in both eyes' halves, at the same place (EyeLayout.hpp).
@interface FHEyePair : UIView
- (instancetype)initWithElement:(EyeElement)element covering:(BOOL)covering;
@property(nonatomic) EyeElement element;
@property(nonatomic,copy) NSString* text;
// Taps count only inside the element's rows, across the whole width (the pose band's recenter).
@property(nonatomic,copy) void (^onTap)(void);
// Nothing drawn, the element kept: the pose band while tracking works (row 1090) keeps its rows for the recenter tap.
@property(nonatomic) BOOL quiet;
@end
@implementation FHEyePair {
    UILabel* _eyes[2];
}
- (instancetype)initWithElement:(EyeElement)element covering:(BOOL)covering {
    self=[super initWithFrame:CGRectZero];if(!self)return nil;
    _element=element;self.backgroundColor=covering?UIColor.blackColor:UIColor.clearColor;self.userInteractionEnabled=NO;
    for(int eye=0;eye<2;++eye) {
        UILabel* label=[[UILabel alloc] init];label.tag=100+eye;label.numberOfLines=0;label.textAlignment=NSTextAlignmentCenter;
        label.textColor=UIColor.whiteColor;label.backgroundColor=[UIColor colorWithWhite:0 alpha:0.75];
        label.font=[UIFont systemFontOfSize:element==EyeElement::PoseBand?12:15];label.adjustsFontSizeToFitWidth=YES;label.minimumScaleFactor=0.5;
        _eyes[eye]=label;[self addSubview:label];
    }
    return self;
}
- (void)setElement:(EyeElement)element {_element=element;[self setNeedsLayout];}
- (void)setText:(NSString*)text {_text=[text copy];_eyes[0].text=_text;_eyes[1].text=_text;}
- (void)setQuiet:(BOOL)quiet {_quiet=quiet;_eyes[0].hidden=quiet;_eyes[1].hidden=quiet;}
- (void)setOnTap:(void (^)(void))onTap {
    _onTap=[onTap copy];self.userInteractionEnabled=onTap!=nil;
    if(onTap && !self.gestureRecognizers.count)[self addGestureRecognizer:[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(tapped)]];
}
- (void)tapped {if(_onTap)_onTap();}
- (BOOL)pointInside:(CGPoint)point withEvent:(UIEvent*)event {
    if(!_onTap)return NO;
    const auto eyes=inBothEyes(_element,self.bounds.size.width,self.bounds.size.height);
    return point.y>=eyes[0].y && point.y<eyes[0].y+eyes[0].height;
}
- (void)layoutSubviews {
    [super layoutSubviews];
    const auto eyes=inBothEyes(_element,self.bounds.size.width,self.bounds.size.height);
    for(int eye=0;eye<2;++eye)_eyes[eye].frame=CGRectMake(eyes[eye].x,eyes[eye].y,eyes[eye].width,eyes[eye].height);
}
@end

// iStereoVR's on-screen menu (round 7), drawn once in each eye at the same place (row 1078) and only while it is open: a
// box with its two rows, the marked one lit, or the brightness line over its bar (osd::parts). Nothing takes a touch.
@interface FHMenuPair : UIView
- (void)showView:(const osd::View&)view;
@end
@implementation FHMenuPair {
    UIView* _box[2];
    UILabel* _rows[2][2];
    UIView* _track[2];
    UIView* _fill[2];
    osd::View _view;
}
static CGRect frameOf(const EyeRect& r){return CGRectMake(r.x,r.y,r.width,r.height);}
- (instancetype)initWithFrame:(CGRect)frame {
    self=[super initWithFrame:frame];if(!self)return nil;
    self.userInteractionEnabled=NO;self.hidden=YES;self.backgroundColor=UIColor.clearColor;
    for(int eye=0;eye<2;++eye) {
        _box[eye]=[[UIView alloc] init];_box[eye].backgroundColor=[UIColor colorWithWhite:0 alpha:0.8];[self addSubview:_box[eye]];
        for(int i=0;i<2;++i) {
            UILabel* row=[[UILabel alloc] init];row.textAlignment=NSTextAlignmentCenter;row.font=[UIFont systemFontOfSize:20];
            row.adjustsFontSizeToFitWidth=YES;row.minimumScaleFactor=0.6;_rows[eye][i]=row;[self addSubview:row];
        }
        _track[eye]=[[UIView alloc] init];_track[eye].backgroundColor=[UIColor colorWithWhite:0.35 alpha:1];[self addSubview:_track[eye]];
        _fill[eye]=[[UIView alloc] init];_fill[eye].backgroundColor=UIColor.whiteColor;[self addSubview:_fill[eye]];
    }
    return self;
}
- (void)showView:(const osd::View&)view {_view=view;self.hidden=view.page==osd::Page::Closed;[self setNeedsLayout];}
- (void)layoutSubviews {
    [super layoutSubviews];
    const auto eyes=inBothEyes(EyeElement::Menu,self.bounds.size.width,self.bounds.size.height);
    const bool bar=_view.page==osd::Page::Brightness;
    NSString* level=[NSString stringWithFormat:FHText(@"osd_brightness_level"),@(static_cast<int>(std::lround(_view.brightness*100)))];
    for(int eye=0;eye<2;++eye) {
        const auto parts=osd::parts(_view,eyes[eye]);
        _box[eye].frame=frameOf(eyes[eye]);
        for(int i=0;i<2;++i) {
            UILabel* row=_rows[eye][i];row.frame=frameOf(parts.rows[i]);
            const bool marked=!bar && osd::Entries[i]==_view.marked;
            row.text=bar?level:(osd::Entries[i]==osd::Entry::Recenter?FHText(@"osd_recenter"):FHText(@"osd_brightness"));
            row.backgroundColor=marked?[UIColor colorWithWhite:1 alpha:0.9]:UIColor.clearColor;
            row.textColor=marked?UIColor.blackColor:UIColor.whiteColor;
            row.hidden=bar && i==1;
        }
        _track[eye].frame=frameOf(parts.track);_fill[eye].frame=frameOf(parts.fill);
        _track[eye].hidden=!bar;_fill[eye].hidden=!bar;
    }
}
@end

namespace {
// What the menu does on the phone: draws itself, asks the pose channel to recenter, reads and sets the screen's
// brightness (Apple's UIScreen brightness: kept until the phone is locked, then the person's own setting returns), and
// writes each act to the session's log.
class MenuScreen final : public osd::Screen {
public:
    MenuScreen(FHMenuPair* pair,UIView* view,std::shared_ptr<PoseLink> link):pair_(pair),view_(view),link_(std::move(link)){}
    void show(const osd::View& view) override {[pair_ showView:view];}
    void recenter() override {if(link_)link_->requestRecenter();}
    double brightness() override {UIScreen* screen=view_.window.screen;return screen?screen.brightness:0.5;}
    void setBrightness(double value) override {UIScreen* screen=view_.window.screen;if(screen)screen.brightness=value;}
    void log(const std::string& line) override {SessionLog::shared().write(line);}
private:
    __weak FHMenuPair* pair_;
    __weak UIView* view_;
    std::shared_ptr<PoseLink> link_;
};
// The band's two labels as PoseBand sees them (round 4): its text and its quiet state go to both eyes' labels.
class EyePairLabels final : public PoseBand::Labels {
public:
    explicit EyePairLabels(FHEyePair* pair):pair_(pair){}
    void show(pose::StatusText text,std::uint16_t source,std::uint16_t rate) override {
        pair_.text=[NSString stringWithFormat:@"%@\n%@\n%@",poseText(text),poseSource(source,rate),NSLocalizedString(@"stereopose_recenter_action",nil)];
    }
    void setQuiet(bool quiet) override {pair_.quiet=quiet;}
private:
    __weak FHEyePair* pair_;
};
}
@interface FHDesktopController () <MTKViewDelegate>
@end
@implementation FHDesktopController {
    std::shared_ptr<Frames> _frames;
    std::shared_ptr<DecoderChoice> _choice;
    std::shared_ptr<const Viewer> _viewer;
    std::shared_ptr<HeadsetVideo> _headset;
    std::shared_ptr<PoseLink> _pose;
    CatchSettings _settings;
    FHEyePair* _status;
    FHEyePair* _notice;
    FHEyePair* _band;
    PoseBand _bandModel;                       // The band's state, kept from the first status on (PoseBand.hpp).
    std::unique_ptr<EyePairLabels> _bandLabels;
    // Round 7, iStereoVR only: the on-screen menu, its view in both eyes, and a game controller as its two keys.
    osd::Menu _menu;
    std::unique_ptr<MenuScreen> _menuScreen;
    std::unique_ptr<osd::Controller> _menuKeys;
    FHMenuPair* _menuPair;
    id<MTLBuffer> _vertices[2];
    id<MTLBuffer> _indices[2];
    UIButton* _software;
    UIButton* _back;
    MTKView* _metal;
    id<MTLCommandQueue> _queue;
    id<MTLRenderPipelineState> _pipeline;
    id<MTLTexture> _texture;
    id<MTLTexture> _testPicture;
    dispatch_semaphore_t _slots;
    NSUInteger _presentationEpoch;
    BOOL _failed, _showedFrame, _oldIdleDisabled, _holdingIdle, _offeringSoftware, _toldCodec, _visible;
    std::chrono::steady_clock::time_point _started;
    // Row 1091, the main thread's share of each picture: a new texture and the picture copied into it; a line every
    // 300 pictures beside the HEVC channel's and the head tracking's lines.
    meter::Durations _uploadMs, _betweenMs;
    std::chrono::steady_clock::time_point _lastPicture;
    std::uint64_t _pictures;
}
- (instancetype)initWithFrames:(std::shared_ptr<Frames>)frames decoderChoice:(std::shared_ptr<DecoderChoice>)choice viewer:(std::shared_ptr<const Viewer>)viewer headset:(std::shared_ptr<HeadsetVideo>)headset catchSettings:(const CatchSettings&)settings {
    self=[super initWithNibName:nil bundle:nil];
    if(self){_frames=std::move(frames);_choice=std::move(choice);_viewer=std::move(viewer);_headset=std::move(headset);_settings=settings;}
    return self;
}
// The session's own clock (RdpSession marks the connection on it).
static std::int64_t sessionMilliseconds(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
// A codec notice, drawn once in each eye's half as the Android arm draws it, so each eye reads it whole through the
// lenses. HEVC chosen and not offered: it stays, and Use H.264 is offered after going back. Automatic: H.264 is
// shown and the session goes on, so the sentence is said once and leaves after eight seconds (our reading).
- (void)tellCodec:(NSString*)notice stays:(BOOL)stays {
    if(_toldCodec)return;_toldCodec=YES;
    SessionLog::shared().write(std::string("told the person: ")+(notice.UTF8String ?: ""));
    _notice=[[FHEyePair alloc] initWithElement:EyeElement::CodecNotice covering:NO];_notice.text=notice;_notice.frame=self.view.bounds;
    _notice.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    [self.view insertSubview:_notice belowSubview:_status];
    if(stays){if(self.onCodecNotice)self.onCodecNotice(notice);return;}
    __weak FHEyePair* shown=_notice;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,8*NSEC_PER_SEC),dispatch_get_main_queue(),^{[shown removeFromSuperview];});
}
- (void)checkCodec {
    if(!_headset || _toldCodec)return;
    std::string reason;
    if(_headset->offerMissing(sessionMilliseconds())) {
        if(_headset->codec()==HeadsetVideo::Codec::Automatic)[self tellCodec:NSLocalizedString(@"codec_automatic_no_offer",nil) stays:NO];
        else [self tellCodec:NSLocalizedString(@"headset_hevc_no_offer",nil) stays:YES];
    } else if(_headset->declinedNotice(reason)) {
        [self tellCodec:[NSString stringWithFormat:NSLocalizedString(@"codec_automatic_declined",nil),[NSString stringWithUTF8String:reason.c_str()] ?: @""] stays:NO];
    }
}
// A Custom viewer's profile is used only the way round it was made (round 4, finding 18): the session keeps that side.
- (UIInterfaceOrientationMask)supportedInterfaceOrientations {
    if(_viewer && _viewer->mode==LensMode::Custom)
        return _viewer->customOrientation==custom::Orientation::LandscapeLeft?UIInterfaceOrientationMaskLandscapeLeft:UIInterfaceOrientationMaskLandscapeRight;
    return UIInterfaceOrientationMaskLandscape;
}
- (BOOL)prefersStatusBarHidden {return YES;}
- (BOOL)prefersHomeIndicatorAutoHidden {return YES;}
- (void)viewDidLoad {
    [super viewDidLoad];self.view.backgroundColor=UIColor.blackColor;
    _started=std::chrono::steady_clock::now();_slots=dispatch_semaphore_create(2);
    _status=[[FHEyePair alloc] initWithElement:EyeElement::Status covering:YES];_status.frame=self.view.bounds;
    _status.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    _status.text=NSLocalizedString(@"waiting_picture",nil);
    id<MTLDevice> device=MTLCreateSystemDefaultDevice();
    _metal=[[MTKView alloc] initWithFrame:self.view.bounds device:device];_metal.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    _metal.colorPixelFormat=MTLPixelFormatBGRA8Unorm;_metal.autoResizeDrawable=NO;_metal.opaque=YES;
    _metal.delegate=self;_metal.paused=YES;_metal.enableSetNeedsDisplay=NO;
    [self.view addSubview:_metal];[self.view addSubview:_status];
    if(_pose)[self addBand];
    _software=[UIButton buttonWithType:UIButtonTypeSystem];_software.hidden=YES;
    [_software setTitle:NSLocalizedString(@"continue_software",nil) forState:UIControlStateNormal];
    _software.titleLabel.numberOfLines=0;_software.titleLabel.textAlignment=NSTextAlignmentCenter;
    [_software addTarget:self action:@selector(chooseSoftware) forControlEvents:UIControlEventTouchUpInside];[self.view addSubview:_software];
    _back=[UIButton buttonWithType:UIButtonTypeSystem];_back.hidden=YES;
    [_back setTitle:NSLocalizedString(@"decoder_go_back",nil) forState:UIControlStateNormal];
    [_back addTarget:self action:@selector(stopDesktop) forControlEvents:UIControlEventTouchUpInside];[self.view addSubview:_back];
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(activityChanged) name:UIApplicationWillResignActiveNotification object:nil];
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(activityChanged) name:UIApplicationDidBecomeActiveNotification object:nil];
    if(!device){[self failWithKey:@"metal_unavailable"];return;}
    _queue=[device newCommandQueue];id<MTLLibrary> library=[device newDefaultLibrary];
    MTLRenderPipelineDescriptor* descriptor=[MTLRenderPipelineDescriptor new];descriptor.vertexFunction=[library newFunctionWithName:_viewer->mode==LensMode::Cardboard?@"lensVertex":@"fullPanel"];
    NSString* fragment=_viewer->mode==LensMode::None?@"desktopPixel":_viewer->mode==LensMode::ShineconFitD?@"fittedPixel":_viewer->mode==LensMode::Custom?@"customPixel":@"lensPixel";
    descriptor.fragmentFunction=[library newFunctionWithName:fragment];descriptor.colorAttachments[0].pixelFormat=_metal.colorPixelFormat;
    if(!_queue || !descriptor.vertexFunction || !descriptor.fragmentFunction){[self failWithKey:@"renderer_failed"];return;}
    NSError* error=nil;_pipeline=[device newRenderPipelineStateWithDescriptor:descriptor error:&error];
    if(!_pipeline){[self failWithKey:@"renderer_failed"];return;}
    if(_viewer->mode==LensMode::Cardboard)for(int eye=0;eye<2;++eye){
        const auto& mesh=_viewer->eyes[eye];
        _vertices[eye]=[device newBufferWithBytes:mesh.vertices.data() length:mesh.vertices.size()*sizeof(LensVertex) options:MTLResourceStorageModeShared];
        _indices[eye]=[device newBufferWithBytes:mesh.indices.data() length:mesh.indices.size()*sizeof(uint32_t) options:MTLResourceStorageModeShared];
        if(!_vertices[eye] || !_indices[eye]){[self failWithKey:@"renderer_failed"];return;}
    }
    if(_settings.testPicture && ![self makeTestPicture:device]){[self failWithKey:@"renderer_failed"];return;}
}
// The fit's test picture (row 1079), BGRA like the desktop's pictures, drawn through the same lens path.
- (BOOL)makeTestPicture:(id<MTLDevice>)device {
    const auto width=static_cast<std::uint32_t>(_viewer->width),height=static_cast<std::uint32_t>(_viewer->height);
    const std::size_t stride=static_cast<std::size_t>(width)*4;std::vector<std::uint8_t> pixels(stride*height);
    if(!makeTestPicture(width,height,pixels.data(),stride,pixels.size()))return NO;
    for(std::size_t i=0;i<pixels.size();i+=4)std::swap(pixels[i],pixels[i+2]);
    MTLTextureDescriptor* descriptor=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:width height:height mipmapped:NO];
    descriptor.usage=MTLTextureUsageShaderRead;descriptor.storageMode=MTLStorageModeShared;
    _testPicture=[device newTextureWithDescriptor:descriptor];if(!_testPicture)return NO;
    [_testPicture replaceRegion:MTLRegionMake2D(0,0,width,height) mipmapLevel:0 withBytes:pixels.data() bytesPerRow:stride];
    SessionLog::shared().write("Catch: the fit's test picture is drawn in place of the desktop");
    return YES;
}
- (void)addBand {
    if(_band || !self.isViewLoaded)return;
    _band=[[FHEyePair alloc] initWithElement:EyeElement::PoseBand covering:NO];_band.frame=self.view.bounds;
    _band.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    // A status that came before the view loaded is shown now (round 4, finding 5).
    _bandLabels=std::make_unique<EyePairLabels>(_band);_bandModel.attach(_bandLabels.get());
    // As the Android arm: a tap on the band asks to recenter; no touch reaches the desktop.
    const auto link=_pose;_band.onTap=^{if(link)link->requestRecenter();};
    [self.view addSubview:_band];
    // Round 7: the menu (recenter, brightness). Its two keys are the design's volume up and down; an iPhone app cannot
    // take those buttons without changing the phone's volume (ios/README.md), so here a game controller connected to the
    // phone presses them: its Menu button held with the pad's up or down. The band's tap stays until the buttons can.
    _menuPair=[[FHMenuPair alloc] initWithFrame:self.view.bounds];_menuPair.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    [self.view addSubview:_menuPair];
    _menuScreen=std::make_unique<MenuScreen>(_menuPair,self.view,_pose);_menu.attach(_menuScreen.get());
    _menuKeys=std::make_unique<osd::Controller>(_menu);
    SessionLog::shared().write("menu: ready; its keys come from a game controller's Menu button held with the pad's up or down");
}
// Every drawn frame: the connected controllers' Menu button and pad, as Apple's GCController page allows ("get the values of
// input elements on each iteration of your game loop"); the menu's holds and its 5 seconds run from the same call.
- (void)pollMenu {
    if(!_menuKeys || _failed)return;
    bool menu=false,up=false,down=false;
    for(GCController* controller in GCController.controllers) {
        GCExtendedGamepad* pad=controller.extendedGamepad;if(!pad)continue;
        menu=menu || pad.buttonMenu.pressed;up=up || pad.dpad.up.pressed;down=down || pad.dpad.down.pressed;
    }
    _menuKeys->state(menu,up,down,std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
- (void)usePose:(std::shared_ptr<PoseLink>)pose {_pose=std::move(pose);if(self.isViewLoaded)[self addBand];[self activityChanged];}
// Row 1090: no text over the picture while tracking works; every other state is said (PoseBand). Recentring keeps the
// band's own rows as its tap until Daniel chooses another way (the pictures of row 1090). Kept before the view loads.
- (void)showPoseState:(pose::State)state reason:(pose::Reason)reason source:(uint16_t)source rate:(uint16_t)rate {
    _bandModel.status(state,reason,source,rate);
}
// Android's "resumed": poses are published only while the desktop is in front and the app active.
- (void)activityChanged {
    if(_pose)_pose->setResumed(_visible && !_failed && UIApplication.sharedApplication.applicationState==UIApplicationStateActive);
}
- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];[self.navigationController setNavigationBarHidden:YES animated:NO];
    // UIKit asks for the supported orientations again when told they changed (Apple's
    // setNeedsUpdateOfSupportedInterfaceOrientations, iOS 16): a Custom viewer's side holds from the moment the desktop is
    // shown, not only from the next turn of the phone (round 5, N3a). Not proven until the phone.
    [self setNeedsUpdateOfSupportedInterfaceOrientations];[self.navigationController setNeedsUpdateOfSupportedInterfaceOrientations];
    if(!_failed){_oldIdleDisabled=UIApplication.sharedApplication.idleTimerDisabled;UIApplication.sharedApplication.idleTimerDisabled=YES;_holdingIdle=YES;}
}
- (void)viewDidAppear:(BOOL)animated {[super viewDidAppear:animated];_visible=YES;[self activityChanged];}
- (void)viewWillDisappear:(BOOL)animated {
    [super viewWillDisappear:animated];_visible=NO;[self activityChanged];_metal.paused=YES;_frames->close();
    [self releaseIdle];
    [self.navigationController setNavigationBarHidden:NO animated:NO];if(self.onStop)self.onStop();
}
- (void)dealloc {[[NSNotificationCenter defaultCenter] removeObserver:self];}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    const CGFloat w=self.view.bounds.size.width,h=self.view.bounds.size.height;
    _software.frame=CGRectMake(20,h*0.60,w-40,h*0.20);_back.frame=CGRectMake(20,h*0.82,w-40,h*0.14);
    if(_choice->state()==DecoderChoice::State::Waiting){[self showDecoderChoice];return;}
    if(_failed || !self.view.window || self.view.bounds.size.width<self.view.bounds.size.height)return;
    UIScreen* screen=self.view.window.screen;CGRect native=screen.nativeBounds;
    _metal.drawableSize=CGSizeMake(MAX(native.size.width,native.size.height),MIN(native.size.width,native.size.height));
    _metal.preferredFramesPerSecond=screen.maximumFramesPerSecond;_metal.paused=NO;
}
- (void)releaseIdle {if(_holdingIdle){UIApplication.sharedApplication.idleTimerDisabled=_oldIdleDisabled;_holdingIdle=NO;}}
// The hardware decoder failed: the question in both eyes, its two buttons worked by hand.
- (void)showDecoderChoice {
    if(!_offeringSoftware){++_presentationEpoch;_offeringSoftware=YES;}
    _texture=nil;_metal.hidden=YES;_metal.paused=YES;[self releaseIdle];_band.hidden=YES;
    _status.element=EyeElement::DecoderQuestion;_status.hidden=NO;_status.text=NSLocalizedString(@"hardware_decode_failed",nil);
    _software.hidden=NO;_back.hidden=NO;
}
- (void)chooseSoftware {
    if(!_choice->useSoftware())return;
    ++_presentationEpoch;_offeringSoftware=NO;_software.hidden=YES;_back.hidden=YES;_band.hidden=NO;
    _status.element=EyeElement::Status;_status.text=NSLocalizedString(@"software_decoding",nil);_started=std::chrono::steady_clock::now();
    _showedFrame=NO;_metal.hidden=NO;_metal.paused=NO;
    if(!_holdingIdle){_oldIdleDisabled=UIApplication.sharedApplication.idleTimerDisabled;UIApplication.sharedApplication.idleTimerDisabled=YES;_holdingIdle=YES;}
}
- (void)stopDesktop {[self.navigationController popViewControllerAnimated:YES];}
// The session ended: its reason in both eyes, and Go back for the hand once the phone is out of the viewer.
- (void)ended:(NSString*)text {
    _choice->cancel();_software.hidden=YES;[self releaseIdle];_failed=YES;_metal.paused=YES;_metal.hidden=YES;_texture=nil;_band.hidden=YES;_menuPair.hidden=YES;
    _status.element=EyeElement::Status;_status.hidden=NO;_status.text=text;_back.hidden=NO;_frames->close();[self activityChanged];
}
- (void)failWithKey:(NSString*)key {
    if(_failed)return;[self ended:NSLocalizedString(key,nil)];if(self.onStop)self.onStop();
}
- (void)showSessionStatus:(NSString*)status terminal:(BOOL)terminal {
    if(_failed)return;
    if(terminal)[self ended:status];
    else if(!_showedFrame && _choice->state()==DecoderChoice::State::Hardware)_status.text=NSLocalizedString(@"waiting_picture",nil);
}
- (void)mtkView:(MTKView*)view drawableSizeWillChange:(CGSize)size {}
- (void)drawInMTKView:(MTKView*)view {
    [self pollMenu];
    if(_failed || !_pipeline)return;
    if(!_frames->active()){[self releaseIdle];_metal.hidden=YES;_metal.paused=YES;_texture=nil;return;}
    [self checkCodec];
    if(_choice->state()==DecoderChoice::State::Waiting) {
        [self showDecoderChoice];[self.view setNeedsLayout];return;
    }
    if(!_showedFrame && std::chrono::steady_clock::now()-_started>std::chrono::seconds(45)){[self failWithKey:@"picture_timeout"];return;}
    // Do not consume or queue another frame while both GPU submissions are in use.
    if(dispatch_semaphore_wait(_slots,DISPATCH_TIME_NOW)!=0)return;
    id<CAMetalDrawable> drawable=view.currentDrawable;MTLRenderPassDescriptor* pass=view.currentRenderPassDescriptor;
    if(!drawable || !pass){dispatch_semaphore_signal(_slots);return;}
    if(auto frame=_frames->take()) {
        if(frame->width!=drawable.texture.width || frame->height!=drawable.texture.height || frame->width!=static_cast<unsigned>(_viewer->width) || frame->height!=static_cast<unsigned>(_viewer->height)){dispatch_semaphore_signal(_slots);[self failWithKey:@"render_failed"];return;}
        if(_testPicture)_texture=_testPicture; // The desktop keeps arriving and is acknowledged; the test picture is drawn.
        else {
            MTLTextureDescriptor* descriptor=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:frame->width height:frame->height mipmapped:NO];
            descriptor.usage=MTLTextureUsageShaderRead;descriptor.storageMode=MTLStorageModeShared;
            const auto uploadStarted=std::chrono::steady_clock::now();
            id<MTLTexture> next=[view.device newTextureWithDescriptor:descriptor];
            if(!next){dispatch_semaphore_signal(_slots);[self failWithKey:@"render_failed"];return;}
            [next replaceRegion:MTLRegionMake2D(0,0,frame->width,frame->height) mipmapLevel:0 withBytes:frame->pixels.data() bytesPerRow:static_cast<NSUInteger>(frame->width)*4];
            _texture=next;
            const auto uploaded=std::chrono::steady_clock::now();
            _uploadMs.add(std::chrono::duration<double,std::milli>(uploaded-uploadStarted).count());
            if(_pictures)_betweenMs.add(std::chrono::duration<double,std::milli>(uploaded-_lastPicture).count());
            _lastPicture=uploaded;
            if(++_pictures%300==0)SessionLog::shared().write("presentation: "+std::to_string(_pictures)+" pictures; on the main thread, a new texture and the copy p50/p95/max "+
                _uploadMs.p50p95max()+" ms; between pictures p10/p50/p90 "+_betweenMs.three()+" ms");
        }
    }
    if(!_texture){dispatch_semaphore_signal(_slots);return;}
    if(_texture.width!=drawable.texture.width || _texture.height!=drawable.texture.height){dispatch_semaphore_signal(_slots);[self failWithKey:@"render_failed"];return;}
    id<MTLCommandBuffer> command=[_queue commandBuffer];id<MTLRenderCommandEncoder> encoder=[command renderCommandEncoderWithDescriptor:pass];
    if(!command || !encoder){dispatch_semaphore_signal(_slots);[self failWithKey:@"render_failed"];return;}
    [encoder setRenderPipelineState:_pipeline];[encoder setFragmentTexture:_texture atIndex:0];
    if(_viewer->mode==LensMode::Cardboard){
        for(uint32_t eye=0;eye<2;++eye){
            [encoder setScissorRect:(MTLScissorRect){eye*_texture.width/2,0,_texture.width/2,_texture.height}];
            [encoder setVertexBuffer:_vertices[eye] offset:0 atIndex:0];
            [encoder setFragmentBytes:&eye length:sizeof(eye) atIndex:0];
            [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangleStrip indexCount:_viewer->eyes[eye].indices.size() indexType:MTLIndexTypeUInt32 indexBuffer:_indices[eye] indexBufferOffset:0];
        }
    }else {
        // The fitted viewer takes the Catch's fit (built in, or the hidden Catch settings).
        if(_viewer->mode==LensMode::ShineconFitD)[encoder setFragmentBytes:&_settings.fit length:sizeof(FHFit) atIndex:0];
        // The Custom viewer takes its saved profile (row 1106); the hidden Catch settings' fit is the fitted viewer's.
        if(_viewer->mode==LensMode::Custom)[encoder setFragmentBytes:&_viewer->custom length:sizeof(FHCustom) atIndex:0];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    }
    [encoder endEncoding];[command presentDrawable:drawable];
    __weak FHDesktopController* recipient=self;const auto slots=_slots;const auto epoch=_presentationEpoch;
    [command addCompletedHandler:^(id<MTLCommandBuffer> completed){
        dispatch_semaphore_signal(slots);
        const BOOL success=completed.status==MTLCommandBufferStatusCompleted;
        dispatch_async(dispatch_get_main_queue(), ^{FHDesktopController* strong=recipient;if(!strong || strong->_failed || strong->_presentationEpoch!=epoch)return;
            if(!success){[strong failWithKey:@"render_failed"];return;}
            if(strong->_frames->active() && strong->_choice->state()!=DecoderChoice::State::Waiting){strong->_showedFrame=YES;strong->_status.hidden=YES;}
        });
    }];
    [command commit];
}
@end
