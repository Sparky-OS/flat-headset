// SPDX-License-Identifier: GPL-3.0-or-later
#import "ViewerSettings.h"
#import "CustomViewerPage.h"
#import "PatternPage.h"
#import "Text.h"
#include "../Session/SessionLog.hpp"
#include <sys/utsname.h>
#include <algorithm>
#include <stdexcept>
using namespace flatheadset;
namespace {
NSString* profilesPath() {
    NSString* folder=NSSearchPathForDirectoriesInDomains(NSDocumentDirectory,NSUserDomainMask,YES).firstObject;
    return folder.length?[folder stringByAppendingPathComponent:@(custom::ProfilesName)]:nil;
}
std::pair<int,int> panel(UIScreen* screen) {
    const CGRect bounds=screen.nativeBounds;
    return {static_cast<int>(std::max(bounds.size.width,bounds.size.height)),static_cast<int>(std::min(bounds.size.width,bounds.size.height))};
}
NSString* named(const std::string& text){return @(text.c_str()) ?: @"?";}
// A refusal for the person: the sentence, in UTF-8 for FHViewerRefusal.
[[noreturn]] void refuse(NSString* sentence){throw FHViewerRefusal(sentence.UTF8String ?: "");}
// NOW: the side the phone is turned to at a Catch; without it (choosing in the menu) only the profile's presence counts.
std::shared_ptr<const Viewer> prepare(NSInteger mode,NSString* link,UIScreen* screen,const custom::Orientation* now=nullptr){
    if(mode==static_cast<NSInteger>(LensMode::Custom)) {
        // The Custom viewer's saved profile for this phone and panel; one that cannot be used refuses the Catch with a
        // sentence that says why and what to do (Computers.mm), never another viewer in its place.
        NSString* error=nil;const auto file=[FHViewerSettings profileFileOrError:&error];
        if(error)refuse(error);
        const auto size=panel(screen);const std::string name=link.UTF8String ?: "",model=[FHViewerSettings phoneModel].UTF8String ?: "";
        // The profile made for the side the phone is turned to (round 5, N8: one name once per side); at the menu, any side.
        // What is told when it cannot be used comes in custom::findForCatch's order (round 6, finding 7): this side's
        // skipped profile before the other side's usable one.
        const auto found=custom::findForCatch(file,name,model,size.first,size.second,now);
        switch(found.reason) {
            case custom::Reason::None:return makeCustomViewer(*found.profile,size.first,size.second);
            case custom::Reason::OtherOrientation:refuse([NSString stringWithFormat:FHText(@"custom_other_orientation"),named(name)]);
            // Made on this phone's screen size by another model, or on a screen of another size (round 5, N9).
            case custom::Reason::OtherPhone:refuse([NSString stringWithFormat:FHText(@"custom_other_phone"),named(name)]);
            case custom::Reason::OtherPanel:refuse([NSString stringWithFormat:FHText(@"custom_other_panel"),named(name)]);
            case custom::Reason::Missing:refuse([NSString stringWithFormat:FHText(@"custom_missing"),named(name)]);
            default:refuse([NSString stringWithFormat:FHText(@"custom_profile_unusable"),named(name),[FHViewerSettings sentenceForReason:found.reason]]);
        }
    }
    struct utsname system{};
    const float dpi=uname(&system)==0?phoneDpi(system.machine):0;
    const CGRect bounds=screen.nativeBounds;
    return makeViewer(static_cast<LensMode>(mode),link.UTF8String ?: "",
        static_cast<int>(std::max(bounds.size.width,bounds.size.height)),
        static_cast<int>(std::min(bounds.size.width,bounds.size.height)),dpi);
}
void showFailure(UIViewController* parent){
    UIAlertController* alert=[UIAlertController alertControllerWithTitle:NSLocalizedString(@"viewer_title",nil) message:NSLocalizedString(@"viewer_invalid",nil) preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"decoder_go_back",nil) style:UIAlertActionStyleCancel handler:nil]];
    [parent presentViewController:alert animated:YES completion:nil];
}
void save(UIViewController* parent,NSInteger mode,NSString* link,void (^changed)(void)){
    try {prepare(mode,link,parent.view.window.screen);}
    catch(...){showFailure(parent);return;}
    NSUserDefaults* prefs=NSUserDefaults.standardUserDefaults;
    [prefs setInteger:mode forKey:@"viewer.mode"];
    [prefs setObject:link ?: @"" forKey:@"viewer.qr"];
    if(changed)changed();
}
}
@implementation FHViewerSettings
+ (void)importLink:(NSString*)link from:(UIViewController*)parent changed:(void (^)(void))changed {
    try {prepare(2,link,parent.view.window.screen);}
    catch(...){showFailure(parent);return;}
    UIAlertController* alert=[UIAlertController alertControllerWithTitle:NSLocalizedString(@"viewer_title",nil) message:NSLocalizedString(@"viewer_scanned_confirm",nil) preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"viewer_use",nil) style:UIAlertActionStyleDefault handler:^(UIAlertAction* action){save(parent,2,link,changed);}]];
    [alert addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"decoder_go_back",nil) style:UIAlertActionStyleCancel handler:nil]];
    [parent presentViewController:alert animated:YES completion:nil];
}
+ (FHFit)builtInFitForScreen:(UIScreen*)screen {
    struct utsname system{};
    const float dpi=uname(&system)==0?phoneDpi(system.machine):0;
    const CGRect bounds=screen.nativeBounds;
    return builtInFit(static_cast<int>(std::max(bounds.size.width,bounds.size.height)),
        static_cast<int>(std::min(bounds.size.width,bounds.size.height)),dpi);
}
+ (std::shared_ptr<const Viewer>)viewerForScreen:(UIScreen*)screen {
    NSUserDefaults* prefs=NSUserDefaults.standardUserDefaults;
    return prepare([prefs integerForKey:@"viewer.mode"],[prefs stringForKey:@"viewer.qr"],screen);
}
+ (std::shared_ptr<const Viewer>)viewerForWindow:(UIWindow*)window {
    NSUserDefaults* prefs=NSUserDefaults.standardUserDefaults;const auto side=sideOf([self turnedOf:window]);
    return prepare([prefs integerForKey:@"viewer.mode"],[prefs stringForKey:@"viewer.qr"],window.screen,side?&*side:nullptr);
}
+ (NSString*)phoneModel {
    struct utsname system{};
    return uname(&system)==0?@(system.machine):@"";
}
+ (Turned)turnedOf:(UIWindow*)window {
    switch(window.windowScene.interfaceOrientation) {
        case UIInterfaceOrientationLandscapeLeft:return Turned::HomeLeft;
        case UIInterfaceOrientationLandscapeRight:return Turned::HomeRight;
        default:return Turned::Upright;
    }
}
+ (custom::Orientation)orientationOf:(UIWindow*)window {
    return sideOf([self turnedOf:window]).value_or(custom::Orientation::LandscapeRight);
}
// Each reason's words (round 4, findings 2, 8 and 20): what failed, said so the person can act; never a path or a token.
+ (NSString*)sentenceForReason:(custom::Reason)reason {
    switch(reason) {
        case custom::Reason::FileTooLarge:return FHText(@"custom_reason_file_large");
        case custom::Reason::FileNotText:return FHText(@"custom_reason_file_text");
        case custom::Reason::FileNotJson:return FHText(@"custom_reason_file_json");
        case custom::Reason::FileNotProfiles:return FHText(@"custom_reason_file_profiles");
        case custom::Reason::FileNewer:return FHText(@"custom_reason_file_newer");
        case custom::Reason::FileFolder:return FHText(@"custom_reason_file_folder");
        case custom::Reason::FileUnreadable:return FHText(@"custom_reason_file_unopened");
        case custom::Reason::Entries:return FHText(@"custom_reason_entries");
        case custom::Reason::Name:return FHText(@"custom_reason_name");
        case custom::Reason::Phone:return FHText(@"custom_reason_phone");
        case custom::Reason::PhoneLong:return FHText(@"custom_reason_phone_long");
        case custom::Reason::Panel:return FHText(@"custom_reason_panel");
        case custom::Reason::Room:return FHText(@"custom_reason_room");
        case custom::Reason::Curve:return FHText(@"custom_reason_curve");
        case custom::Reason::OrientationUnknown:return FHText(@"custom_reason_orientation");
        case custom::Reason::Twice:return FHText(@"custom_reason_twice");
        case custom::Reason::Beyond:return FHText(@"custom_reason_beyond");
        case custom::Reason::EntryNotJson:return FHText(@"custom_reason_entry_json");
        case custom::Reason::EntryLarge:return FHText(@"custom_reason_entry_large");
        case custom::Reason::EntryDeep:return FHText(@"custom_reason_entry_deep");
        case custom::Reason::SaveTooLarge:return FHText(@"custom_reason_save_large");
        case custom::Reason::None: case custom::Reason::Missing: case custom::Reason::OtherPanel: case custom::Reason::OtherPhone:
        case custom::Reason::OtherOrientation: case custom::Reason::Full:break;
    }
    return FHText(@"custom_reason_entries");
}
// The same, with the byte where reading stopped for a file that is not JSON (round 6: the byte is said only where it is
// known, so no sentence ever shows a raw "%@"). Round 8, R6-6: counted from 1, as the sentence says; the reader's AT
// counts from 0.
+ (NSString*)sentenceForReason:(custom::Reason)reason at:(long long)at {
    if(reason==custom::Reason::FileNotJson && at>=0)return [NSString stringWithFormat:FHText(@"custom_reason_file_json_at"),@(at+1)];
    return [self sentenceForReason:reason];
}
+ (custom::ProfileFile)profileFileOrError:(NSString**)error {
    NSString* path=profilesPath();
    if(!path || ![NSFileManager.defaultManager fileExistsAtPath:path])return {};
    // What is under the file's name, and its size, before a byte is read (round 5, N6): a folder is told as a folder, a
    // larger file is refused unread, and the read itself returns its error instead of raising.
    NSError* failure=nil;
    NSDictionary* attributes=[NSFileManager.defaultManager attributesOfItemAtPath:path error:&failure];
    NSString* opened=nil;
    try {
        if(!attributes){opened=failure.localizedDescription;throw custom::FileFault(custom::Reason::FileUnreadable,-1);}
        if([attributes[NSFileType] isEqual:NSFileTypeDirectory])throw custom::FileFault(custom::Reason::FileFolder,-1);
        if(![attributes[NSFileType] isEqual:NSFileTypeRegular])throw custom::FileFault(custom::Reason::FileUnreadable,-1);
        if([attributes[NSFileSize] unsignedLongLongValue]>custom::MaxFileBytes)throw custom::FileFault(custom::Reason::FileTooLarge,-1);
        NSData* data=[NSData dataWithContentsOfFile:path options:0 error:&failure];
        if(!data){opened=failure.localizedDescription;throw custom::FileFault(custom::Reason::FileUnreadable,-1);}
        return custom::readProfiles(std::string(static_cast<const char*>(data.bytes),data.length));
    } catch(const custom::FileFault& fault) {
        SessionLog::shared().write(std::string("viewer: ")+custom::ProfilesName+" cannot be read: "+fault.what()+(fault.at>=0?" at byte "+std::to_string(fault.at):""));
        NSString* why=[self sentenceForReason:fault.reason at:fault.at];
        if(fault.reason==custom::Reason::FileUnreadable && opened.length)why=[NSString stringWithFormat:@"%@ (%@)",why,opened];
        if(error)*error=[NSString stringWithFormat:FHText(@"custom_file_unreadable"),why];
        return {};
    }
}
+ (NSString*)skippedSentence:(const custom::ProfileFile&)file {
    // The first three skipped profiles by name or number, then how many more (round 6, finding 4: a file of half a
    // million entries made a message of a hundred million characters).
    NSMutableArray<NSString*>* lines=[NSMutableArray array];
    const std::size_t shown=custom::menuSkippedShown(file);
    for(std::size_t k=0;k<shown;++k) {
        const auto& s=file.skipped[k];
        NSString* who=s.viewer.empty()?[NSString stringWithFormat:FHText(@"custom_profile_number"),@(s.number)]:[NSString stringWithFormat:@"“%@”",named(s.viewer)];
        [lines addObject:[NSString stringWithFormat:FHText(@"custom_profile_skipped"),who,[self sentenceForReason:s.reason]]];
    }
    if(file.skipped.size()>shown)[lines addObject:[NSString stringWithFormat:FHText(@"custom_profiles_skipped_more"),@(file.skipped.size()-shown)]];
    return lines.count?[lines componentsJoinedByString:@"\n"]:nil;
}
+ (BOOL)saveProfile:(const custom::Profile&)profile replaced:(BOOL*)replaced error:(NSString**)error {
    NSString* path=profilesPath();
    if(!path){if(error)*error=FHText(@"custom_save_no_folder");return NO;}
    NSString* unreadable=nil;auto file=[self profileFileOrError:&unreadable];
    // A file that cannot be read is the person's own: nothing is written over it.
    if(unreadable){if(error)*error=unreadable;return NO;}
    bool wasThere=false;
    // The reader's own rules, before anything is written (round 4, finding 1); skipped profiles go back as they were.
    const auto refusal=custom::saved(file,profile,wasThere);
    switch(refusal) {
        case custom::Reason::None:break;
        case custom::Reason::Name:if(error)*error=FHText(@"custom_name_invalid");return NO;
        // Round 8, R6-3: the sentence says how many entries this file holds (a file made by hand can hold more than 100).
        case custom::Reason::Full:if(error)*error=[NSString stringWithFormat:FHText(@"custom_full"),@(file.profiles.size()+file.skipped.size())];return NO;
        // Each refusal by its own reason (round 6: a phone model that is too long had been told as missing).
        case custom::Reason::Phone: case custom::Reason::PhoneLong:
            if(error)*error=[NSString stringWithFormat:FHText(@"custom_save_refused"),[self sentenceForReason:refusal]];return NO;
        default:if(error)*error=[NSString stringWithFormat:FHText(@"custom_save_refused"),[self sentenceForReason:custom::Reason::Room]];return NO;
    }
    // Save writes only what the reader reads back whole (round 5).
    std::string text;long long at=-1;
    if(const auto why=custom::writable(file,text,&at);why!=custom::Reason::None) {
        if(error)*error=[NSString stringWithFormat:FHText(@"custom_save_refused"),[self sentenceForReason:why at:at]];
        return NO;
    }
    NSData* data=[NSData dataWithBytes:text.data() length:text.size()];
    NSError* failure=nil;
    if(![data writeToFile:path options:NSDataWritingAtomic error:&failure]) {
        if(error)*error=[NSString stringWithFormat:FHText(@"custom_save_failed"),failure.localizedDescription ?: FHText(@"custom_reason_write")];
        return NO;
    }
    SessionLog::shared().write("viewer: profile "+profile.viewer+" "+(wasThere?"replaced":"saved")+" in "+custom::ProfilesName+": "+custom::describe(profile));
    if(replaced)*replaced=wasThere;
    return YES;
}
+ (void)useCustom:(NSString*)name {
    NSUserDefaults* prefs=NSUserDefaults.standardUserDefaults;
    [prefs setInteger:static_cast<NSInteger>(LensMode::Custom) forKey:@"viewer.mode"];
    [prefs setObject:name ?: @"" forKey:@"viewer.qr"];
}
+ (NSString*)customName {
    NSUserDefaults* prefs=NSUserDefaults.standardUserDefaults;
    return [prefs integerForKey:@"viewer.mode"]==static_cast<NSInteger>(LensMode::Custom)?([prefs stringForKey:@"viewer.qr"] ?: @""):nil;
}
+ (NSString*)name {
    switch([NSUserDefaults.standardUserDefaults integerForKey:@"viewer.mode"]){
        case 0:return NSLocalizedString(@"viewer_none",nil);
        case 1:return NSLocalizedString(@"viewer_fitted",nil);
        case 2:return NSLocalizedString(@"viewer_qr",nil);
        case 3:return [self customName];
        default:return NSLocalizedString(@"viewer_invalid",nil);
    }
}
+ (void)chooseFrom:(UIViewController*)parent changed:(void (^)(void))changed {
    UIAlertController* menu=[UIAlertController alertControllerWithTitle:NSLocalizedString(@"viewer_title",nil) message:[self name] preferredStyle:UIAlertControllerStyleAlert];
    [menu addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"viewer_none",nil) style:UIAlertActionStyleDefault handler:^(UIAlertAction* a){save(parent,0,@"",changed);}]];
    [menu addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"viewer_fitted",nil) style:UIAlertActionStyleDefault handler:^(UIAlertAction* a){
        // Row 1104: a phone that fills the fitted viewer's tray is told to align its corners with the viewer's, where an
        // arrow would be; only a screen with a fit of its own is (FitProfiles.hpp).
        struct utsname system{};
        const auto size=panel(parent.view.window.screen);
        const bool fills=fillsFittedViewerTray(size.first,size.second,uname(&system)==0?phoneDpi(system.machine):0);
        // On that phone the fit was found on it (2026-12-06), so the note says so (round 4, finding 22).
        NSString* note=fills?[NSString stringWithFormat:@"%@\n\n%@",FHText(@"viewer_fit_note_own"),FHText(@"viewer_fit_align")]:NSLocalizedString(@"viewer_fit_note",nil);
        UIAlertController* fit=[UIAlertController alertControllerWithTitle:NSLocalizedString(@"viewer_fitted",nil) message:note preferredStyle:UIAlertControllerStyleAlert];
        [fit addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"viewer_use",nil) style:UIAlertActionStyleDefault handler:^(UIAlertAction* b){save(parent,1,@"",changed);}]];
        [fit addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"decoder_go_back",nil) style:UIAlertActionStyleCancel handler:nil]];
        [parent presentViewController:fit animated:YES completion:nil];
    }]];
    [menu addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"viewer_v_one",nil) style:UIAlertActionStyleDefault handler:^(UIAlertAction* a){save(parent,2,@"",changed);}]];
    [menu addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"viewer_import",nil) style:UIAlertActionStyleDefault handler:^(UIAlertAction* a){
        UIAlertController* input=[UIAlertController alertControllerWithTitle:NSLocalizedString(@"viewer_import",nil) message:NSLocalizedString(@"viewer_qr_hint",nil) preferredStyle:UIAlertControllerStyleAlert];
        [input addTextFieldWithConfigurationHandler:^(UITextField* field){field.text=[NSUserDefaults.standardUserDefaults stringForKey:@"viewer.qr"];field.autocorrectionType=UITextAutocorrectionTypeNo;field.autocapitalizationType=UITextAutocapitalizationTypeNone;field.keyboardType=UIKeyboardTypeURL;}];
        __weak UIAlertController* weakInput=input;
        [input addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"viewer_use",nil) style:UIAlertActionStyleDefault handler:^(UIAlertAction* b){
            NSString* link=weakInput.textFields.firstObject.text;
            if(!link.length){showFailure(parent);return;}save(parent,2,link,changed);
        }]];
        [input addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"decoder_go_back",nil) style:UIAlertActionStyleCancel handler:nil]];
        [parent presentViewController:input animated:YES completion:nil];
    }]];
    // Row 1106: each Custom viewer kept for this phone, and the page that sets a new one (or the one in use) by touch.
    NSString* unreadable=nil;const auto file=[self profileFileOrError:&unreadable];
    // A copy, never a reference: the "Custom viewer…" handler below runs after this method has returned and `file` is gone,
    // and a block takes a C++ reference in as a reference (Clang's Blocks specification, C++ extensions).
    const auto profiles=file.profiles;
    const auto size=panel(parent.view.window.screen);NSString* model=[self phoneModel];const auto now=[self orientationOf:parent.view.window];
    NSMutableSet<NSString*>* listed=[NSMutableSet set];
    for(const auto& profile:profiles) {
        if(profile.phone!=model.UTF8String || profile.geometry.panelWidth!=size.first || profile.geometry.panelHeight!=size.second)continue;
        NSString* name=@(profile.viewer.c_str());
        if(!name || [listed containsObject:name])continue;
        [listed addObject:name];
        [menu addAction:[UIAlertAction actionWithTitle:name style:UIAlertActionStyleDefault handler:^(UIAlertAction* a){[self useCustom:name];if(changed)changed();}]];
    }
    [menu addAction:[UIAlertAction actionWithTitle:FHText(@"viewer_custom") style:UIAlertActionStyleDefault handler:^(UIAlertAction* a){
        custom::Geometry start=custom::starting(size.first,size.second);
        NSString* current=[self customName];
        // The profile in use is the starting point only on the side it was made for (round 4, finding 18).
        const auto* profile=current?custom::find(profiles,current.UTF8String,model.UTF8String ?: "",size.first,size.second,&now):nullptr;
        if(profile)start=profile->geometry;
        FHCustomViewerController* page=[[FHCustomViewerController alloc] initWithGeometry:start name:current saved:^(NSString* name){[self useCustom:name];if(changed)changed();}];
        [parent.navigationController pushViewController:page animated:YES];
    }]];
    [menu addAction:[UIAlertAction actionWithTitle:FHText(@"test_pattern") style:UIAlertActionStyleDefault handler:^(UIAlertAction* a){[parent.navigationController pushViewController:[FHPatternController new] animated:YES];}]];
    NSString* skipped=[self skippedSentence:file];
    if(unreadable || skipped)menu.message=[NSString stringWithFormat:@"%@\n\n%@",menu.message ?: @"",unreadable ?: skipped];
    [menu addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"decoder_go_back",nil) style:UIAlertActionStyleCancel handler:nil]];
    [parent presentViewController:menu animated:YES completion:nil];
}
+ (HeadsetVideo::Codec)codec {
    NSUserDefaults* defaults=NSUserDefaults.standardUserDefaults;
    NSString* stored=[defaults stringForKey:@"codec"];
    const int hevcKey=[defaults objectForKey:@"hevc"]?([defaults boolForKey:@"hevc"]?1:0):-1;
    bool known=true;
    const auto codec=HeadsetVideo::storedCodec(stored.UTF8String ?: "",hevcKey,known);
    if(!known)NSLog(@"Flat Headset: unknown stored codec %@, Automatic used",stored);
    return codec;
}
// The entry's name as the menu shows it; HEVC and H.264 are the same in every language.
+ (NSString*)codecName {
    switch([self codec]) {
        case HeadsetVideo::Codec::Automatic:return NSLocalizedString(@"codec_automatic",nil);
        case HeadsetVideo::Codec::Hevc:return @"HEVC";
        case HeadsetVideo::Codec::H264:break;
    }
    return @"H.264";
}
+ (void)useCodec:(HeadsetVideo::Codec)codec {
    NSUserDefaults* defaults=NSUserDefaults.standardUserDefaults;
    [defaults setObject:@(HeadsetVideo::storedName(codec)) forKey:@"codec"];
    // The earlier key follows, so an older build reads the same choice; Automatic did not exist there.
    if(codec==HeadsetVideo::Codec::Automatic)[defaults removeObjectForKey:@"hevc"];
    else [defaults setBool:codec==HeadsetVideo::Codec::Hevc forKey:@"hevc"];
}
+ (void)useH264 {[self useCodec:HeadsetVideo::Codec::H264];}
+ (void)chooseCodecFrom:(UIViewController*)parent changed:(void (^)(void))changed {
    // The choice applies from the next desktop the phone catches.
    UIAlertController* menu=[UIAlertController alertControllerWithTitle:[self codecName] message:nil preferredStyle:UIAlertControllerStyleAlert];
    [menu addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"codec_automatic",nil) style:UIAlertActionStyleDefault handler:^(UIAlertAction* a){[self useCodec:HeadsetVideo::Codec::Automatic];if(changed)changed();}]];
    [menu addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"headset_hevc",nil) style:UIAlertActionStyleDefault handler:^(UIAlertAction* a){[self useCodec:HeadsetVideo::Codec::Hevc];if(changed)changed();}]];
    [menu addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"headset_use_h264",nil) style:UIAlertActionStyleDefault handler:^(UIAlertAction* a){[self useH264];if(changed)changed();}]];
    [menu addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"decoder_go_back",nil) style:UIAlertActionStyleCancel handler:nil]];
    [parent presentViewController:menu animated:YES completion:nil];
}
@end
