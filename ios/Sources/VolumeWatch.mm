// SPDX-License-Identifier: GPL-3.0-or-later
#import "VolumeWatch.h"
#import <AVFoundation/AVFoundation.h>
#import <MediaPlayer/MediaPlayer.h>
#include "VolumeHome.hpp"
#include "VolumeWatch.hpp"
#include "../Session/SessionLog.hpp"
#include <memory>
using namespace flatheadset;
namespace {
void logLine(const std::string& line){SessionLog::shared().write(line);}
// The audio output in use, as Apple names it (AVAudioSession currentRoute: its outputs' portType and UID); empty: none is named.
std::string outputName(AVAudioSessionRouteDescription* route=AVAudioSession.sharedInstance.currentRoute) {
    AVAudioSessionPortDescription* port=route.outputs.firstObject;
    return port?std::string(port.portType.UTF8String)+"|"+port.UID.UTF8String:std::string();
}
// What outlives the desktop's screen: for as long as the app runs, and the volumes not given back in its settings.
osd::VolumeMemory& memory() {
    static osd::VolumeMemory kept([NSUserDefaults.standardUserDefaults stringForKey:@"volume.kept"].UTF8String ?: "",[](const std::string& text){
        [NSUserDefaults.standardUserDefaults setObject:[NSString stringWithUTF8String:text.c_str()] forKey:@"volume.kept"];});
    return kept;
}
// The context of the output volume's key-value observation (Apple: "You can observe changes to the value of this
// property by using Key-value observing").
void* VolumeContext=&VolumeContext;
// The phone's volume, set.
// Apple documents MPVolumeView as "A slider control for setting the system audio output volume", used "by embedding an instance
// of it in your view hierarchy", and "The volume slider is a UISlider object". Not documented by Apple: finding that slider
// among the view's subviews, moving it from code and sending its control events, and that iOS leaves out its own volume
// indicator while the view is on the screen. What to ask and what an answer means is VolumeKeeper's; this only passes values.
class SystemVolume : public osd::VolumeHands {
public:
    explicit SystemVolume(UIView* screen) {
        view_=[[MPVolumeView alloc] initWithFrame:CGRectMake(-2000,-2000,100,40)];view_.userInteractionEnabled=NO;[screen addSubview:view_];
    }
    ~SystemVolume() override {[view_ removeFromSuperview];}
    bool ready() override {return view_.window!=nil;}
    bool set(double volume) override {
        UISlider* slider=nil;for(UIView* part in view_.subviews)if([part isKindOfClass:UISlider.class])slider=(UISlider*)part;
        [slider setValue:static_cast<float>(volume) animated:NO];
        [slider sendActionsForControlEvents:UIControlEventValueChanged|UIControlEventTouchUpInside];
        return slider!=nil;
    }
    double read() override {return AVAudioSession.sharedInstance.outputVolume;}
    std::string output() override {return outputName();}
private:
    MPVolumeView* view_;
};
std::string said(NSError* error,const char* otherwise){return error.localizedDescription.UTF8String ?: otherwise;}
// The volume buttons, as the changes of the output volume (AVAudioSession outputVolume, observed by key-value
// observing as Apple's page says). The session is ambient, so other apps' sound mixes with ours and nothing is
// interrupted (Apple: "audio from other apps mixes with your audio"); it is activated to read the volume. Whether the
// observation needs an active session Apple's pages do not say; a failure is said on the band and in the log.
class SystemEars : public osd::VolumeEars {
public:
    SystemEars(FHVolumeWatch* to,void (^told)(BOOL)):to_(to),told_(told){}
    std::string listen() override {
        AVAudioSession* audio=AVAudioSession.sharedInstance;NSError* error=nil;
        if(![audio setCategory:AVAudioSessionCategoryAmbient error:&error] || ![audio setActive:YES error:&error])return said(error,"the audio session refused");
        if(!heard_)[audio addObserver:to_ forKeyPath:@"outputVolume" options:NSKeyValueObservingOptionNew context:VolumeContext];
        heard_=true;return {};
    }
    void ignore() override {
        if(!heard_)return;
        heard_=false;AVAudioSession* audio=AVAudioSession.sharedInstance;NSError* error=nil;
        [audio removeObserver:to_ forKeyPath:@"outputVolume" context:VolumeContext];
        if(![audio setActive:NO error:&error])SessionLog::shared().write("menu: the audio session did not end: "+said(error,"unknown"));
    }
    void readable(bool heard) override {told_(heard);}
    // The screen may be gone by then, so nothing of it is held.
    void lookLater(double seconds) override {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,static_cast<int64_t>(seconds*NSEC_PER_SEC)),dispatch_get_main_queue(),^{memory().look(outputName(),AVAudioSession.sharedInstance.outputVolume,logLine);});
    }
