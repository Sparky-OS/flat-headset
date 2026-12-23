// SPDX-License-Identifier: GPL-3.0-or-later
#import "CustomViewerPage.h"
#import <MetalKit/MetalKit.h>
#import "Text.h"
#import "Theme.h"
#import "ViewerSettings.h"
#include "Pattern.hpp"
#include "../Session/SessionLog.hpp"
#include <cstdio>
#include <memory>
#include <utility>
#include <vector>
using namespace flatheadset;
namespace {
id<MTLTexture> texture(id<MTLDevice> device,std::uint32_t width,std::uint32_t height,bool scene) {
    const std::size_t stride=static_cast<std::size_t>(width)*4;std::vector<std::uint8_t> pixels(stride*height);
    const bool drawn=scene?custom::drawCalibrationScene(width,height,pixels.data(),stride,pixels.size()):makeTestPicture(width,height,pixels.data(),stride,pixels.size());
    if(!drawn)return nil;
    for(std::size_t i=0;i<pixels.size();i+=4)std::swap(pixels[i],pixels[i+2]); // RGBA to Metal's BGRA.
    MTLTextureDescriptor* descriptor=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:width height:height mipmapped:NO];
    descriptor.usage=MTLTextureUsageShaderRead;descriptor.storageMode=MTLStorageModeShared;
    id<MTLTexture> out=[device newTextureWithDescriptor:descriptor];
    [out replaceRegion:MTLRegionMake2D(0,0,width,height) mipmapLevel:0 withBytes:pixels.data() bytesPerRow:stride];
    return out;
}
// SIZE in points, never shrunk below SMALLEST (round 5, N7: the pages' boxes are sized for 12-point help and 13-point
// labels at the smallest picture the editor allows).
UILabel* label(CGFloat size,CGFloat smallest) {
    UILabel* l=[[UILabel alloc] init];l.numberOfLines=0;l.textAlignment=NSTextAlignmentCenter;l.textColor=UIColor.whiteColor;
    FHRound(l,FHViewerColor(look::Card,0.92),FHViewerColor(look::Line),1);l.font=[UIFont systemFontOfSize:size];l.adjustsFontSizeToFitWidth=YES;l.minimumScaleFactor=smallest/size;
    return l;
}
// What each button does; both eyes' copies of a button carry the same one (its tag).
// The middle line is yellow, the outer borders the app's blue: each stands on a dark one, wider by a point at each side, so it shows over any
// picture, with a handle where the middle of its picture is. None takes a touch, and where a touch counts is unchanged (custom::Touch).
UIView* line(bool middle) {
    UIView* halo=[[UIView alloc] init];halo.userInteractionEnabled=NO;halo.backgroundColor=[UIColor colorWithWhite:0 alpha:0.6];
    for(int i=0;i<2;++i){UIView* part=[[UIView alloc] init];part.userInteractionEnabled=NO;part.backgroundColor=middle?[UIColor colorWithRed:1 green:0.85 blue:0.2 alpha:1]:FHViewerColor(look::Accent);[halo addSubview:part];}
    halo.subviews[1].layer.cornerRadius=5;return halo;
}
// FRAME: the coloured line itself, two points thick, as before. AT: how far along it the handle stands.
void place(UIView* halo,CGRect frame,CGFloat at) {
    halo.frame=CGRectMake(frame.origin.x-1,frame.origin.y-1,frame.size.width+2,frame.size.height+2);
    halo.subviews[0].frame=CGRectMake(1,1,frame.size.width,frame.size.height);
    halo.subviews[1].frame=frame.size.height>frame.size.width?CGRectMake(-3,at-18,10,36):CGRectMake(at-18,-3,36,10);
}
enum Action : NSInteger { ActGoBack=1, ActScene, ActInward, ActOutward, ActPlace, ActSave, ActStay, ActLeave };
}
@interface FHCustomViewerController () <MTKViewDelegate>
@end
@implementation FHCustomViewerController {
    std::unique_ptr<custom::Editor> _editor;
    // START: what the menu gave; OPENED: what the page opened with, after its own minimum (round 6: "Go back" asks when
    // the geometry is no longer OPENED).
    custom::Geometry _start, _opened;
    NSString* _name;
    void (^_saved)(NSString*);
    BOOL _scene, _failed, _openedSet;
    // RESET: the profile's pictures were smaller than the page can show, so the page started from the whole panel, which
    // is said in both eyes until the person changes something (round 6, finding 5). ASKING: "Go back" with work not saved
    // asks "Leave without saving this viewer?" in both eyes, with "Stay" and "Leave" (round 6, finding 3).
    BOOL _reset, _asking, _popWasEnabled, _panWasEnabled;
    // The touch in progress (custom::Touch: a button acts only on a tap) and the buttons it was given, in its order.
    custom::Touch _touch;
    NSArray<UIButton*>* _touchButtons;
    MTKView* _metal;
    id<MTLCommandQueue> _queue;
    id<MTLRenderPipelineState> _pipeline;
    id<MTLTexture> _picture, _sceneTexture;
    UIView* _lines[5];   // The middle line, then the left, right, top and bottom borders.
    // Text for the person in the viewer, once in each eye at the same place in each picture (row 1078): the help on
    // both pages, the curve's value on the scene page. Every label and button stands inside a picture, off its edges,
    // the middle line and the borders (custom::pageRects, round 4).
    UILabel* _help[2];
    UILabel* _curve[2];
    // The page's whole set of buttons in each eye, in custom::pageRects' order (round 5, N2): a touch on either eye's does the same.
    UIButton* _placeButtons[2][2];
    UIButton* _sceneButtons[2][4];
    // The question's answers in each eye, at the place page's two places: "Stay" where "Go back" was, so a second tap
    // there does not leave (round 6).
    UIButton* _askButtons[2][2];
    NSString* _curveEnd;  // Set when a press found the curve at its end: said in the help until the next press.
    CGFloat _pixelsPerPoint, _zonePixels;
}
- (instancetype)initWithGeometry:(const custom::Geometry&)geometry name:(NSString*)name saved:(void (^)(NSString*))saved {
    self=[super initWithNibName:nil bundle:nil];
    if(self){_start=geometry;_name=[name copy];_saved=[saved copy];}
    return self;
}
- (UIInterfaceOrientationMask)supportedInterfaceOrientations {return UIInterfaceOrientationMaskLandscape;}
- (BOOL)prefersStatusBarHidden {return YES;}
- (UIButton*)button:(NSString*)title action:(SEL)action tag:(NSInteger)tag in:(UIView*)parent {
    UIButton* b=[UIButton buttonWithType:UIButtonTypeSystem];[b setTitle:title forState:UIControlStateNormal];
    b.titleLabel.numberOfLines=0;b.titleLabel.textAlignment=NSTextAlignmentCenter;
    // The way on in blue, leaving without saving in red, the rest dark.
    const bool main=tag==ActScene || tag==ActSave,loses=tag==ActLeave;
    FHRound(b,FHViewerColor(main?look::Accent:loses?look::ErrorCard:look::Row,main?1:0.92),FHViewerColor(main?look::Accent:loses?look::Error:look::Line),1);
    [b setTitleColor:FHViewerColor(main?look::OnAccent:loses?look::Error:look::Text) forState:UIControlStateNormal];
    b.titleLabel.font=[UIFont systemFontOfSize:15];b.titleLabel.adjustsFontSizeToFitWidth=YES;b.titleLabel.minimumScaleFactor=13.0/15;
    // The page reads every touch itself (round 6, finding 3): a button acts only on a tap, and a touch that travels is a
    // slide wherever it began. The action stays on the button for accessibility's own activation (not seen on a phone).
    b.tag=tag;b.userInteractionEnabled=NO;
    [b addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];[parent addSubview:b];
    return b;
}
- (void)viewDidLoad {
    [super viewDidLoad];self.view.backgroundColor=UIColor.blackColor;
    _editor=std::make_unique<custom::Editor>(_start,1);
    id<MTLDevice> device=MTLCreateSystemDefaultDevice();
    _metal=[[MTKView alloc] initWithFrame:self.view.bounds device:device];_metal.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    _metal.colorPixelFormat=MTLPixelFormatBGRA8Unorm;_metal.autoResizeDrawable=NO;_metal.opaque=YES;
    _metal.delegate=self;_metal.paused=YES;_metal.enableSetNeedsDisplay=YES;_metal.userInteractionEnabled=NO;
    [self.view addSubview:_metal];
    for(int i=0;i<5;++i){_lines[i]=line(i==0);[self.view addSubview:_lines[i]];}
    for(int eye=0;eye<2;++eye){_help[eye]=label(15,12);[self.view addSubview:_help[eye]];_curve[eye]=label(17,13);[self.view addSubview:_curve[eye]];}
    for(int eye=0;eye<2;++eye) {
        _placeButtons[eye][0]=[self button:NSLocalizedString(@"decoder_go_back",nil) action:@selector(goBack) tag:ActGoBack in:self.view];
        _placeButtons[eye][1]=[self button:FHText(@"custom_scene_button") action:@selector(showScene) tag:ActScene in:self.view];
        // Named by what straight lines do through the lenses, true at every value (round 4, finding 9).
        _sceneButtons[eye][0]=[self button:FHText(@"custom_curve_inward") action:@selector(bowInward) tag:ActInward in:self.view];
        _sceneButtons[eye][1]=[self button:FHText(@"custom_curve_outward") action:@selector(bowOutward) tag:ActOutward in:self.view];
        _sceneButtons[eye][2]=[self button:FHText(@"custom_place_button") action:@selector(showPlace) tag:ActPlace in:self.view];
        _sceneButtons[eye][3]=[self button:FHText(@"custom_save") action:@selector(save) tag:ActSave in:self.view];
        _askButtons[eye][0]=[self button:FHText(@"custom_stay") action:@selector(stay) tag:ActStay in:self.view];
        _askButtons[eye][1]=[self button:FHText(@"custom_leave") action:@selector(leave) tag:ActLeave in:self.view];
    }
    if(!device){[self fail:@"metal_unavailable"];return;}
    _queue=[device newCommandQueue];id<MTLLibrary> library=[device newDefaultLibrary];
    MTLRenderPipelineDescriptor* descriptor=[MTLRenderPipelineDescriptor new];
    descriptor.vertexFunction=[library newFunctionWithName:@"fullPanel"];descriptor.fragmentFunction=[library newFunctionWithName:@"customPixel"];
    descriptor.colorAttachments[0].pixelFormat=_metal.colorPixelFormat;
    NSError* error=nil;
    if(_queue && descriptor.vertexFunction && descriptor.fragmentFunction)_pipeline=[device newRenderPipelineStateWithDescriptor:descriptor error:&error];
    if(!_pipeline){[self fail:@"renderer_failed"];return;}
    SessionLog::shared().write("custom viewer: the picture's place, from "+std::string(_name.length?"the profile "+std::string(_name.UTF8String):std::string("the whole panel")));
}
// Nothing is drawn behind the person's back: a page that cannot draw says so and offers only Go back.
- (void)fail:(NSString*)key {
    _failed=YES;_metal.hidden=YES;
    for(UILabel* l:_help)l.text=NSLocalizedString(key,nil);
    for(int eye=0;eye<2;++eye){for(UIButton* b:_sceneButtons[eye])b.hidden=YES;for(UIButton* b:_askButtons[eye])b.hidden=YES;_placeButtons[eye][1].hidden=YES;}
}
- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];[self.navigationController setNavigationBarHidden:YES animated:NO];
    // The navigation's own ways back leave without the question: the swipe from the screen's leading edge, where the left
    // border's touch zone is, and on systems that have it a horizontal pan anywhere in the view (Apple's UINavigationController
    // page: interactivePopGestureRecognizer, interactiveContentPopGestureRecognizer). Both are held off while this page is
    // shown (round 6); the second is asked for by name, so no system version is assumed. Neither was seen on a phone.
    UIGestureRecognizer* back=self.navigationController.interactivePopGestureRecognizer;
    _popWasEnabled=back.enabled;back.enabled=NO;
    UIGestureRecognizer* pan=[self backPan];
    _panWasEnabled=pan.enabled;pan.enabled=NO;
}
- (void)viewWillDisappear:(BOOL)animated {
    [super viewWillDisappear:animated];[self.navigationController setNavigationBarHidden:NO animated:NO];
    self.navigationController.interactivePopGestureRecognizer.enabled=_popWasEnabled;
    [self backPan].enabled=_panWasEnabled;
}
- (UIGestureRecognizer*)backPan {
    UINavigationController* navigation=self.navigationController;
    return [navigation respondsToSelector:NSSelectorFromString(@"interactiveContentPopGestureRecognizer")]?[navigation valueForKey:@"interactiveContentPopGestureRecognizer"]:nil;
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    const CGFloat w=self.view.bounds.size.width,h=self.view.bounds.size.height;
    if(w<h || !self.view.window)return;
    const CGRect native=self.view.window.screen.nativeBounds;
    const auto panelWidth=static_cast<std::uint32_t>(MAX(native.size.width,native.size.height)),panelHeight=static_cast<std::uint32_t>(MIN(native.size.width,native.size.height));
    _pixelsPerPoint=panelWidth/w;
    if(_editor->geometry().panelWidth!=static_cast<int>(panelWidth) || _editor->geometry().panelHeight!=static_cast<int>(panelHeight)) {
        // A profile of another panel never reaches this page (the menu lists this phone's only); a new viewer starts here.
        _editor->setGeometry(custom::starting(panelWidth,panelHeight));
    }
    if(_zonePixels!=custom::PageLinePoints*_pixelsPerPoint) {
        _zonePixels=custom::PageLinePoints*_pixelsPerPoint;
        // A profile whose pictures are smaller than the pages need (made by hand, or at Standard's smallest under Display
        // Zoom) is not drawn under the buttons: the page starts from the whole panel and says so in both eyes, with what
        // a save does (round 6, finding 5); the profile itself stays in the file until a save (round 5, N7).
        custom::Geometry g=_editor->geometry();
        if(!custom::pageFits(g,_zonePixels)) {
            SessionLog::shared().write("custom viewer: the profile's pictures are smaller than this page needs; starting from the whole panel, said on the page");
            g=custom::starting(panelWidth,panelHeight);g.k1=_editor->geometry().k1;
            _reset=_name.length>0;
        }
        // A touch in progress lets go of the editor it was given before that editor is replaced.
        _touch.cancel();_touch=custom::Touch();
        _editor=std::make_unique<custom::Editor>(g,_zonePixels);
    }
    if(!_openedSet){_opened=_editor->geometry();_openedSet=YES;}
    _metal.drawableSize=CGSizeMake(panelWidth,panelHeight);
    if(!_failed && !_picture) {
        _picture=texture(_metal.device,panelWidth,panelHeight,false);_sceneTexture=texture(_metal.device,panelWidth,panelHeight,true);
        if(!_picture || !_sceneTexture){[self fail:@"renderer_failed"];}
    }
    [self refresh];
}
// Everything the geometry places: the lines, the curve's labels, the buttons of the page shown, and the picture.
- (void)refresh {
    if(!_pixelsPerPoint)return;
    const auto& g=_editor->geometry();const CGFloat k=1/_pixelsPerPoint,h=self.view.bounds.size.height;
    const CGFloat across=(g.left+g.middle)/2*k,down=(g.top+g.bottom)/2*k;
    place(_lines[0],CGRectMake(g.middle*k-1,0,2,h),down);
    place(_lines[1],CGRectMake(g.left*k,0,2,h),down);place(_lines[2],CGRectMake(g.right*k-2,0,2,h),down);
    place(_lines[3],CGRectMake(0,g.top*k,self.view.bounds.size.width,2),across);place(_lines[4],CGRectMake(0,g.bottom*k-2,self.view.bounds.size.width,2),across);
    for(UIView* line:_lines)line.hidden=_scene || _failed;
    const auto page=custom::pageRects(g,_scene);
    auto points=[k](const custom::Rect& r){return CGRectMake(r.x*k,r.y*k,r.width*k,r.height*k);};
    NSString* curve=[NSString stringWithFormat:FHText(@"custom_curve"),@(custom::curveValue(g.k1).c_str())];
    // The help in both eyes: on the scene page a curve set by hand outside the buttons' range says which button steps
    // it back (round 6, finding 8), then a press at the curve's end, then the page's help; on the place page the
    // question, then the reset note before the help until the person changes something (round 6, findings 3 and 5).
    NSString* help=nil;
    if(_scene) {
        const int beyond=custom::curveBeyond(g.k1);
        help=beyond<0?FHText(@"custom_curve_beyond_inward"):beyond>0?FHText(@"custom_curve_beyond_outward"):(_curveEnd ?: FHText(@"custom_scene_help"));
    } else if(_asking)help=FHText(@"custom_leave_question");
    else if(_reset && !custom::unsaved(_opened,g))help=[NSString stringWithFormat:@"%@\n%@",FHText(@"custom_reset_note"),FHText(@"custom_place_help")];
    else help=FHText(@"custom_place_help");
    for(int eye=0;eye<2;++eye) {
        _help[eye].frame=points(page.help[eye]);
        if(!_failed)_help[eye].text=help;
        _curve[eye].frame=points(page.curve[eye]);
        _curve[eye].text=curve;_curve[eye].hidden=!_scene || _failed;
    }
    const std::size_t each=custom::buttonsPerEye(_scene);
    for(int eye=0;eye<2;++eye) {
        for(int i=0;i<2;++i) {
            _placeButtons[eye][i].hidden=_scene || _asking || (_failed && i==1);
            _askButtons[eye][i].hidden=_scene || !_asking || _failed;
            if(!_scene){_placeButtons[eye][i].frame=points(page.buttons[eye*each+i]);_askButtons[eye][i].frame=_placeButtons[eye][i].frame;}
        }
        for(int i=0;i<4;++i){_sceneButtons[eye][i].hidden=!_scene || _failed;if(_scene)_sceneButtons[eye][i].frame=points(page.buttons[eye*each+i]);}
        if(_failed && _scene){_placeButtons[eye][0].hidden=NO;}
    }
    [_metal setNeedsDisplay];
}
// The buttons shown now, both eyes', in one list for custom::Touch.
- (NSArray<UIButton*>*)shownButtons {
    NSMutableArray<UIButton*>* shown=[NSMutableArray array];
    for(int eye=0;eye<2;++eye) {
        for(UIButton* b:_placeButtons[eye])if(!b.hidden)[shown addObject:b];
        for(UIButton* b:_askButtons[eye])if(!b.hidden)[shown addObject:b];
        for(UIButton* b:_sceneButtons[eye])if(!b.hidden)[shown addObject:b];
    }
    return shown;
}
// A finger resting on a button shows it pressed in both eyes (round 6): the twin carries the same tag.
- (void)showPressed {
    const int k=_touch.pressed();
    const NSInteger tag=k>=0 && k<static_cast<int>(_touchButtons.count)?_touchButtons[k].tag:0;
    for(int eye=0;eye<2;++eye) {
        for(UIButton* b:_placeButtons[eye])b.highlighted=tag && b.tag==tag;
        for(UIButton* b:_askButtons[eye])b.highlighted=tag && b.tag==tag;
        for(UIButton* b:_sceneButtons[eye])b.highlighted=tag && b.tag==tag;
    }
}
// Every touch is the page's own (round 6, finding 3): custom::Touch turns it into a tap on a button or a slide for the
// editor, by the travel settled at review (more than TapTravelPoints, 10 points, is a slide).
- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    if(!_pixelsPerPoint)return;
    const CGPoint p=[touches.anyObject locationInView:self.view];const CGFloat k=_pixelsPerPoint;
    _touchButtons=[self shownButtons];
    std::vector<custom::Rect> rects;
    for(UIButton* b in _touchButtons){const CGRect f=b.frame;rects.push_back({f.origin.x*k,f.origin.y*k,f.size.width*k,f.size.height*k});}
    // Only the place page slides; the scene page, the question and a page that cannot draw have buttons only.
    const bool slides=!_scene && !_failed && !_asking;
    _touch=custom::Touch(slides?_editor.get():nullptr,std::move(rects),custom::TapTravelPoints*k);
    _touch.begin(p.x*k,p.y*k);
    if(slides && !_touch.onButton() && _editor->target()!=custom::Target::None)SessionLog::shared().write(std::string("custom viewer: moving ")+custom::targetName(_editor->target()));
    [self showPressed];
}
- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    if(!_pixelsPerPoint)return;
    const CGPoint p=[touches.anyObject locationInView:self.view];
    if(_touch.move(p.x*_pixelsPerPoint,p.y*_pixelsPerPoint) && !_scene && !_failed && !_asking && _editor->target()!=custom::Target::None)
        SessionLog::shared().write(std::string("custom viewer: moving ")+custom::targetName(_editor->target())+", the slide began on a button");
    [self showPressed];[self refresh];
}
- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    const CGPoint p=[touches.anyObject locationInView:self.view];
    const int k=_touch.end(p.x*_pixelsPerPoint,p.y*_pixelsPerPoint);
    UIButton* pressed=k>=0 && k<static_cast<int>(_touchButtons.count)?_touchButtons[k]:nil;
    _touchButtons=nil;[self showPressed];[self refresh];
    if(pressed)[self act:pressed.tag];
}
- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {_touch.cancel();_touchButtons=nil;[self showPressed];[self refresh];}
- (void)act:(NSInteger)action {
    switch(action) {
        case ActGoBack:[self goBack];break;
        case ActScene:[self showScene];break;
        case ActInward:[self bowInward];break;
        case ActOutward:[self bowOutward];break;
        case ActPlace:[self showPlace];break;
        case ActSave:[self save];break;
        case ActStay:[self stay];break;
        case ActLeave:[self leave];break;
        default:break;
    }
}
// Work not saved is never dropped unasked (round 6, finding 3; settled: "Leave without saving this viewer?", "Leave",
// "Stay", in both eyes).
- (void)goBack {
    if(!_failed && custom::unsaved(_opened,_editor->geometry())){_asking=YES;SessionLog::shared().write("custom viewer: Go back with changes not saved, asked");[self refresh];return;}
    [self.navigationController popViewControllerAnimated:YES];
}
- (void)leave {SessionLog::shared().write("custom viewer: left without saving");_asking=NO;[self.navigationController popViewControllerAnimated:YES];}
- (void)stay {_asking=NO;[self refresh];}
- (void)showScene {_scene=YES;_asking=NO;SessionLog::shared().write("custom viewer: the calibration scene, curve "+custom::curveLabel(_editor->geometry().k1));[self refresh];}
- (void)showPlace {_scene=NO;_curveEnd=nil;[self refresh];}
- (void)stepCurve:(int)steps {
    auto g=_editor->geometry();
    // A press at the curve's end changes nothing, and says so in both eyes until the next press (round 5, N10).
    _curveEnd=custom::curveAtLimit(g.k1,steps)?(steps<0?FHText(@"custom_curve_end_inward"):FHText(@"custom_curve_end_outward")):nil;
    g.k1=custom::stepCurve(g.k1,steps);_editor->setGeometry(g);
    // October's letters stay in the log only (round 4): "+0.13 (D)".
    SessionLog::shared().write("custom viewer: curve "+custom::curveLabel(g.k1));
    [self refresh];
}
- (void)bowInward {[self stepCurve:-1];}
- (void)bowOutward {[self stepCurve:1];}
- (void)tell:(NSString*)message {
    UIAlertController* alert=[UIAlertController alertControllerWithTitle:nil message:message preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"decoder_go_back",nil) style:UIAlertActionStyleCancel handler:nil]];
    [self presentViewController:alert animated:YES completion:nil];
}
// "Save profile": the viewer's name, then the file; the same name on this phone is replaced only when the person says so.
- (void)save {
    UIAlertController* ask=[UIAlertController alertControllerWithTitle:FHText(@"custom_name") message:FHText(@"custom_name_note") preferredStyle:UIAlertControllerStyleAlert];
    NSString* suggested=_name.length?_name:FHText(@"custom_default_name");
    [ask addTextFieldWithConfigurationHandler:^(UITextField* field){field.text=suggested;}];
    __weak UIAlertController* weakAsk=ask;__weak FHCustomViewerController* weak=self;
    [ask addAction:[UIAlertAction actionWithTitle:FHText(@"custom_save") style:UIAlertActionStyleDefault handler:^(UIAlertAction* a){
        NSString* name=[weakAsk.textFields.firstObject.text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
        [weak saveAs:name.length?name:suggested confirmed:NO];
    }]];
    [ask addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"decoder_go_back",nil) style:UIAlertActionStyleCancel handler:nil]];
    [self presentViewController:ask animated:YES completion:nil];
}
- (void)saveAs:(NSString*)name confirmed:(BOOL)confirmed {
    custom::Profile profile{name.UTF8String ?: "",[FHViewerSettings phoneModel].UTF8String ?: "",_editor->geometry()};
    profile.orientation=[FHViewerSettings orientationOf:self.view.window];
    // A name the app saves is a name it reads (round 4, finding 1): checked by the reader's own rule first.
    if(custom::nameReason(profile.viewer)!=custom::Reason::None){[self tell:FHText(@"custom_name_invalid")];return;}
    NSString* error=nil;const auto file=[FHViewerSettings profileFileOrError:&error];
    if(error){[self tell:error];return;}
    const auto& g=profile.geometry;
    // The same name for this side only (round 5, N8): a profile made for the other side is another profile, kept.
    if(!confirmed && custom::find(file.profiles,profile.viewer,profile.phone,g.panelWidth,g.panelHeight,&profile.orientation)) {
        UIAlertController* replace=[UIAlertController alertControllerWithTitle:nil message:[NSString stringWithFormat:FHText(@"custom_replace"),name] preferredStyle:UIAlertControllerStyleAlert];
        __weak FHCustomViewerController* weak=self;
        [replace addAction:[UIAlertAction actionWithTitle:FHText(@"custom_replace_action") style:UIAlertActionStyleDestructive handler:^(UIAlertAction* a){[weak saveAs:name confirmed:YES];}]];
        [replace addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"decoder_go_back",nil) style:UIAlertActionStyleCancel handler:nil]];
        [self presentViewController:replace animated:YES completion:nil];
        return;
    }
    BOOL replaced=NO;
    if(![FHViewerSettings saveProfile:profile replaced:&replaced error:&error]){[self tell:error];return;}
    SessionLog::shared().write("custom viewer: saved "+custom::describe(profile));
    if(_saved)_saved(name);
    [self.navigationController popViewControllerAnimated:YES];
}
- (void)mtkView:(MTKView*)view drawableSizeWillChange:(CGSize)size {}
- (void)drawInMTKView:(MTKView*)view {
    id<MTLTexture> source=_scene?_sceneTexture:_picture;
    if(_failed || !_pipeline || !source)return;
    id<CAMetalDrawable> drawable=view.currentDrawable;MTLRenderPassDescriptor* pass=view.currentRenderPassDescriptor;
    if(!drawable || !pass || source.width!=drawable.texture.width || source.height!=drawable.texture.height)return;
    const FHCustom fit=custom::fit(_editor->geometry());
    id<MTLCommandBuffer> command=[_queue commandBuffer];id<MTLRenderCommandEncoder> encoder=[command renderCommandEncoderWithDescriptor:pass];
    if(!command || !encoder){[self fail:@"render_failed"];return;}
    [encoder setRenderPipelineState:_pipeline];[encoder setFragmentTexture:source atIndex:0];
    [encoder setFragmentBytes:&fit length:sizeof(fit) atIndex:0];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [encoder endEncoding];[command presentDrawable:drawable];[command commit];
}
@end
