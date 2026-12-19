// SPDX-License-Identifier: GPL-3.0-or-later
#import "CustomViewerPage.h"
#import <MetalKit/MetalKit.h>
#import "Text.h"
#import "ViewerSettings.h"
#include "Pattern.hpp"
#include "../Session/SessionLog.hpp"
#include <cstdio>
#include <memory>
#include <utility>
#include <vector>
using namespace flatheadset;
namespace {
// A touch zone's half width in points: Apple's 44-point touch target, halved (our choice, row 1106).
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
    l.backgroundColor=[UIColor colorWithWhite:0 alpha:0.75];l.font=[UIFont systemFontOfSize:size];l.adjustsFontSizeToFitWidth=YES;l.minimumScaleFactor=smallest/size;
    return l;
}
}
@interface FHCustomViewerController () <MTKViewDelegate>
@end
@implementation FHCustomViewerController {
    std::unique_ptr<custom::Editor> _editor;
    custom::Geometry _start;
    NSString* _name;
    void (^_saved)(NSString*);
    BOOL _scene, _failed;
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
- (UIButton*)button:(NSString*)title action:(SEL)action in:(UIView*)parent {
    UIButton* b=[UIButton buttonWithType:UIButtonTypeSystem];[b setTitle:title forState:UIControlStateNormal];
    b.titleLabel.numberOfLines=0;b.titleLabel.textAlignment=NSTextAlignmentCenter;b.backgroundColor=[UIColor colorWithWhite:0.12 alpha:0.9];
    b.titleLabel.font=[UIFont systemFontOfSize:15];b.titleLabel.adjustsFontSizeToFitWidth=YES;b.titleLabel.minimumScaleFactor=13.0/15;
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
    // The middle line yellow, the outer borders blue; none of them takes a touch (the page reads the touches itself).
    for(int i=0;i<5;++i) {
        _lines[i]=[[UIView alloc] init];_lines[i].userInteractionEnabled=NO;[self.view addSubview:_lines[i]];
        _lines[i].backgroundColor=i==0?[UIColor colorWithRed:1 green:0.85 blue:0.2 alpha:1]:[UIColor colorWithRed:0.2 green:0.8 blue:1 alpha:1];
    }
    for(int eye=0;eye<2;++eye){_help[eye]=label(15,12);[self.view addSubview:_help[eye]];_curve[eye]=label(17,13);[self.view addSubview:_curve[eye]];}
    for(int eye=0;eye<2;++eye) {
        _placeButtons[eye][0]=[self button:NSLocalizedString(@"decoder_go_back",nil) action:@selector(goBack) in:self.view];
        _placeButtons[eye][1]=[self button:FHText(@"custom_scene_button") action:@selector(showScene) in:self.view];
        // Named by what straight lines do through the lenses, true at every value (round 4, finding 9).
        _sceneButtons[eye][0]=[self button:FHText(@"custom_curve_inward") action:@selector(bowInward) in:self.view];
        _sceneButtons[eye][1]=[self button:FHText(@"custom_curve_outward") action:@selector(bowOutward) in:self.view];
        _sceneButtons[eye][2]=[self button:FHText(@"custom_place_button") action:@selector(showPlace) in:self.view];
        _sceneButtons[eye][3]=[self button:FHText(@"custom_save") action:@selector(save) in:self.view];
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
    for(int eye=0;eye<2;++eye){for(UIButton* b:_sceneButtons[eye])b.hidden=YES;_placeButtons[eye][1].hidden=YES;}
}
- (void)viewWillAppear:(BOOL)animated {[super viewWillAppear:animated];[self.navigationController setNavigationBarHidden:YES animated:NO];}
- (void)viewWillDisappear:(BOOL)animated {[super viewWillDisappear:animated];[self.navigationController setNavigationBarHidden:NO animated:NO];}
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
        // A profile whose pictures are smaller than the pages need (made by hand) is not drawn under the buttons: the page
        // starts from the whole panel and the log says so; the profile itself stays in the file until a save (round 5, N7).
        custom::Geometry g=_editor->geometry();
        if(!custom::pageFits(g,_zonePixels)){SessionLog::shared().write("custom viewer: the profile's pictures are smaller than this page needs; starting from the whole panel");g=custom::starting(panelWidth,panelHeight);g.k1=_editor->geometry().k1;}
        _editor=std::make_unique<custom::Editor>(g,_zonePixels);
    }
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
    _lines[0].frame=CGRectMake(g.middle*k-1,0,2,h);
    _lines[1].frame=CGRectMake(g.left*k,0,2,h);_lines[2].frame=CGRectMake(g.right*k-2,0,2,h);
    _lines[3].frame=CGRectMake(0,g.top*k,self.view.bounds.size.width,2);_lines[4].frame=CGRectMake(0,g.bottom*k-2,self.view.bounds.size.width,2);
    for(UIView* line:_lines)line.hidden=_scene || _failed;
    const auto page=custom::pageRects(g,_scene);
    auto points=[k](const custom::Rect& r){return CGRectMake(r.x*k,r.y*k,r.width*k,r.height*k);};
    NSString* curve=[NSString stringWithFormat:FHText(@"custom_curve"),@(custom::curveValue(g.k1).c_str())];
    for(int eye=0;eye<2;++eye) {
        _help[eye].frame=points(page.help[eye]);
        if(!_failed)_help[eye].text=_scene?(_curveEnd ?: FHText(@"custom_scene_help")):FHText(@"custom_place_help");
        _curve[eye].frame=points(page.curve[eye]);
        _curve[eye].text=curve;_curve[eye].hidden=!_scene || _failed;
    }
    const std::size_t each=custom::buttonsPerEye(_scene);
    for(int eye=0;eye<2;++eye) {
        for(int i=0;i<2;++i){_placeButtons[eye][i].hidden=_scene || (_failed && i==1);if(!_scene)_placeButtons[eye][i].frame=points(page.buttons[eye*each+i]);}
        for(int i=0;i<4;++i){_sceneButtons[eye][i].hidden=!_scene || _failed;if(_scene)_sceneButtons[eye][i].frame=points(page.buttons[eye*each+i]);}
        if(_failed && _scene){_placeButtons[eye][0].hidden=NO;}
    }
    [_metal setNeedsDisplay];
}
- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    if(_scene || _failed || !_pixelsPerPoint)return;
    const CGPoint p=[touches.anyObject locationInView:self.view];
    const auto target=_editor->begin(p.x*_pixelsPerPoint,p.y*_pixelsPerPoint);
    if(target!=custom::Target::None)SessionLog::shared().write(std::string("custom viewer: moving ")+custom::targetName(target));
}
- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    if(_scene || _failed || _editor->target()==custom::Target::None)return;
    const CGPoint p=[touches.anyObject locationInView:self.view];
    _editor->move(p.x*_pixelsPerPoint,p.y*_pixelsPerPoint);[self refresh];
}
- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {_editor->end();}
- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {_editor->end();}
- (void)goBack {[self.navigationController popViewControllerAnimated:YES];}
- (void)showScene {_scene=YES;SessionLog::shared().write("custom viewer: the calibration scene, curve "+custom::curveLabel(_editor->geometry().k1));[self refresh];}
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
