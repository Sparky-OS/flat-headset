// SPDX-License-Identifier: GPL-3.0-or-later
#import "Desktop.h"
#import <MetalKit/MetalKit.h>
#include <chrono>
@interface FHDesktopController () <MTKViewDelegate>
@end
@implementation FHDesktopController {
    std::shared_ptr<flatheadset::Frames> _frames;
    std::shared_ptr<flatheadset::DecoderChoice> _choice;
    std::shared_ptr<const flatheadset::Viewer> _viewer;
    std::shared_ptr<flatheadset::HeadsetVideo> _headset;
    UIView* _notice;
    id<MTLBuffer> _vertices[2];
    id<MTLBuffer> _indices[2];
    UIButton* _software;
    UIButton* _back;
    MTKView* _metal;
    id<MTLCommandQueue> _queue;
    id<MTLRenderPipelineState> _pipeline;
    id<MTLTexture> _texture;
    UILabel* _status;
    dispatch_semaphore_t _slots;
    NSUInteger _presentationEpoch;
    BOOL _failed, _showedFrame, _oldIdleDisabled, _holdingIdle, _offeringSoftware;
    std::chrono::steady_clock::time_point _started;
}
- (instancetype)initWithFrames:(std::shared_ptr<flatheadset::Frames>)frames decoderChoice:(std::shared_ptr<flatheadset::DecoderChoice>)choice viewer:(std::shared_ptr<const flatheadset::Viewer>)viewer headset:(std::shared_ptr<flatheadset::HeadsetVideo>)headset {
    self=[super initWithNibName:nil bundle:nil];if(self){_frames=std::move(frames);_choice=std::move(choice);_viewer=std::move(viewer);_headset=std::move(headset);}return self;
}
// The session's own clock (RdpSession marks the connection on it).
static std::int64_t sessionMilliseconds(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
// HEVC was chosen and the computer offered none: H.264 keeps showing, and the sentence is drawn once in each
// eye's half, as the Android arm draws it, so each eye reads it whole through the lenses.
- (void)showCodecNotice {
    NSString* notice=NSLocalizedString(@"headset_hevc_no_offer",nil);
    _notice=[[UIView alloc] initWithFrame:CGRectZero];_notice.userInteractionEnabled=NO;
    for(NSInteger eye=0;eye<2;++eye) {
        UILabel* label=[[UILabel alloc] initWithFrame:CGRectZero];label.tag=100+eye;label.text=notice;label.numberOfLines=0;
        label.textAlignment=NSTextAlignmentCenter;label.textColor=UIColor.whiteColor;label.backgroundColor=[UIColor colorWithWhite:0 alpha:0.8];
        [_notice addSubview:label];
    }
    [self.view addSubview:_notice];[self.view setNeedsLayout];
    if(self.onCodecNotice)self.onCodecNotice(notice);
}
- (UIInterfaceOrientationMask)supportedInterfaceOrientations {return UIInterfaceOrientationMaskLandscape;}
- (BOOL)prefersStatusBarHidden {return YES;}
- (BOOL)prefersHomeIndicatorAutoHidden {return YES;}
- (void)viewDidLoad {
    [super viewDidLoad];self.view.backgroundColor=UIColor.blackColor;
    _started=std::chrono::steady_clock::now();_slots=dispatch_semaphore_create(2);
    _status=[[UILabel alloc] initWithFrame:self.view.bounds];_status.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    _status.backgroundColor=UIColor.blackColor;_status.textColor=UIColor.whiteColor;_status.textAlignment=NSTextAlignmentCenter;_status.numberOfLines=0;
    _status.text=NSLocalizedString(@"waiting_picture",nil);
    id<MTLDevice> device=MTLCreateSystemDefaultDevice();
    _metal=[[MTKView alloc] initWithFrame:self.view.bounds device:device];_metal.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    _metal.colorPixelFormat=MTLPixelFormatBGRA8Unorm;_metal.autoResizeDrawable=NO;_metal.opaque=YES;
    _metal.delegate=self;_metal.paused=YES;_metal.enableSetNeedsDisplay=NO;
    [self.view addSubview:_metal];[self.view addSubview:_status];
    UIButton* stop=[UIButton buttonWithType:UIButtonTypeSystem];stop.frame=CGRectMake(20,20,120,48);
    stop.backgroundColor=[UIColor colorWithWhite:0 alpha:0.8];[stop setTitle:NSLocalizedString(@"stop_session",nil) forState:UIControlStateNormal];
    [stop addTarget:self action:@selector(stopDesktop) forControlEvents:UIControlEventTouchUpInside];[self.view addSubview:stop];
    _software=[UIButton buttonWithType:UIButtonTypeSystem];_software.hidden=YES;
    [_software setTitle:NSLocalizedString(@"continue_software",nil) forState:UIControlStateNormal];
    _software.titleLabel.numberOfLines=0;_software.titleLabel.textAlignment=NSTextAlignmentCenter;
    [_software addTarget:self action:@selector(chooseSoftware) forControlEvents:UIControlEventTouchUpInside];[self.view addSubview:_software];
    _back=[UIButton buttonWithType:UIButtonTypeSystem];_back.hidden=YES;
    [_back setTitle:NSLocalizedString(@"decoder_go_back",nil) forState:UIControlStateNormal];
    [_back addTarget:self action:@selector(stopDesktop) forControlEvents:UIControlEventTouchUpInside];[self.view addSubview:_back];
    if(!device){[self failWithKey:@"metal_unavailable"];return;}
    _queue=[device newCommandQueue];id<MTLLibrary> library=[device newDefaultLibrary];
    MTLRenderPipelineDescriptor* descriptor=[MTLRenderPipelineDescriptor new];descriptor.vertexFunction=[library newFunctionWithName:_viewer->mode==flatheadset::LensMode::Cardboard?@"lensVertex":@"fullPanel"];
    NSString* fragment=_viewer->mode==flatheadset::LensMode::None?@"desktopPixel":_viewer->mode==flatheadset::LensMode::ShineconFitD?@"fittedPixel":@"lensPixel";
    descriptor.fragmentFunction=[library newFunctionWithName:fragment];descriptor.colorAttachments[0].pixelFormat=_metal.colorPixelFormat;
    if(!_queue || !descriptor.vertexFunction || !descriptor.fragmentFunction){[self failWithKey:@"renderer_failed"];return;}
    NSError* error=nil;_pipeline=[device newRenderPipelineStateWithDescriptor:descriptor error:&error];
    if(!_pipeline){[self failWithKey:@"renderer_failed"];return;}
    if(_viewer->mode==flatheadset::LensMode::Cardboard)for(int eye=0;eye<2;++eye){
        const auto& mesh=_viewer->eyes[eye];
        _vertices[eye]=[device newBufferWithBytes:mesh.vertices.data() length:mesh.vertices.size()*sizeof(flatheadset::LensVertex) options:MTLResourceStorageModeShared];
        _indices[eye]=[device newBufferWithBytes:mesh.indices.data() length:mesh.indices.size()*sizeof(uint32_t) options:MTLResourceStorageModeShared];
        if(!_vertices[eye] || !_indices[eye]){[self failWithKey:@"renderer_failed"];return;}
    }
}
- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];[self.navigationController setNavigationBarHidden:YES animated:NO];
    if(!_failed){_oldIdleDisabled=UIApplication.sharedApplication.idleTimerDisabled;UIApplication.sharedApplication.idleTimerDisabled=YES;_holdingIdle=YES;}
}
- (void)viewWillDisappear:(BOOL)animated {
    [super viewWillDisappear:animated];_metal.paused=YES;_frames->close();
    [self releaseIdle];
    [self.navigationController setNavigationBarHidden:NO animated:NO];if(self.onStop)self.onStop();
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    const CGFloat w=self.view.bounds.size.width,h=self.view.bounds.size.height;
    _software.frame=CGRectMake(20,h*0.60,w-40,h*0.20);_back.frame=CGRectMake(20,h*0.82,w-40,h*0.14);
    if(_notice) {
        _notice.frame=CGRectMake(0,76,w,h*0.32);
        for(NSInteger eye=0;eye<2;++eye)[_notice viewWithTag:100+eye].frame=CGRectMake(eye*w/2+12,0,w/2-24,h*0.32);
    }
    if(_choice->state()==flatheadset::DecoderChoice::State::Waiting){_status.frame=CGRectMake(20,60,w-40,h*0.42);[self showDecoderChoice];return;}
    if(_failed || !self.view.window || self.view.bounds.size.width<self.view.bounds.size.height)return;
    UIScreen* screen=self.view.window.screen;CGRect native=screen.nativeBounds;
    _metal.drawableSize=CGSizeMake(MAX(native.size.width,native.size.height),MIN(native.size.width,native.size.height));
    _metal.preferredFramesPerSecond=screen.maximumFramesPerSecond;_metal.paused=NO;
}
- (void)releaseIdle {if(_holdingIdle){UIApplication.sharedApplication.idleTimerDisabled=_oldIdleDisabled;_holdingIdle=NO;}}
- (void)showDecoderChoice {
    if(!_offeringSoftware){++_presentationEpoch;_offeringSoftware=YES;}
    _texture=nil;_metal.hidden=YES;_metal.paused=YES;[self releaseIdle];
    _status.hidden=NO;_status.text=NSLocalizedString(@"hardware_decode_failed",nil);
    _software.hidden=NO;_back.hidden=NO;
}
- (void)chooseSoftware {
    if(!_choice->useSoftware())return;
    ++_presentationEpoch;_offeringSoftware=NO;_software.hidden=YES;_back.hidden=YES;_status.frame=self.view.bounds;
    _status.text=NSLocalizedString(@"software_decoding",nil);_started=std::chrono::steady_clock::now();
    _showedFrame=NO;_metal.hidden=NO;_metal.paused=NO;
    if(!_holdingIdle){_oldIdleDisabled=UIApplication.sharedApplication.idleTimerDisabled;UIApplication.sharedApplication.idleTimerDisabled=YES;_holdingIdle=YES;}
}
- (void)stopDesktop {[self.navigationController popViewControllerAnimated:YES];}
- (void)failWithKey:(NSString*)key {
    if(_failed)return;_choice->cancel();_software.hidden=YES;_back.hidden=YES;[self releaseIdle];_failed=YES;_metal.paused=YES;_metal.hidden=YES;_texture=nil;
    _status.hidden=NO;_status.text=NSLocalizedString(key,nil);_frames->close();if(self.onStop)self.onStop();
}
- (void)showSessionStatus:(NSString*)status terminal:(BOOL)terminal {
    if(_failed)return;
    if(terminal){_choice->cancel();_software.hidden=YES;_back.hidden=YES;_status.frame=self.view.bounds;[self releaseIdle];_frames->close();_failed=YES;_metal.paused=YES;_metal.hidden=YES;_texture=nil;_status.hidden=NO;_status.text=status;}
    else if(!_showedFrame && _choice->state()==flatheadset::DecoderChoice::State::Hardware)_status.text=NSLocalizedString(@"waiting_picture",nil);
}
- (void)mtkView:(MTKView*)view drawableSizeWillChange:(CGSize)size {}
- (void)drawInMTKView:(MTKView*)view {
    if(_failed || !_pipeline)return;
    if(!_frames->active()){[self releaseIdle];_metal.hidden=YES;_metal.paused=YES;_texture=nil;return;}
    if(_headset && !_notice && _headset->offerMissing(sessionMilliseconds()))[self showCodecNotice];
    if(_choice->state()==flatheadset::DecoderChoice::State::Waiting) {
        [self showDecoderChoice];[self.view setNeedsLayout];return;
    }
    if(!_showedFrame && std::chrono::steady_clock::now()-_started>std::chrono::seconds(45)){[self failWithKey:@"picture_timeout"];return;}
    // Do not consume or queue another frame while both GPU submissions are in use.
    if(dispatch_semaphore_wait(_slots,DISPATCH_TIME_NOW)!=0)return;
    id<CAMetalDrawable> drawable=view.currentDrawable;MTLRenderPassDescriptor* pass=view.currentRenderPassDescriptor;
    if(!drawable || !pass){dispatch_semaphore_signal(_slots);return;}
    if(auto frame=_frames->take()) {
        if(frame->width!=drawable.texture.width || frame->height!=drawable.texture.height || frame->width!=static_cast<unsigned>(_viewer->width) || frame->height!=static_cast<unsigned>(_viewer->height)){dispatch_semaphore_signal(_slots);[self failWithKey:@"render_failed"];return;}
        MTLTextureDescriptor* descriptor=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:frame->width height:frame->height mipmapped:NO];
        descriptor.usage=MTLTextureUsageShaderRead;descriptor.storageMode=MTLStorageModeShared;
        id<MTLTexture> next=[view.device newTextureWithDescriptor:descriptor];
        if(!next){dispatch_semaphore_signal(_slots);[self failWithKey:@"render_failed"];return;}
        [next replaceRegion:MTLRegionMake2D(0,0,frame->width,frame->height) mipmapLevel:0 withBytes:frame->pixels.data() bytesPerRow:static_cast<NSUInteger>(frame->width)*4];
        _texture=next;
    }
    if(!_texture){dispatch_semaphore_signal(_slots);return;}
    if(_texture.width!=drawable.texture.width || _texture.height!=drawable.texture.height){dispatch_semaphore_signal(_slots);[self failWithKey:@"render_failed"];return;}
    id<MTLCommandBuffer> command=[_queue commandBuffer];id<MTLRenderCommandEncoder> encoder=[command renderCommandEncoderWithDescriptor:pass];
    if(!command || !encoder){dispatch_semaphore_signal(_slots);[self failWithKey:@"render_failed"];return;}
    [encoder setRenderPipelineState:_pipeline];[encoder setFragmentTexture:_texture atIndex:0];
    if(_viewer->mode==flatheadset::LensMode::Cardboard){
        for(uint32_t eye=0;eye<2;++eye){
            [encoder setScissorRect:(MTLScissorRect){eye*_texture.width/2,0,_texture.width/2,_texture.height}];
            [encoder setVertexBuffer:_vertices[eye] offset:0 atIndex:0];
            [encoder setFragmentBytes:&eye length:sizeof(eye) atIndex:0];
            [encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangleStrip indexCount:_viewer->eyes[eye].indices.size() indexType:MTLIndexTypeUInt32 indexBuffer:_indices[eye] indexBufferOffset:0];
        }
    }else [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [encoder endEncoding];[command presentDrawable:drawable];
    __weak FHDesktopController* recipient=self;const auto slots=_slots;const auto epoch=_presentationEpoch;
    [command addCompletedHandler:^(id<MTLCommandBuffer> completed){
        dispatch_semaphore_signal(slots);
        const BOOL success=completed.status==MTLCommandBufferStatusCompleted;
        dispatch_async(dispatch_get_main_queue(), ^{FHDesktopController* strong=recipient;if(!strong || strong->_failed || strong->_presentationEpoch!=epoch)return;
            if(!success){[strong failWithKey:@"render_failed"];return;}
            if(strong->_frames->active() && strong->_choice->state()!=flatheadset::DecoderChoice::State::Waiting){strong->_showedFrame=YES;strong->_status.hidden=YES;}
        });
    }];
    [command commit];
}
@end
