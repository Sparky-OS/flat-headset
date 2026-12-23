// SPDX-License-Identifier: GPL-3.0-or-later
#import "Desktop.h"
#import <AVFoundation/AVFoundation.h>
#import <GameController/GameController.h>
#import <MediaPlayer/MediaPlayer.h>
#import <MetalKit/MetalKit.h>
#import "Text.h"
#import "Look.h"
#include "EyeCard.hpp"
#include "EyeLayout.hpp"
#include "OsdMenu.hpp"
#include "PoseBand.hpp"
#include "Pattern.hpp"
#include "VolumeKeeper.hpp"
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
        // Both come only from the computer's STATUS (KRdp's StaleInput: no pose it accepted for 100 ms, then 250 ms); the
        // phone's own sends never stop for them, so the band says what the computer reports (round 10, settled point 4),
        // and no more: what the computer then does with its view is the computer's (continuation 11, settled point 3: the
        // Android arm's two sentences and keys, word for word).
        case pose::StatusText::Stale:return FHText(@"stereopose_no_fresh_pose");
        case pose::StatusText::Lost:return FHText(@"stereopose_no_fresh_pose_off");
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
// What the volume buttons cannot press now (VolumeKeys.hpp; round 9, settled point 3: at an end the button is not seen,
// near it a hold is not), with what to press; nil when both are seen. Said once: in the menu's strip while it is open, by the
// band otherwise (osd::bandSaysVolume).
NSString* noticeText(osd::Notice notice) {
    switch(notice) {
        case osd::Notice::UpNotSeen:return FHText(@"osd_up_not_seen");
        case osd::Notice::UpHoldNotSeen:return FHText(@"osd_up_hold_not_seen");
        case osd::Notice::DownNotSeen:return FHText(@"osd_down_not_seen");
        case osd::Notice::DownHoldNotSeen:return FHText(@"osd_down_hold_not_seen");
        case osd::Notice::BarHoldNotSeen:return FHText(@"osd_bar_hold_not_seen");
        case osd::Notice::BarUpNotSeen:return FHText(@"osd_bar_up_not_seen");
        case osd::Notice::BarDownNotSeen:return FHText(@"osd_bar_down_not_seen");
        case osd::Notice::MakeRoom:return FHText(@"osd_make_room");
        case osd::Notice::NotKept:return FHText(@"osd_volume_not_kept");
        case osd::Notice::None:break;
    }
    return nil;
}
}