private:
    __unsafe_unretained FHVolumeWatch* to_; // It holds these ears; its dealloc ends the observation.
    void (^told_)(BOOL);bool heard_=false;
};
bool active(){return UIApplication.sharedApplication.applicationState==UIApplicationStateActive;}
// The pages without the desktop. There the control stands in the window for the moment it is needed: iOS leaves out its own volume
// indicator while it does.
class SystemHome : public osd::VolumeHomeHands {
public:
    explicit SystemHome(UIWindow* window):window_(window){}
    bool ready() override {return true;}
    bool set(double volume) override {control_=std::make_unique<SystemVolume>(window_);return control_->set(volume);}
    double read() override {return AVAudioSession.sharedInstance.outputVolume;}
    std::string output() override {return outputName();}
    void later(double seconds) override {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,static_cast<int64_t>(seconds*NSEC_PER_SEC)),dispatch_get_main_queue(),^{control_.reset();home.settled(active());});
    }
    osd::VolumeHome home{memory(),*this,logLine};
private:
    __weak UIWindow* window_;std::unique_ptr<SystemVolume> control_;
};
}
@implementation FHVolumeWatch {
    std::unique_ptr<SystemVolume> _hands;
    std::unique_ptr<SystemEars> _ears;
    std::unique_ptr<osd::VolumeWatch> _watch;
}
- (instancetype)initWithMenu:(osd::Menu*)menu on:(UIView*)screen readable:(void (^)(BOOL))readable {
    self=[super init];
    if(self) {
        _hands=std::make_unique<SystemVolume>(screen);_ears=std::make_unique<SystemEars>(self,readable);
        _watch=std::make_unique<osd::VolumeWatch>(*menu,*_hands,*_ears,logLine,&memory());
        NSNotificationCenter* center=[NSNotificationCenter defaultCenter];
        [center addObserver:self selector:@selector(becameActive) name:UIApplicationDidBecomeActiveNotification object:nil];
        [center addObserver:self selector:@selector(resignedActive) name:UIApplicationWillResignActiveNotification object:nil];
        [center addObserver:self selector:@selector(audioRouteChanged:) name:AVAudioSessionRouteChangeNotification object:nil];
        [center addObserver:self selector:@selector(audioInterrupted:) name:AVAudioSessionInterruptionNotification object:nil];
    }
    return self;
}
- (void)dealloc {_ears->ignore();[[NSNotificationCenter defaultCenter] removeObserver:self];}
- (osd::Front)front {return {static_cast<bool>(self.visible),active()};}
- (BOOL)listening {return _watch->listening();}
- (BOOL)kept {return _watch->kept();}
- (double)raised {return _watch->raised();}
- (void)opened {_watch->opened(osd::steadySeconds());}
- (void)tick:(double)t {_watch->tick(t);}
- (void)appLeft {_watch->appLeft();}
- (void)closed:(const char*)why {_watch->closed(why);}
- (void)endScreen {_watch->endScreen([self front],osd::steadySeconds());}
- (void)becameActive {_watch->becameActive([self front],osd::steadySeconds());}
- (void)resignedActive {_watch->resignedActive();}
- (void)observeValueForKeyPath:(NSString*)path ofObject:(id)object change:(NSDictionary<NSKeyValueChangeKey,id>*)change context:(void*)context {
    if(context!=VolumeContext){[super observeValueForKeyPath:path ofObject:object change:change context:context];return;}
    // Apple does not say on which thread the change arrives: the value and its time are copied, the menu is worked on the
    // main thread.
    const double value=[change[NSKeyValueChangeNewKey] doubleValue],at=osd::steadySeconds();
    __weak FHVolumeWatch* weak=self;
    dispatch_async(dispatch_get_main_queue(),^{FHVolumeWatch* strong=weak;if(strong)strong->_watch->changed(value,at);});
}
// Apple's page does not say on which thread this comes, so the work is done on the main thread.
- (void)audioRouteChanged:(NSNotification*)notification {
    const unsigned long reason=[notification.userInfo[AVAudioSessionRouteChangeReasonKey] unsignedLongValue];
    __weak FHVolumeWatch* weak=self;
    dispatch_async(dispatch_get_main_queue(),^{FHVolumeWatch* strong=weak;if(strong)strong->_watch->routeChanged(reason,osd::steadySeconds());});
}
// Apple: "The system posts this notification on the main thread."
- (void)audioInterrupted:(NSNotification*)notification {
    if([notification.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue]==AVAudioSessionInterruptionTypeBegan)_watch->interruptionBegan();
    else _watch->interruptionEnded([self front],osd::steadySeconds());
}
@end
// The app holds it from its start to its end, so nothing here is taken down.
@implementation FHVolumeHome {std::unique_ptr<SystemHome> _hands;}
- (instancetype)initIn:(UIWindow*)window {
    self=[super init];
    if(self) {
        _hands=std::make_unique<SystemHome>(window);NSNotificationCenter* center=[NSNotificationCenter defaultCenter];
        [center addObserver:self selector:@selector(becameActive) name:UIApplicationDidBecomeActiveNotification object:nil];
        [center addObserver:self selector:@selector(audioRouteChanged:) name:AVAudioSessionRouteChangeNotification object:nil];
    }
    return self;
}
- (void)becameActive {_hands->home.becameActive();}
- (void)audioRouteChanged:(NSNotification*)notification {
    const std::string before=outputName(notification.userInfo[AVAudioSessionRouteChangePreviousRouteKey]);
    dispatch_async(dispatch_get_main_queue(),^{_hands->home.routeChanged(before,active());});
}
@end