static CGRect frameOf(const EyeRect& r){return CGRectMake(r.x,r.y,r.width,r.height);}
// A card in its place; one lower than its corners are round is a pill.
static void placeCard(UIView* card,const EyeRect& r){card.frame=frameOf(r);card.layer.cornerRadius=std::min<CGFloat>(look::Radius,r.height/2);}
static UIColor* toneColor(EyeTone tone){return FHViewerColor(tone==EyeTone::Plain?look::Accent:tone==EyeTone::Warning?look::Warning:look::Error);}
// Nothing here is a control: each part is drawn in both eyes, and none takes a touch.
static UILabel* eyeLabel(CGFloat points,CGFloat floor,NSInteger lines) {
    UILabel* label=[[UILabel alloc] init];label.numberOfLines=lines;label.font=[UIFont systemFontOfSize:points];
    label.adjustsFontSizeToFitWidth=YES;label.minimumScaleFactor=floor/points;label.textColor=FHViewerColor(look::Text);return label;
}
static UIImageView* eyeSymbol(UIImage* image,UIColor* tint) {
    UIImageView* view=[[UIImageView alloc] initWithImage:image];view.contentMode=UIViewContentModeScaleAspectFit;view.tintColor=tint;return view;
}
// One element for the person in the viewer: the same text in both eyes' halves, at the same place (EyeLayout.hpp), on a rounded card.
@interface FHEyePair : UIView
- (instancetype)initWithElement:(EyeElement)element covering:(BOOL)covering;
@property(nonatomic) EyeElement element;
@property(nonatomic,copy) NSString* text;
@property(nonatomic) EyeTone tone; // The card's edge.
// The desktop's own cards: what it says and how that looks, and whose badge stands over it.
- (void)say:(NSString*)text as:(Desk)what;
@property(nonatomic) BOOL tracked;
// The pose band: its first lines, what matters, over the rest.
- (void)showTitle:(NSString*)title rest:(NSString*)rest;
// Nothing drawn, the element kept: the pose band while tracking works (row 1090). Nothing takes a touch (round 8: the
// band's tap to recenter went once the volume buttons opened the menu, which recenters).
@property(nonatomic) BOOL quiet;
// The pose band is as high as its text (EyeLayout's bandInBothEyes); BANDTOP is where it begins now, the view's height while
// it draws nothing, and ONBAND is told when that may have changed (the menu stands above it, osd::menuAbove).
@property(nonatomic,readonly) CGFloat bandTop;
@property(nonatomic,copy) void (^onBand)(void);
@end
@implementation FHEyePair {
    UIView* _card[2];
    UIView* _rail[2];
    UILabel* _eyes[2];
    UIView* _badge[2];
    UIImageView *_sign[2],*_mark[2];
    UILabel* _name[2];
    UIActivityIndicatorView* _busy[2];
}
- (instancetype)initWithElement:(EyeElement)element covering:(BOOL)covering {
    self=[super initWithFrame:CGRectZero];if(!self)return nil;
    _element=element;self.backgroundColor=covering?UIColor.blackColor:UIColor.clearColor;self.userInteractionEnabled=NO;
    const BOOL band=element==EyeElement::PoseBand;
    for(int eye=0;eye<2;++eye) {
        _card[eye]=[[UIView alloc] init];[self addSubview:_card[eye]];
        _rail[eye]=[[UIView alloc] init];_rail[eye].hidden=!band;[_card[eye] addSubview:_rail[eye]];
        // Round 11 (settled point 7): the band's text is never drawn under 12 points, the smallest the place pages allow; its sentences
        // are written to fit (the rig's menu pages check them at 12). Continuation 12: the end screen's line keeps the same floor.
        _eyes[eye]=eyeLabel(band?12:15,12,0);
        _eyes[eye].textAlignment=band?NSTextAlignmentNatural:NSTextAlignmentCenter;[self addSubview:_eyes[eye]];
        if(!headed(element))continue;
        UIColor* accent=FHViewerColor(look::Accent);
        _badge[eye]=[[UIView alloc] init];FHRound(_badge[eye],FHViewerColor(look::Row),accent,1.5);[self addSubview:_badge[eye]];
        _sign[eye]=eyeSymbol(nil,accent);[self addSubview:_sign[eye]];_name[eye]=eyeLabel(13,10,1);_name[eye].textColor=accent;[self addSubview:_name[eye]];
        _mark[eye]=eyeSymbol(nil,accent);[self addSubview:_mark[eye]];
        _busy[eye]=[[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleMedium];_busy[eye].color=accent;_busy[eye].hidesWhenStopped=YES;[self addSubview:_busy[eye]];
    }
    if(headed(element))self.tracked=NO;
    self.tone=EyeTone::Plain;
    return self;
}
- (void)setElement:(EyeElement)element {_element=element;[self setNeedsLayout];}
- (void)setTone:(EyeTone)tone {_tone=tone;for(int eye=0;eye<2;++eye){FHRound(_card[eye],FHViewerColor(look::Card,0.95),toneColor(tone),1.5);_rail[eye].backgroundColor=toneColor(tone);}}
- (void)setTracked:(BOOL)tracked {_tracked=tracked;for(int eye=0;eye<2;++eye){_sign[eye].image=[UIImage imageNamed:tracked?@"OrbitMark":@"FlatMark"];_name[eye].text=tracked?@"iStereoVR":@"Flat Headset";}}
- (void)say:(NSString*)text as:(Desk)what {
    const auto card=cardOf(what);self.tone=card.tone;self.text=text;const bool busy=card.mark==EyeMark::Busy;
    UIImage* mark=busy?nil:FHSymbol(card.mark==EyeMark::Stopped?@"stop.fill":card.mark==EyeMark::Warning?@"exclamationmark.triangle.fill":@"xmark.octagon.fill");
    for(int eye=0;eye<2;++eye){_mark[eye].image=mark;_mark[eye].tintColor=toneColor(card.tone);if(busy)[_busy[eye] startAnimating];else [_busy[eye] stopAnimating];}
}
- (void)setText:(NSString*)text {_text=[text copy];_eyes[0].text=_text;_eyes[1].text=_text;[self bandChanged];}
- (void)showTitle:(NSString*)title rest:(NSString*)rest {
    NSMutableAttributedString* all=[[NSMutableAttributedString alloc] initWithString:title attributes:@{NSFontAttributeName:[UIFont systemFontOfSize:12 weight:UIFontWeightSemibold]}];
    if(rest.length)[all appendAttributedString:[[NSAttributedString alloc] initWithString:[@"\n" stringByAppendingString:rest] attributes:@{NSForegroundColorAttributeName:FHViewerColor(look::Second)}]];
    _eyes[0].attributedText=all;_eyes[1].attributedText=all;[self bandChanged];
}
- (void)setQuiet:(BOOL)quiet {_quiet=quiet;for(int eye=0;eye<2;++eye)_card[eye].hidden=_eyes[eye].hidden=quiet;[self bandChanged];}
- (void)bandChanged {if(_element!=EyeElement::PoseBand)return;[self setNeedsLayout];if(self.onBand)self.onBand();}
// Continuation 14, settled point 9: the band's rectangles from its own text laid out at the band's width (Apple's sizeThatFits),
// so no line is cut in any language.
- (std::array<EyeRect,2>)bandEyes {
    const CGFloat w=self.bounds.size.width,h=self.bounds.size.height;
    const CGFloat across=cardText(EyeElement::PoseBand,inBothEyes(EyeElement::PoseBand,w,h)[0]).width;
    return bandInBothEyes(w,h,std::ceil([_eyes[0] sizeThatFits:CGSizeMake(across,CGFLOAT_MAX)].height));
}
- (CGFloat)bandTop {return _quiet || self.hidden?self.bounds.size.height:[self bandEyes][0].y;}
- (void)layoutSubviews {
    [super layoutSubviews];
    const auto eyes=_element==EyeElement::PoseBand?[self bandEyes]:inBothEyes(_element,self.bounds.size.width,self.bounds.size.height);
    for(int eye=0;eye<2;++eye) {
        placeCard(_card[eye],eyes[eye]);_eyes[eye].frame=frameOf(cardText(_element,eyes[eye]));
        _rail[eye].frame=CGRectMake(0,0,BandRail,eyes[eye].height);
        if(!headed(_element))continue;
        const auto head=cardHead(eyes[eye]);
        placeCard(_badge[eye],head.badge);_sign[eye].frame=frameOf(head.sign);_name[eye].frame=frameOf(head.name);_mark[eye].frame=_busy[eye].frame=frameOf(head.mark);
    }
}
@end

// iStereoVR's on-screen menu (round 7), drawn once in each eye at the same place (row 1078) and only while it is open: a
// card with the mode's badge, its two rows, the marked one lit, or the brightness line over its ten steps, and what each volume
// button does (osd::parts); under the card, the notice of what the volume buttons cannot press there (round 8; round 9: the button
// at an end, a hold near it). Nothing takes a touch, and nothing looks as if it did.
@interface FHMenuPair : UIView
- (void)showView:(const osd::View&)view;
// The pose band, which the menu stands above when its text is high (osd::menuAbove).
@property(nonatomic,weak) FHEyePair* band;
@end
@implementation FHMenuPair {
    struct Eye {
        UIView *box,*badge,*notice,*reason;UIImageView *mark,*cue,*noticeIcon,*reasonIcon;UILabel *name,*noticeText,*reasonText;
        std::array<UIView*,2> rows;std::array<UIImageView*,2> icons;std::array<UILabel*,2> words;std::array<UIView*,10> steps,lit;
    } _eyes[2];
    osd::View _view;
}
- (UIView*)card:(unsigned)fill edge:(UIColor*)edge {UIView* v=[[UIView alloc] init];FHRound(v,FHViewerColor(fill,0.95),edge,1.5);[self addSubview:v];return v;}
- (instancetype)initWithFrame:(CGRect)frame {
    self=[super initWithFrame:frame];if(!self)return nil;
    self.userInteractionEnabled=NO;self.hidden=YES;self.backgroundColor=UIColor.clearColor;
    UIColor* accent=FHViewerColor(look::Accent);
    for(Eye& e:_eyes) {
        const auto add=[&](auto* view){[self addSubview:view];return view;};
        e.box=[self card:look::Card edge:accent];
        e.badge=[self card:look::Row edge:accent];e.mark=add(eyeSymbol([UIImage imageNamed:@"OrbitMark"],accent));
        e.name=add(eyeLabel(13,12,1));e.name.text=@"iStereoVR";e.name.textColor=accent; // Written the same in every language.
        for(int i=0;i<2;++i) {
            e.rows[i]=[self card:look::Row edge:FHViewerColor(look::Line)];
            e.icons[i]=add(eyeSymbol(FHSymbol(osd::Entries[i]==osd::Entry::Recenter?@"scope":@"sun.max.fill"),accent));
            e.words[i]=add(eyeLabel(20,12,1));
        }
        for(auto& s:e.steps){s=add([[UIView alloc] init]);s.backgroundColor=FHViewerColor(look::Empty);s.layer.cornerRadius=4;}
        for(auto& s:e.lit){s=add([[UIView alloc] init]);s.backgroundColor=accent;s.layer.cornerRadius=4;}
        e.cue=add([[UIImageView alloc] init]);e.cue.contentMode=UIViewContentModeScaleAspectFit;
        // Round 11 (settled point 7): 15 points, never under 12.
        e.notice=[self card:look::WarningCard edge:FHViewerColor(look::Warning)];e.noticeIcon=add(eyeSymbol(FHSymbol(@"speaker.wave.2.fill"),FHViewerColor(look::Warning)));e.noticeText=add(eyeLabel(15,12,4));
        // Continuation 13, settled point 1: Recenter refused, the band's own first line for the state under Recenter, in its row.
        e.reason=[self card:look::ErrorCard edge:FHViewerColor(look::Error)];e.reasonIcon=add(eyeSymbol(FHSymbol(@"xmark.octagon.fill"),FHViewerColor(look::Error)));e.reasonText=add(eyeLabel(15,12,3));
    }
    return self;
}
- (void)showView:(const osd::View&)view {_view=view;self.hidden=view.page==osd::Page::Closed;[self setNeedsLayout];}
- (void)layoutSubviews {
    [super layoutSubviews];
    const auto eyes=inBothEyes(EyeElement::Menu,self.bounds.size.width,self.bounds.size.height);
    const CGFloat bandTop=self.band?self.band.bandTop:self.bounds.size.height;
    const bool bar=_view.page==osd::Page::Brightness,refused=_view.refused,notice=_view.notice!=osd::Notice::None;
    NSString* level=[NSString stringWithFormat:FHText(@"osd_brightness_level"),@(static_cast<int>(std::lround(_view.brightness*100)))];
    for(int eye=0;eye<2;++eye) {
        Eye& e=_eyes[eye];
        const auto box=osd::menuAbove(_view,eyes[eye],bandTop);
        const auto parts=osd::parts(_view,box);
        const auto place=[&](const EyeRect& r,double icon,UIImageView* symbol,UILabel* label){const auto in=parts.labelled(r,icon);symbol.frame=frameOf(in.icon);label.frame=frameOf(in.text);};
        placeCard(e.box,box);
        placeCard(e.badge,parts.badge);place(parts.badge,17,e.mark,e.name);
        e.cue.frame=frameOf(parts.cue);e.cue.image=[UIImage imageNamed:bar?@"CueBrightness":@"CueMain"];
        for(int i=0;i<2;++i) {
            const osd::Entry entry=osd::Entries[bar?1:i];
            const bool reason=refused && entry==osd::Entry::Recenter,marked=!bar && entry==_view.marked;
            const EyeRect& row=reason?parts.refusedTitle:parts.rows[i];
            placeCard(e.rows[i],row);place(row,24,e.icons[i],e.words[i]);
            e.rows[i].hidden=bar;e.icons[i].hidden=e.words[i].hidden=bar && i==1;
            if(i==0)e.icons[i].image=FHSymbol(bar?@"sun.max.fill":@"scope");
            e.words[i].text=bar?level:(entry==osd::Entry::Recenter?FHText(@"osd_recenter"):FHText(@"osd_brightness"));
            e.rows[i].backgroundColor=FHViewerColor(marked?look::Accent:look::Row);
            e.words[i].textColor=FHViewerColor(marked?look::OnAccent:look::Text);e.icons[i].tintColor=FHViewerColor(marked?look::OnAccent:look::Accent);
        }
        for(std::size_t i=0;i<e.steps.size();++i){e.steps[i].frame=frameOf(parts.steps[i]);e.lit[i].frame=frameOf(parts.lit[i]);e.steps[i].hidden=e.lit[i].hidden=!bar;}
        placeCard(e.notice,parts.notice);place(parts.notice,20,e.noticeIcon,e.noticeText);
        e.notice.hidden=e.noticeIcon.hidden=e.noticeText.hidden=!notice;e.noticeText.text=noticeText(_view.notice);
        placeCard(e.reason,parts.refused);place(parts.refused,20,e.reasonIcon,e.reasonText);
        e.reason.hidden=e.reasonIcon.hidden=e.reasonText.hidden=!refused;e.reasonText.text=poseText(static_cast<pose::StatusText>(_view.line));
    }
}
@end

namespace {
// What the menu does on the phone: draws itself, asks the pose channel to recenter (the band's model answers for a refusal,
// continuation 12, settled point 1), reads and sets the screen's brightness (Apple's UIScreen brightness: kept until the
// phone is locked, then the person's own setting returns), writes each act to the session's log, and goes back as Go
// back does once the session ended (settled point 2).
class MenuScreen final : public osd::Screen {
public:
    // BAND: the band's labels, told the volume's notice so the band says it whenever it speaks (round 9, settled point
    // 3); MODEL: the band's state; both owned by the same screen, made before this and destroyed after it.
    MenuScreen(FHMenuPair* pair,UIView* view,std::shared_ptr<PoseLink> link,const PoseBand* model,std::function<void(const osd::View&)> band,std::function<void()> back)
        :pair_(pair),view_(view),link_(std::move(link)),model_(model),band_(std::move(band)),back_(std::move(back)){}
    void show(const osd::View& view) override {[pair_ showView:view];if(band_)band_(view);}
    osd::Recenter recenter() override {return model_->recenter(link_?link_->requestRecenter():pose::RecenterAnswer::NoChannel);}
    double brightness() override {UIScreen* screen=view_.window.screen;return screen?screen.brightness:0.5;}
    void setBrightness(double value) override {UIScreen* screen=view_.window.screen;if(screen)screen.brightness=value;}
    void log(const std::string& line) override {SessionLog::shared().write(line);}
    void goBack() override {if(back_)back_();}
private:
    __weak FHMenuPair* pair_;
    __weak UIView* view_;
    std::shared_ptr<PoseLink> link_;
    const PoseBand* model_;
    std::function<void(const osd::View&)> band_;
    std::function<void()> back_;
};
// The band's two labels as PoseBand sees them (round 4): its text and its quiet state go to both eyes' labels. Its third
// line (round 8) is where the person first meets the menu, whenever the band speaks: the volume buttons open it and the
// phone's volume changes with each press (iOS's rule), or, when the app cannot read the volume, that the buttons cannot
// open it. Round 9 (settled point 3): when the volume stands where a button or its hold is not seen, the line says that
// instead, with what to press, from the start of the session on; not while the open menu says it (osd::bandSaysVolume).
class EyePairLabels final : public PoseBand::Labels {
public:
    explicit EyePairLabels(FHEyePair* pair):pair_(pair){}
    void show(pose::StatusText text,std::uint16_t source,std::uint16_t rate) override {
        text_=text;source_=source;rate_=rate;shown_=true;draw();
    }
    void setQuiet(bool quiet) override {pair_.quiet=quiet;}
    void setRecovery(pose::Recovery what) override {if(what==recovery_)return;recovery_=what;draw();}
    void setCancelled(bool said,bool alone) override {if(said==cancelled_ && alone==alone_)return;cancelled_=said;alone_=alone;draw();}
    void setVolumeReadable(bool readable){readable_=readable;if(shown_)draw();}
    void setVolumeKept(bool kept){if(kept==kept_)return;kept_=kept;if(shown_)draw();}
    void setMenu(const osd::View& view) {
        const bool says=osd::bandSaysVolume(view);
        if(view.notice==notice_ && says==says_)return;
        notice_=view.notice;says_=says;if(shown_)draw();
    }
private:
    NSString* volumeLine() const {
        if(!readable_)return FHText(@"osd_volume_unreadable");
        if(NSString* notice=noticeText(notice_))return notice;
        return kept_?FHText(@"osd_volume_kept_band"):FHText(@"osd_volume_band");
    }
    // The state (continuation 14, settled points 7 and 8, and continuation 15, points 2 and 7: followed by what brings head
    // tracking back, for the ends where something does), the source, the volume line unless the open menu says it; first a
    // cancelled recenter's reason (point 10), alone while head tracking works.
    void draw() {
        pair_.tone=cancelled_?EyeTone::Failure:toneOf(text_);
        if(cancelled_ && alone_){[pair_ showTitle:poseText(pose::StatusText::PcMissing) rest:nil];return;}
        NSString* state=poseText(text_);
        if(recovery_==pose::Recovery::NewSession)state=[NSString stringWithFormat:@"%@\n%@",state,FHText(@"stereopose_reconnect")];
        if(recovery_==pose::Recovery::Update)state=[NSString stringWithFormat:@"%@\n%@",state,FHText(@"stereopose_update")];
        if(cancelled_)state=[NSString stringWithFormat:@"%@\n%@",poseText(pose::StatusText::PcMissing),state];
        NSString* rest=poseSource(source_,rate_);
        if(says_)rest=[NSString stringWithFormat:@"%@\n%@",rest,volumeLine()];
        [pair_ showTitle:state rest:rest];
    }
    __weak FHEyePair* pair_;
    pose::StatusText text_=pose::StatusText::Pending;std::uint16_t source_=0,rate_=0;bool shown_=false,readable_=true,kept_=false,says_=true,cancelled_=false,alone_=false;pose::Recovery recovery_=pose::Recovery::None;
    osd::Notice notice_=osd::Notice::None;
};
// The phone's volume, set (row 762i, continuation 19; Daniel, 2026-12-22: "it should read the volume and keep it (restore)").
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
private:
    MPVolumeView* view_;
};
// Seconds on the menu's one steady clock, the one the computer's keys are stamped on as they arrive (osd::MessageKeys).
double menuClock(){return osd::steadySeconds();}
// The context of the output volume's key-value observation (Apple: "You can observe changes to the value of this
// property by using Key-value observing").
void* VolumeContext=&VolumeContext;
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
    // Continuation 12, settled point 2: the tracked mode's end screen adds "Press a volume button to go back." in both eyes,
    // and a volume button then goes back; _leaving: the screen is going (Go back, by hand or by a key, acts once).
    FHEyePair* _endKeys;
    BOOL _endByKey, _leaving;
    PoseBand _bandModel;                       // The band's state, kept from the first status on (PoseBand.hpp).
    std::unique_ptr<EyePairLabels> _bandLabels;
    // Round 7, iStereoVR only: the on-screen menu, its view in both eyes, and a game controller as its two keys. Round 8:
    // the volume buttons as iOS shows them (the output volume observed), the computer's controller (MENU_KEY), the
    // controller followed (one at a time), and the menu's own timer (R7-2: not the drawn frames).
    osd::Menu _menu;
    std::unique_ptr<MenuScreen> _menuScreen;
    std::unique_ptr<osd::Controller> _menuKeys;
    std::unique_ptr<osd::VolumeKeys> _volumeKeys;
    std::unique_ptr<SystemVolume> _systemVolume; // Continuation 19: the phone's volume is kept while the desktop is open.
    std::unique_ptr<osd::VolumeKeeper> _volumeKeeper;
    std::shared_ptr<osd::MessageKeys> _messageKeys;
    GCController* _menuController;
    NSTimer* _menuTimer;
    BOOL _observingVolume;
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
    _notice=[[FHEyePair alloc] initWithElement:EyeElement::CodecNotice covering:NO];_notice.tracked=_pose!=nullptr;[_notice say:notice as:Desk::Notice];_notice.frame=self.view.bounds;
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
    _status.tracked=_pose!=nullptr;[_status say:NSLocalizedString(@"waiting_picture",nil) as:Desk::Waiting];
    id<MTLDevice> device=MTLCreateSystemDefaultDevice();
    _metal=[[MTKView alloc] initWithFrame:self.view.bounds device:device];_metal.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    _metal.colorPixelFormat=MTLPixelFormatBGRA8Unorm;_metal.autoResizeDrawable=NO;_metal.opaque=YES;
    _metal.delegate=self;_metal.paused=YES;_metal.enableSetNeedsDisplay=NO;
    [self.view addSubview:_metal];[self.view addSubview:_status];
    if(_pose)[self addBand];
    _software=[UIButton buttonWithType:UIButtonTypeSystem];_software.hidden=YES;
    _software.configuration=FHViewerButton(NSLocalizedString(@"continue_software",nil),YES);
    [_software addTarget:self action:@selector(chooseSoftware) forControlEvents:UIControlEventTouchUpInside];[self.view addSubview:_software];
    _back=[UIButton buttonWithType:UIButtonTypeSystem];_back.hidden=YES;
    _back.configuration=FHViewerButton(NSLocalizedString(@"decoder_go_back",nil),NO);
    [_back addTarget:self action:@selector(stopDesktop) forControlEvents:UIControlEventTouchUpInside];[self.view addSubview:_back];
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(activityChanged) name:UIApplicationWillResignActiveNotification object:nil];
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(activityChanged) name:UIApplicationDidBecomeActiveNotification object:nil];
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(becameActive) name:UIApplicationDidBecomeActiveNotification object:nil];
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(appWasLeft) name:UIApplicationDidEnterBackgroundNotification object:nil];
    // Round 9, settled point 2: only the buttons are keys. A volume change counts only while the app is active (Apple,
    // UIApplication.State: an app is inactive while Control Centre, an alert or the app switcher covers it); the volume is
    // read again as a new starting point on an audio route change (headphones, Bluetooth) and after an interruption.
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(resignedActive) name:UIApplicationWillResignActiveNotification object:nil];
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(audioRouteChanged:) name:AVAudioSessionRouteChangeNotification object:nil];
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(audioInterrupted:) name:AVAudioSessionInterruptionNotification object:nil];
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
    // Round 8: the band takes no touch; the menu recenters (settled point 6 of continuation 8).
    [self.view addSubview:_band];
    // The menu (recenter, brightness), round 7. Its two keys are the design's volume up and down, pressed three ways
    // (round 8): the volume buttons, read from the output volume iOS lets an app observe (the phone's volume changes with
    // each press, and a key at the end of the range is not seen, which the menu says); a game controller connected to the
    // phone (its Menu button held with the pad's up or down); and the controller connected to the computer (MENU_KEY).
    _menuPair=[[FHMenuPair alloc] initWithFrame:self.view.bounds];_menuPair.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    _menuPair.band=_band;__weak FHMenuPair* above=_menuPair;_band.onBand=^{[above setNeedsLayout];};
    [self.view addSubview:_menuPair];
    EyePairLabels* labels=_bandLabels.get();
    __weak FHDesktopController* back=self;
    _menuScreen=std::make_unique<MenuScreen>(_menuPair,self.view,_pose,&_bandModel,[labels](const osd::View& view){labels->setMenu(view);},[back]{[back stopDesktop];});
    _menu.attach(_menuScreen.get());
    _menuKeys=std::make_unique<osd::Controller>(_menu);
    _volumeKeys=std::make_unique<osd::VolumeKeys>(_menu,[](const std::string& line){SessionLog::shared().write(line);});
    _systemVolume=std::make_unique<SystemVolume>(self.view);
    _volumeKeeper=std::make_unique<osd::VolumeKeeper>(*_volumeKeys,*_systemVolume,[](const std::string& line){SessionLog::shared().write(line);});
    [self observeVolume:"the desktop screen opened"];
    // R7-2: the menu's holds and its five seconds run on a timer of their own, so the menu never stays frozen when the
    // picture stops drawing. The block holds the screen weakly; the timer ends with the screen.
    __weak FHDesktopController* weak=self;
    _menuTimer=[NSTimer scheduledTimerWithTimeInterval:1.0/30 repeats:YES block:^(NSTimer*){[weak pollMenu];}];
    SessionLog::shared().write(std::string("menu: ready; its keys: the volume buttons")+(_observingVolume?"":" (not readable now)")+
        ", a game controller's Menu button held with the pad's up or down, and the computer's controller (MENU_KEY)"+(_messageKeys?"":" (no pose link)"));
}
// Round 8: the volume buttons, as the changes of the output volume (AVAudioSession outputVolume, observed by key-value
// observing as Apple's page says). The session is ambient, so other apps' sound mixes with ours and nothing is
// interrupted (Apple: "audio from other apps mixes with your audio"); it is activated to read the volume. Whether the
// observation needs an active session Apple's pages do not say; a failure is said on the band and in the log.
- (void)observeVolume:(const char*)why {
    if(!_volumeKeys)return;
    AVAudioSession* audio=AVAudioSession.sharedInstance;NSError* error=nil;
    const BOOL ready=[audio setCategory:AVAudioSessionCategoryAmbient error:&error] && [audio setActive:YES error:&error];
    if(!ready) {
        SessionLog::shared().write(std::string("menu: the volume buttons cannot be read: ")+(error.localizedDescription.UTF8String ?: "the audio session refused"));
        if(_bandLabels)_bandLabels->setVolumeReadable(false);
        return;
    }
    if(!_observingVolume){[audio addObserver:self forKeyPath:@"outputVolume" options:NSKeyValueObservingOptionNew context:VolumeContext];_observingVolume=YES;}
    if(_bandLabels)_bandLabels->setVolumeReadable(true);
    _volumeKeeper->start(audio.outputVolume,menuClock(),why,!_endByKey); // The end screen only reads it: his own is back by then.
}
- (void)stopObservingVolume {
    if(!_observingVolume)return;
    [AVAudioSession.sharedInstance removeObserver:self forKeyPath:@"outputVolume" context:VolumeContext];_observingVolume=NO;
    NSError* error=nil;
    if(![AVAudioSession.sharedInstance setActive:NO error:&error])SessionLog::shared().write(std::string("menu: the audio session did not end: ")+(error.localizedDescription.UTF8String ?: "unknown"));
}
- (void)observeValueForKeyPath:(NSString*)path ofObject:(id)object change:(NSDictionary<NSKeyValueChangeKey,id>*)change context:(void*)context {
    if(context!=VolumeContext){[super observeValueForKeyPath:path ofObject:object change:change context:context];return;}
    // Apple does not say on which thread the change arrives: the value and its time are copied, the menu is worked on the
    // main thread.
    const double value=[change[NSKeyValueChangeNewKey] doubleValue],at=menuClock();
    __weak FHDesktopController* weak=self;
    dispatch_async(dispatch_get_main_queue(),^{FHDesktopController* strong=weak;if(strong && strong->_volumeKeys && strong->_observingVolume)strong->_volumeKeeper->changed(value,at);});
}
// Active again (back from Control Centre, an alert, the app switcher or another app): the volume is read again as the
// new starting point, so nothing changed meanwhile acts (a touch cut by leaving is dropped).
- (void)becameActive {if(_volumeKeys && (!_failed || _endByKey) && _visible)[self observeVolume:"the app is active again"];}
// Round 9, settled point 2: no volume change is a key while the app is not active.
// Continuation 19: his own volume is back before Control Centre or another app shows it.
- (void)resignedActive {if(_volumeKeeper)_volumeKeeper->pause("the app is not active");}
// An audio route change (headphones in or out, a Bluetooth device): the volume is another route's now, read again as the
// new starting point. Apple's page does not say on which thread this comes, so the work is done on the main thread.
- (void)audioRouteChanged:(NSNotification*)notification {
    const unsigned long reason=[notification.userInfo[AVAudioSessionRouteChangeReasonKey] unsignedLongValue];
    __weak FHDesktopController* weak=self;
    dispatch_async(dispatch_get_main_queue(),^{
        FHDesktopController* strong=weak;
        if(!strong || !strong->_volumeKeys || !strong->_observingVolume || strong->_volumeKeys->paused())return;
        strong->_volumeKeeper->start(AVAudioSession.sharedInstance.outputVolume,menuClock(),"the audio route changed, reason "+std::to_string(reason),!strong->_endByKey);
    });
}
// An interruption (a call, an alarm, Siri): no change is a key while it lasts; at its end the session is active again and
// the volume is read again, if the app is active (else becameActive reads it). Apple: "The system posts this notification
// on the main thread."
- (void)audioInterrupted:(NSNotification*)notification {
    if(!_volumeKeys || !_observingVolume)return;
    const auto type=static_cast<AVAudioSessionInterruptionType>([notification.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue]);
    if(type==AVAudioSessionInterruptionTypeBegan){_volumeKeeper->pause("an interruption began");return;}
    if(UIApplication.sharedApplication.applicationState==UIApplicationStateActive && (!_failed || _endByKey) && _visible)[self observeVolume:"an interruption ended"];
}
// The app was left (Home button, another app): the person's own brightness comes back if it is still the menu's (R7-1,
// round 9 point 4); the volume is no longer read. FHComputersController calls this before it takes the screen away, so the
// log says "(the app was left)" whichever background observer iOS calls first.
- (void)appWasLeft {_menu.giveBack("the app was left");if(_volumeKeeper)_volumeKeeper->giveBack("the app was left");[self stopObservingVolume];}
// On the menu's timer (R7-2), not on drawn frames: the computer's keys, the volume's pending touch, and one game
// controller: the one whose Menu button went down first, followed until its keys are all up (R7-7); one that leaves with
// a key down makes no press. Apple's GCController page: "get the values of input elements on each iteration of your game
// loop".
- (void)pollMenu {
    if(!_menuKeys || _failed)return;
    const double t=menuClock();
    _bandModel.tick(t);
    if(_messageKeys)_messageKeys->apply(_menu,t);
    if(_volumeKeeper){_volumeKeeper->tick(t);_bandLabels->setVolumeKept(_volumeKeeper->kept());}
    NSArray<GCController*>* controllers=GCController.controllers;
    if(_menuController && ![controllers containsObject:_menuController]){_menuKeys->cancel();_menuController=nil;SessionLog::shared().write("menu: the controller in use left; a key it held makes no press");}
    if(!_menuController)for(GCController* controller in controllers)if(controller.extendedGamepad.buttonMenu.pressed){_menuController=controller;break;}
    bool menu=false,up=false,down=false;
    if(GCExtendedGamepad* pad=_menuController.extendedGamepad){menu=pad.buttonMenu.pressed;up=pad.dpad.up.pressed;down=pad.dpad.down.pressed;}
    _menuKeys->state(menu,up,down,t);
    if(_menuController && !menu && !up && !down)_menuController=nil;
}
- (void)endMenu:(const char*)why {
    [_menuTimer invalidate];_menuTimer=nil;
    _menu.suspend(osd::Cause::Ended,why);_menu.giveBack(why);if(_volumeKeeper)_volumeKeeper->giveBack(why);
    [self stopObservingVolume];_endByKey=NO;
}
- (void)usePose:(std::shared_ptr<PoseLink>)pose menuKeys:(std::shared_ptr<osd::MessageKeys>)menuKeys {
    _pose=std::move(pose);_messageKeys=std::move(menuKeys);_status.tracked=YES;if(self.isViewLoaded)[self addBand];[self activityChanged];
}
// Row 1090: no text over the picture while tracking works; every other state is said (PoseBand). The menu recenters
// (round 8). Kept before the view loads. Continuation 12, settled point 1: no pose state turns the menu off; while the
// screen shows a picture it opens and Brightness works, and Recenter is answered by the band's model (PoseBand::recenter).
- (void)showPoseState:(pose::State)state reason:(pose::Reason)reason source:(uint16_t)source rate:(uint16_t)rate {
    _bandModel.status(state,reason,source,rate);
}
- (void)recenterCancelled {if(_visible && !_failed && UIApplication.sharedApplication.applicationState==UIApplicationStateActive)_bandModel.recenterCancelled(menuClock());}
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
    [self endMenu:"the desktop screen was left"];
    [self releaseIdle];
    [self.navigationController setNavigationBarHidden:NO animated:NO];if(self.onStop)self.onStop();
}
- (void)dealloc {[_menuTimer invalidate];[self stopObservingVolume];[[NSNotificationCenter defaultCenter] removeObserver:self];}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    const CGFloat w=self.view.bounds.size.width,h=self.view.bounds.size.height;
    _software.frame=frameOf(handPlace(HandControl::Software,w,h));_back.frame=frameOf(handPlace(HandControl::GoBack,w,h));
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
    _menu.suspend(osd::Cause::Question,"a question holds the screen");
    _status.element=EyeElement::DecoderQuestion;_status.hidden=NO;[_status say:NSLocalizedString(@"hardware_decode_failed",nil) as:Desk::Question];
    _software.hidden=NO;_back.hidden=NO;
}
- (void)chooseSoftware {
    if(!_choice->useSoftware())return;
    ++_presentationEpoch;_offeringSoftware=NO;_software.hidden=YES;_back.hidden=YES;_band.hidden=NO;_menu.resume(osd::Cause::Question,menuClock());
    _status.element=EyeElement::Status;[_status say:NSLocalizedString(@"software_decoding",nil) as:Desk::Waiting];_started=std::chrono::steady_clock::now();
    _showedFrame=NO;_metal.hidden=NO;_metal.paused=NO;
    if(!_holdingIdle){_oldIdleDisabled=UIApplication.sharedApplication.idleTimerDisabled;UIApplication.sharedApplication.idleTimerDisabled=YES;_holdingIdle=YES;}
}
// Go back, by hand or (continuation 12, settled point 2) by a volume button once the session ended: once.
- (void)stopDesktop {if(_leaving)return;_leaving=YES;[self.navigationController popViewControllerAnimated:YES];}
// The session ended: its reason in both eyes, and Go back for the hand once the phone is out of the viewer. Continuation
// 12, settled point 2: in the tracked mode the screen stays (it is not dismissed) and adds one line in both eyes, "Press a
// volume button to go back."; the volume is read again and a press of either button does what Go back does (the menu's
// end key, OsdMenu.hpp). The Flat Headset mode is as before.
- (void)ended:(NSString*)text as:(Desk)what {
    _choice->cancel();_software.hidden=YES;[self releaseIdle];_failed=YES;_metal.paused=YES;_metal.hidden=YES;_texture=nil;_band.hidden=YES;
    [self endMenu:"the tracked session ended"];_menuPair.hidden=YES;
    _status.element=EyeElement::Status;_status.hidden=NO;[_status say:text as:what];_back.hidden=NO;_frames->close();[self activityChanged];
    if(_volumeKeys && !_leaving) {
        if(!_endKeys) {
            _endKeys=[[FHEyePair alloc] initWithElement:EyeElement::EndKeys covering:NO];_endKeys.frame=self.view.bounds;
            _endKeys.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;[self.view addSubview:_endKeys];
        }
        _endKeys.text=FHText(@"end_press_volume");_endKeys.hidden=NO;_endByKey=YES;
        SessionLog::shared().write("menu: the session ended; the end screen stays, and a volume button goes back");
        if(_visible && UIApplication.sharedApplication.applicationState==UIApplicationStateActive)[self observeVolume:"the session ended"];
    }
}
- (void)failWithKey:(NSString*)key {
    if(_failed)return;[self ended:NSLocalizedString(key,nil) as:Desk::Failed];if(self.onStop)self.onStop();
}
- (void)showSessionStatus:(NSString*)status terminal:(BOOL)terminal failed:(BOOL)failed {
    if(_failed)return;
    if(terminal)[self ended:status as:failed?Desk::Failed:Desk::Stopped];
    else if(!_showedFrame && _choice->state()==DecoderChoice::State::Hardware)[_status say:NSLocalizedString(@"waiting_picture",nil) as:Desk::Waiting];
}
- (void)mtkView:(MTKView*)view drawableSizeWillChange:(CGSize)size {}
- (void)drawInMTKView:(MTKView*)view {
    if(_failed || !_pipeline)return;
    if(!_frames->active()){[self releaseIdle];_metal.hidden=YES;_metal.paused=YES;_texture=nil;_menu.suspend(osd::Cause::Picture,"the picture stopped");return;}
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
