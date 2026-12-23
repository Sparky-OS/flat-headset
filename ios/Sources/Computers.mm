// SPDX-License-Identifier: GPL-3.0-or-later
#import "Computers.h"
#import "Desktop.h"
#import "ViewerSettings.h"
#import "MotionSensor.h"
#import "Text.h"
#import "Look.h"
#import <Security/Security.h>
#include "../Pairing/Pairing.hpp"
#include "../Session/RdpSession.hpp"
#include "../Session/SessionLog.hpp"
#include "../Session/PoseLink.hpp"
#include "CatchSettings.hpp"
#include "ComputersPage.hpp"
#include "OsdMenu.hpp"
#include <netdb.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cerrno>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>
#include <stdexcept>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
using namespace flatheadset;

namespace {
std::mutex identityMutex;
NSString* text(const std::string& s) { return [[NSString alloc] initWithBytes:s.data() length:s.size() encoding:NSUTF8StringEncoding] ?: @""; }
std::string bytes(NSString* s) { const char* p=s.UTF8String;return p?std::string(p):std::string(); }
std::string dataBytes(NSData* data) {
    if(!data || !data.length)throw std::runtime_error("Shared keychain item is missing");
    return {static_cast<const char*>(data.bytes),data.length};
}
NSString* sharedGroup() {
    // Only this harmless marker is written, in the receiver's OWN default group.
    // The signer keeps that group first and adds KDE Connect's group second.
    NSDictionary* query=@{(__bridge id)kSecClass:(__bridge id)kSecClassGenericPassword,
      (__bridge id)kSecAttrService:@"org.sparkyos.flatheadset.group-marker",
      (__bridge id)kSecAttrAccount:@"group-marker"};
    NSMutableDictionary* insert=[query mutableCopy];
    [insert addEntriesFromDictionary:@{(__bridge id)kSecValueData:[NSData data]}];
    OSStatus status=SecItemAdd((__bridge CFDictionaryRef)insert,nullptr);
    if(status!=errSecSuccess && status!=errSecDuplicateItem)requireKeychain(KeychainItem::Group,status);
    NSMutableDictionary* lookup=[query mutableCopy];
    [lookup addEntriesFromDictionary:@{(__bridge id)kSecReturnAttributes:@YES,(__bridge id)kSecMatchLimit:(__bridge id)kSecMatchLimitOne}];
    CFTypeRef raw=nullptr;
    requireKeychain(KeychainItem::Group,SecItemCopyMatching((__bridge CFDictionaryRef)lookup,&raw));
    NSDictionary* attributes=CFBridgingRelease(raw);
    return text(kdeAccessGroup(bytes(attributes[(__bridge id)kSecAttrAccessGroup])));
}
static_assert(KeychainSuccess==errSecSuccess && KeychainItemNotFound==errSecItemNotFound && KeychainNotNow==errSecInteractionNotAllowed,"LastComputer.hpp names the keychain's answers");
id sharedIdentity(NSString* group) {
    NSDictionary* query=@{(__bridge id)kSecClass:(__bridge id)kSecClassIdentity,
      (__bridge id)kSecAttrAccessGroup:group,(__bridge id)kSecReturnRef:@YES,
      (__bridge id)kSecMatchLimit:(__bridge id)kSecMatchLimitAll};
    CFTypeRef raw=nullptr;
    const OSStatus status=SecItemCopyMatching((__bridge CFDictionaryRef)query,&raw);
    requireKeychain(KeychainItem::Identity,status);
    NSArray* items=CFBridgingRelease(raw);
    requireOneIdentity(items.count);
    return items.firstObject;
}
std::string sharedCertificate(id item) {
    SecCertificateRef cert=nullptr;
    if(SecIdentityCopyCertificate((__bridge SecIdentityRef)item,&cert)!=errSecSuccess)throw std::runtime_error("KDE Connect certificate unavailable");
    NSData* der=CFBridgingRelease(SecCertificateCopyData(cert));CFRelease(cert);
    return dataBytes(der);
}
Identity loadSharedIdentity(NSString* group) {
    id item=sharedIdentity(group);const auto der=sharedCertificate(item);SecKeyRef key=nullptr;
    if(SecIdentityCopyPrivateKey((__bridge SecIdentityRef)item,&key)!=errSecSuccess)throw std::runtime_error("KDE Connect key unavailable");
    NSData* raw=CFBridgingRelease(SecKeyCopyExternalRepresentation(key,nullptr));CFRelease(key);
    return importKdeIdentity(der,dataBytes(raw));
}
std::string sharedPeerPin(NSString* group,const std::string& peer) {
    NSDictionary* query=@{(__bridge id)kSecClass:(__bridge id)kSecClassCertificate,
      (__bridge id)kSecAttrAccessGroup:group,(__bridge id)kSecAttrLabel:text(peer),
      (__bridge id)kSecReturnData:@YES,(__bridge id)kSecMatchLimit:(__bridge id)kSecMatchLimitOne};
    CFTypeRef raw=nullptr;
    const OSStatus status=SecItemCopyMatching((__bridge CFDictionaryRef)query,&raw);
    requireKeychain(KeychainItem::Pairing,status);
    NSData* der=CFBridgingRelease(raw);return certificatePin(certificateFromDer(dataBytes(der)));
}
// Inside a catch: what was thrown, with its kind and its reason in the log's words.
LinkRefusal thrown(LinkFailure otherwise) {
    try {throw;}catch(const LinkRefusal& refusal){return refusal;}catch(const std::exception& error){return {otherwise,error.what()};}catch(...){return {otherwise,"unknown error"};}
}
void requireSharedTrust(NSString* group,const std::string& peer,const SharedTrust& trust) {
    bool same=false;
    try {same=trust.matches(certificatePin(certificateFromDer(sharedCertificate(sharedIdentity(group)))),sharedPeerPin(group,peer));}
    catch(...){throw thrown(LinkFailure::Keychain);}
    if(!same)throw LinkRefusal(LinkFailure::PairingChanged,"KDE Connect pairing was changed");
}
struct Run {
    std::atomic<bool> canceled{false}, approved{false}, leaving{false};
    std::atomic<int> action{0};std::mutex mutex;int fd=-1;
    std::shared_ptr<RdpSession> rdp;
    // Under MUTEX: the Catch settings read at the latest Catch, and iStereoVR's pose link of the running session with the
    // menu keys its computer sends (MENU_KEY, round 8), which the desktop screen applies to its menu.
    CatchSettings settings;
    std::shared_ptr<PoseLink> pose;
    std::shared_ptr<osd::MessageKeys> menuKeys;
    void stopRdp(){std::shared_ptr<RdpSession> session;{std::lock_guard<std::mutex> lock(mutex);session=rdp;}if(session)session->stop();}
    void stop(){canceled=true;approved=false;stopRdp();std::lock_guard<std::mutex> lock(mutex);if(fd>=0)shutdown(fd,SHUT_RDWR);}
    void closeSocket(){std::lock_guard<std::mutex> lock(mutex);if(fd>=0){close(fd);fd=-1;}}
    ~Run(){closeSocket();}
};
NSString* sessionText(SessionStatus status) {
    switch(status) {
        case SessionStatus::Untrusted:return NSLocalizedString(@"session_untrusted",nil);
        case SessionStatus::Unavailable:return NSLocalizedString(@"session_unavailable",nil);
        case SessionStatus::Idle:return NSLocalizedString(@"session_idle",nil);
        case SessionStatus::Waiting:return NSLocalizedString(@"session_waiting",nil);
        case SessionStatus::Permission:return NSLocalizedString(@"session_permission",nil);
        case SessionStatus::Starting:return NSLocalizedString(@"session_starting",nil);
        case SessionStatus::Connecting:return NSLocalizedString(@"session_connecting",nil);
        case SessionStatus::Connected:return NSLocalizedString(@"session_connected",nil);
        case SessionStatus::Refused:return NSLocalizedString(@"session_refused",nil);
        case SessionStatus::Invalid:return NSLocalizedString(@"session_invalid",nil);
        case SessionStatus::Certificate:return NSLocalizedString(@"session_certificate",nil);
        case SessionStatus::Failed:return NSLocalizedString(@"session_failed",nil);
        case SessionStatus::Timeout:return NSLocalizedString(@"session_timeout",nil);
        case SessionStatus::Stopped:return NSLocalizedString(@"session_stopped",nil);
        // Row 762i, continuation 10: English first, through FHText, until the translation lane adds them.
        case SessionStatus::Asking:return FHText(@"session_asking");
        case SessionStatus::NoAnswer:return FHText(@"session_no_answer");
    }
    return NSLocalizedString(@"session_failed",nil);
}
NSString* failureText(RdpSession::Failure failure) {
    switch(failure) {
        case RdpSession::Failure::Unreachable:return NSLocalizedString(@"session_failed_unreachable",nil);
        case RdpSession::Failure::Security:return NSLocalizedString(@"session_failed_security",nil);
        case RdpSession::Failure::Timeout:return NSLocalizedString(@"session_failed_timeout",nil);
        case RdpSession::Failure::Size:return NSLocalizedString(@"session_failed_size",nil);
        case RdpSession::Failure::Closed:return NSLocalizedString(@"session_failed_closed",nil);
        case RdpSession::Failure::None: case RdpSession::Failure::Codec: case RdpSession::Failure::Other:break;
    }
    return NSLocalizedString(@"session_failed",nil);
}
// A failure is told with its reason, the technical name the log carries, and where the log is while it is being kept.
// NOTE: the last two, for the page's card. MESSAGE: all three, for the desktop's page.
NSString* failureNote(const std::string& code) {
    NSString* where=SessionLog::shared().kept()?NSLocalizedString(@"session_log_note",nil):nil;
    if(code.empty())return where;
    return where?[NSString stringWithFormat:@"%@\n%@",text(code),where]:text(code);
}
NSString* failureMessage(NSString* sentence,const std::string& code) {
    NSString* message=code.empty()?sentence:[NSString stringWithFormat:@"%@ [%@]",sentence,text(code)];NSString* where=failureNote({});
    return where?[NSString stringWithFormat:@"%@\n\n%@",message,where]:message;
}
NSString* documentsFile(NSString* name) {
    NSString* folder=NSSearchPathForDirectoriesInDomains(NSDocumentDirectory,NSUserDomainMask,YES).firstObject;
    return folder.length?[folder stringByAppendingPathComponent:name]:nil;
}
// Inside a catch: the viewer was refused. A Custom viewer says what failed and what to do, as its sentence (round 4); any other
// fault has one sentence. The reason is in the log.
NSString* viewerRefused(const std::string& act) {
    try {throw;}
    catch(const FHViewerRefusal& refusal){SessionLog::shared().write(act+refusal.what());return @(refusal.what()) ?: NSLocalizedString(@"viewer_invalid",nil);}
    catch(const std::exception& error){SessionLog::shared().write(act+"the viewer cannot be used: "+error.what());return NSLocalizedString(@"viewer_invalid",nil);}
    catch(...){return NSLocalizedString(@"viewer_invalid",nil);}
}
// The computer last linked, looked for and linked again by itself: LastComputer.hpp, which decides; this file reports what
// happened and does what it is told. Only what a computer that proved itself said about itself is kept.
class LastComputerSettings : public LastComputerStore {
public:
    LastComputer load() override {
        NSUserDefaults* settings=NSUserDefaults.standardUserDefaults;
        return {bytes([settings stringForKey:@"computer.last.id"] ?: @""),bytes([settings stringForKey:@"computer.last.name"] ?: @"")};
    }
    void save(const LastComputer& computer) override {
        NSUserDefaults* settings=NSUserDefaults.standardUserDefaults;
        [settings setObject:text(computer.id) forKey:@"computer.last.id"];[settings setObject:text(computer.name) forKey:@"computer.last.name"];
    }
    void clear() override {
        NSUserDefaults* settings=NSUserDefaults.standardUserDefaults;
        [settings removeObjectForKey:@"computer.last.id"];[settings removeObjectForKey:@"computer.last.name"];
    }
    std::string nameOf(const std::string& id) override {return bytes([NSUserDefaults.standardUserDefaults stringForKey:text("computer.name."+id)] ?: @"");}
    void setName(const std::string& id,const std::string& name) override {[NSUserDefaults.standardUserDefaults setObject:text(name) forKey:text("computer.name."+id)];}
};
double seconds(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int64_t mono(){return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
}

@interface FHComputersController () <NSNetServiceBrowserDelegate,NSNetServiceDelegate,UITableViewDataSource,UITableViewDelegate>
- (void)draw;
- (void)sayAbout:(Say)what computer:(const LastComputer&)computer listed:(BOOL)listed;
- (void)tickIn:(double)delay;
- (void)readIdentity;
- (void)discover;
- (void)link:(const LastComputer&)computer at:(const std::vector<std::string>&)addresses;
- (BOOL)catchNow;
- (void)stopSession;
- (void)leftLinkClosed;
- (void)disconnect;
- (void)closeQuestions;
- (void)openViewerMenu;
@end
namespace {
// What ComputersScreen has the screen do: each order is one call, with no condition here or there.
class Hands : public ComputersHands {
public:
    explicit Hands(FHComputersController* owner):owner_(owner){}
    void say(Say what,const LastComputer& computer,bool listed) override {[owner_ sayAbout:what computer:computer listed:listed];}
    void tickIn(double delay) override {[owner_ tickIn:delay];}
    void readIdentity() override {[owner_ readIdentity];}
    void search() override {[owner_ discover];}
    void changed() override {[owner_ draw];}
    void link(const LastComputer& computer,const std::vector<std::string>& addresses) override {[owner_ link:computer at:addresses];}
    bool catchDesktop() override {return [owner_ catchNow];}
    void stopDesktop() override {[owner_ stopSession];}
    void leftLinkClosed() override {[owner_ leftLinkClosed];}
    void closeQuestions() override {[owner_ closeQuestions];}
    void disconnect() override {[owner_ disconnect];}
    void openViewerMenu() override {[owner_ openViewerMenu];}
private:
    __weak FHComputersController* owner_;
};
}
@implementation FHComputersController {
    NSNetServiceBrowser* _browser;
    NSMutableArray<NSNetService*>* _services;
    __weak FHDesktopController* _desktop;
    std::string _identityId;
    std::shared_ptr<Run> _run;
    NSUInteger _generation;
    // How things stand (ComputersPage.hpp): its line, the sentence, the error's technical name; and the page as it is drawn.
    StatusLine _line;NSString* _sentence;std::string _code;
    ComputersPage _page;
    UIBarButtonItem* _disconnectButton;
    UIButton* _foot;
    NSString* _codecNotice;
    BOOL _tracked;
    LastComputerSettings _settings;
    std::unique_ptr<Hands> _hands;
    std::unique_ptr<ComputersScreen> _screen; // The list, and every decision about the identity, the computer last linked and Catch's waiting.
    NSString* _viewerReason; // The sentence of the viewer refused last (Say::Viewer).
    NSString* _catchReason;  // That of the Catch refused last (Say::CatchRefused).
    UIBackgroundTaskIdentifier _leaving;
    pose::State _poseState;pose::Reason _poseReason;uint16_t _poseSource,_poseRate;
}
- (instancetype)initTracked:(BOOL)tracked {
    self=[super initWithNibName:nil bundle:nil];
    if(self){_tracked=tracked;_hands=std::make_unique<Hands>(self);_screen=std::make_unique<ComputersScreen>(_settings,*_hands);_leaving=UIBackgroundTaskInvalid;_poseState=pose::State::Pending;_poseReason=pose::Reason::None;_poseSource=pose::GameRotationVector;_poseRate=60;}
    return self;
}
- (BOOL)tracked {return _tracked;}
- (UIInterfaceOrientationMask)supportedInterfaceOrientations {return UIInterfaceOrientationMaskAllButUpsideDown;}
- (void)viewDidLoad {
    // The two modes' names are the same in every language.
    [super viewDidLoad];self.title=_tracked?@"iStereoVR":@"Flat Headset";
    self.view.backgroundColor=UIColor.systemGroupedBackgroundColor;
    _services=[NSMutableArray array];
    _tableView=[[UITableView alloc] initWithFrame:self.view.bounds style:UITableViewStyleInsetGrouped];_tableView.dataSource=self;_tableView.delegate=self;[self.view addSubview:_tableView];
    UISegmentedControl* modes=[[UISegmentedControl alloc] initWithItems:@[@"Flat Headset",@"iStereoVR"]];modes.selectedSegmentIndex=_tracked;
    modes.frame=CGRectMake(20,8,280,34);modes.autoresizingMask=UIViewAutoresizingFlexibleWidth;[modes addTarget:self action:@selector(modeChosen:) forControlEvents:UIControlEventValueChanged];
    UIView* top=[[UIView alloc] initWithFrame:CGRectMake(0,0,320,50)];[top addSubview:modes];_tableView.tableHeaderView=top;
    _tableView.refreshControl=[UIRefreshControl new];[_tableView.refreshControl addTarget:self action:@selector(pulled) forControlEvents:UIControlEventValueChanged];
    _foot=[UIButton buttonWithType:UIButtonTypeSystem];[_foot addTarget:self action:@selector(footPressed) forControlEvents:UIControlEventTouchUpInside];[self.view addSubview:_foot];
    _disconnectButton=[[UIBarButtonItem alloc] initWithTitle:NSLocalizedString(@"disconnect",nil) style:UIBarButtonItemStylePlain target:self action:@selector(disconnectPressed)];
    [self tell:lineOf(Say::Choose,false) text:NSLocalizedString(@"finding_computers",nil) code:{}];_screen->opened(seconds());
    // The Home button cannot be read by an app; pressing it leaves the app, which Apple tells through
    // didEnterBackgroundNotification (applicationDidEnterBackground(_:)): the session stops cleanly there.
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(leftApp) name:UIApplicationDidEnterBackgroundNotification object:nil];
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(becameActive) name:UIApplicationDidBecomeActiveNotification object:nil];
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];const CGSize size=self.view.bounds.size;const UIEdgeInsets edge=self.view.safeAreaInsets;
    const auto across=footPlace(size.width,size.height,edge.left,edge.right,edge.bottom,0).width; // Its text wraps in this width.
    const auto place=footPlace(size.width,size.height,edge.left,edge.right,edge.bottom,[_foot sizeThatFits:CGSizeMake(across,CGFLOAT_MAX)].height);
    _foot.frame=CGRectMake(place.x,place.y,place.width,place.height);_tableView.frame=CGRectMake(0,0,size.width,size.height-place.covered);
}
// How things stand, and the page drawn for it.
- (void)tell:(StatusLine)line text:(NSString*)sentence code:(const std::string&)code {_line=line;_sentence=sentence;_code=code;[self draw];}
- (void)draw {
    _page=pageOf(_line,_screen->state());
    self.navigationItem.rightBarButtonItem=_page.disconnect?_disconnectButton:nil;
    UIImage* mark=_page.stop?FHSymbol(@"stop.fill"):_tracked?[UIImage imageNamed:@"OrbitMark"]:FHSymbol(@"play.fill");
    _foot.configuration=FHFootButton(_page.stop?NSLocalizedString(@"stop_session",nil):NSLocalizedString(@"catch_desktop",nil),mark,_page.stop);
    [_tableView reloadData];[self.view setNeedsLayout];
}
- (void)modeChosen:(UISegmentedControl*)modes {if(_onMode)_onMode(modes.selectedSegmentIndex==1);}
- (void)pulled {[_tableView.refreshControl endRefreshing];_screen->refreshed();}
- (void)footPressed {SessionLog::shared().write(_page.stop?"Stop pressed":"Catch pressed");_screen->mainPressed(seconds());}
- (void)viewerChanged {[self draw];}
// KDE Connect owns the identity and trust; the receiver only reads them, each time ComputersScreen asks (continuation 18, settled
// point 1: the person can pair there while this screen waits).
- (void)readIdentity {
    __weak FHComputersController* weak=self;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
        try {
            std::lock_guard<std::mutex> lock(identityMutex);
            Identity identity=loadSharedIdentity(sharedGroup());
            dispatch_async(dispatch_get_main_queue(), ^{FHComputersController* strong=weak;if(!strong)return;strong->_identityId=identity.id;strong->_screen->identityHeld(seconds());});
        } catch(...) {
            const auto refusal=thrown(LinkFailure::Keychain);const LinkFailure why=refusal.kind;
            SessionLog::shared().write(std::string("KDE Connect's identity: ")+refusal.what());
            dispatch_async(dispatch_get_main_queue(), ^{FHComputersController* strong=weak;if(strong)strong->_screen->noIdentity(why);});
        }
    });
}
- (void)openViewerMenu {
    __weak FHComputersController* weak=self;
    [FHViewerSettings chooseFrom:self changed:^{[weak draw];}];
}
- (void)chooseCodec {
    __weak FHComputersController* weak=self;
    [FHViewerSettings chooseCodecFrom:self changed:^{[weak draw];}];
}
// After going back from an HEVC failure or a missing offer, as the Android arm does: the reason, with "Use H.264".
- (void)offerCodecNotice {
    if(!_codecNotice || self.presentedViewController || self.navigationController.topViewController!=self)return;
    NSString* notice=_codecNotice;_codecNotice=nil;
    UIAlertController* alert=[UIAlertController alertControllerWithTitle:nil message:notice preferredStyle:UIAlertControllerStyleAlert];
    __weak FHComputersController* weak=self;
    [alert addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"headset_use_h264",nil) style:UIAlertActionStyleDefault handler:^(UIAlertAction* a){
        [FHViewerSettings useH264];[weak draw];
    }]];
    [alert addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"decoder_go_back",nil) style:UIAlertActionStyleCancel handler:nil]];
    [self presentViewController:alert animated:YES completion:nil];
}
// What ComputersScreen has the page say. A failed link is told by its kind, in the person's language; the reason in the program's words
// is in the log (continuation 18, settled point 5).
- (void)sayAbout:(Say)what computer:(const LastComputer&)computer listed:(BOOL)listed {
    NSString* sentence=nil;NSString* choose=listed?NSLocalizedString(@"choose_computer",nil):NSLocalizedString(@"finding_computers",nil);
    const auto named=[&](NSString* format){return [NSString stringWithFormat:format,text(computer.name)];};
    switch(what) {
        case Say::Looking:
            SessionLog::shared().write("looking for the computer last linked, to link it again");
            sentence=named(FHText(@"last_computer_looking"));break;
        case Say::NotFound:
            SessionLog::shared().write("the computer last linked was not found");
            sentence=[NSString stringWithFormat:@"%@\n%@",named(FHText(@"last_computer_not_found")),choose];break;
        case Say::Choose:sentence=choose;break;
        case Say::Connecting:sentence=NSLocalizedString(@"connecting",nil);break;
        case Say::PairFirst:sentence=sessionText(SessionStatus::Untrusted);break;
        case Say::PairInKdeConnect:sentence=NSLocalizedString(@"pair_in_kdeconnect",nil);break;
        case Say::NoAnswer:sentence=FHText(@"link_no_answer");break;
        case Say::BrokeOff:sentence=named(FHText(@"link_not_completed"));break;
        case Say::SearchRefused:sentence=FHText(@"search_refused");break;
        case Say::SeveralIdentities:sentence=FHText(@"link_several_identities");break;
        case Say::Keychain:sentence=FHText(@"link_keychain");break;
        case Say::LinkEnded:sentence=named(FHText(@"link_ended"));break;
        case Say::CatchRefused:sentence=_catchReason;break;
        case Say::NoSearch:sentence=FHText(@"search_failed");break;
        case Say::OtherIdentity:sentence=named(FHText(@"link_other_identity"));break;
        case Say::PairingChanged:sentence=FHText(@"link_pairing_changed");break;
        case Say::Unreadable:sentence=FHText(@"link_unreadable");break;
        case Say::Session:sentence=sessionText(SessionStatus::Failed);break;
        case Say::Viewer:sentence=_viewerReason;break;
    }
    [self tell:lineOf(what,listed) text:sentence code:{}];
}
// The block tells whatever is on top of this screen by then (continuation 17, settled point 2).
- (void)tickIn:(double)delay {
    __weak FHComputersController* weak=self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,static_cast<int64_t>(delay*NSEC_PER_SEC)),dispatch_get_main_queue(),^{
        FHComputersController* strong=weak;if(strong)strong->_screen->tick(seconds());
    });
}
- (void)disconnectPressed {_screen->disconnected();[self disconnect];}
- (void)closeComputers {[self disconnectPressed];} // The other mode opens in its place.
// Back from the Home Screen, or only from Control Centre or an alert, which never left the app: ComputersScreen knows which.
- (void)becameActive {SessionLog::shared().write("the app is active");_screen->active(seconds());}
// Row 1078: the Home button leaves the app, and the session stops cleanly: the computer is told (KDE Connect's stop
// after the RDP session closes), the log says so, the desktop screen is gone, and the link is closed. Apple: "first
// call beginBackgroundTask(expirationHandler:) and then run the task on a dispatch queue or secondary thread."
- (void)leftApp {
    const bool session=_screen->left(); // ComputersScreen decides whether the computer is told first.
    SessionLog::shared().write(session?"the app was left (Home button or another app): the desktop session stops":"the app was left: the link to the computer closes");
    // Round 8, R6-2: only the desktop screen goes (its session stops below). The Custom viewer page stays as it is, with
    // any change not saved yet: iOS gives an app no moment to ask at the Home button, a lock or a call, so nothing is
    // asked and nothing is lost; if iOS ends the app meanwhile, the page's unsaved state goes with it (ios/README.md).
    // Round 9, settled point 4: the desktop is told first, so its brightness give-back says "(the app was left)" whichever
    // of the two background observers iOS calls first (Apple does not document their order); the pop then finds nothing
    // left to give back.
    [_desktop appWasLeft];
    if([self.navigationController.topViewController isKindOfClass:FHDesktopController.class])[self.navigationController popToViewController:self animated:NO];
    if(!session){[self disconnect];return;}
    __weak FHComputersController* weak=self;
    _leaving=[UIApplication.sharedApplication beginBackgroundTaskWithName:@"Stop the desktop session" expirationHandler:^{
        FHComputersController* strong=weak;if(!strong)return;
        SessionLog::shared().write("the stop could not be sent to the computer before iOS suspended the app");
        [strong disconnect];[strong endLeaving];
    }];
    _run->leaving=true;_run->stopRdp();_run->action=5;
}
- (void)endLeaving {
    if(_leaving==UIBackgroundTaskInvalid)return;
    [UIApplication.sharedApplication endBackgroundTask:_leaving];_leaving=UIBackgroundTaskInvalid;
}
// The session left with the Home button is over: only now is there no link.
- (void)leftLinkClosed {[self disconnect];[self endLeaving];_screen->stopped(seconds());}
- (void)discover {
    // The new search finds every service again; the list keeps its own until then.
    for(NSNetService* service in _services)service.delegate=nil;
    [_services removeAllObjects];
    [_browser stop];_browser=[NSNetServiceBrowser new];_browser.delegate=self;
    [_browser searchForServicesOfType:@"_kdeconnect._udp." inDomain:@"local."];
}
// Also after the page that covered this one closed (the Custom viewer, the desktop).
- (void)viewDidAppear:(BOOL)animated {[super viewDidAppear:animated];_screen->cameIntoView(seconds());[self offerCodecNotice];}
- (void)viewWillDisappear:(BOOL)animated {[super viewWillDisappear:animated];_screen->covered(self.isBeingDismissed || self.isMovingFromParentViewController || self.navigationController.isBeingDismissed);}
- (void)dealloc {[[NSNotificationCenter defaultCenter] removeObserver:self];[_browser stop];if(_run)_run->stop();}
- (void)disconnect {
    [_desktop showSessionStatus:NSLocalizedString(@"disconnected",nil) terminal:YES failed:NO];
    ++_generation;if(_run)_run->stop();_run.reset();[_browser stop];
    for(NSNetService* service in _services){service.delegate=nil;[service stop];}
    [_services removeAllObjects];_screen->closed();
    [self tell:lineOf(SessionStatus::Stopped) text:NSLocalizedString(@"disconnected",nil) code:{}];
}
// Round 8, R6-2: only this screen's own questions go (ComputersScreen asks for it only without a page above); a question of a page above
// it (the Custom viewer's name for Save profile, its replace question) stays with what the person typed. With none open UIKit would hand
// the call to whoever presented this screen, and close it.
- (void)closeQuestions {if(self.presentedViewController)[self dismissViewControllerAnimated:NO completion:nil];}
// Row 1079: the hidden Catch settings are read at every Catch, and the viewer in use and its fit go to the log.
// There is a link, or one is being made (the link's loop takes the act once the computer is trusted).
// NO: it was refused, and _catchReason says why.
- (BOOL)catchNow {
    CatchSettings settings;std::shared_ptr<const Viewer> viewer;
    NSString* path=documentsFile(@(CatchSettingsName));
    NSData* data=path?[NSData dataWithContentsOfFile:path]:nil;
    std::optional<std::string> contents;if(data)contents.emplace(static_cast<const char*>(data.bytes),data.length);
    try {settings=settingsAtCatch(path && [NSFileManager.defaultManager fileExistsAtPath:path],contents,[FHViewerSettings builtInFitForScreen:self.view.window.screen]);}
    catch(const std::exception& error) {
        SessionLog::shared().write(std::string("Catch refused: the hidden Catch settings are faulty: ")+error.what());
        _catchReason=[NSString stringWithFormat:NSLocalizedString(@"catch_settings_invalid",nil),text(error.what())];return NO;
    }
    try {viewer=[FHViewerSettings viewerForWindow:self.view.window];}
    catch(...){_catchReason=viewerRefused("Catch refused: ");return NO;}
    // A Custom Catch names its profile and its numbers (round 4, finding 10).
    SessionLog::shared().write(describeCatch(settings,viewer->profileId(),viewer->mode==LensMode::ShineconFitD)+
        (_tracked?"; iStereoVR":"; Flat Headset")+"; codec "+HeadsetVideo::codecName([FHViewerSettings codec])+
        (viewer->mode==LensMode::Custom?"; "+viewer->customDescription:std::string()));
    {std::lock_guard<std::mutex> lock(_run->mutex);_run->settings=settings;}
    _run->action=4;return YES;
}
- (void)stopSession {if(_run){_run->stopRdp();_run->action=5;}}
- (void)netServiceBrowser:(NSNetServiceBrowser*)browser didNotSearch:(NSDictionary<NSString*,NSNumber*>*)error {
    const long code=[error[NSNetServicesErrorCode] intValue];
    SessionLog::shared().write("the search for computers did not start: error "+std::to_string(code));_screen->searchFailed(code);
}
- (void)netServiceBrowser:(NSNetServiceBrowser*)browser didFindService:(NSNetService*)service moreComing:(BOOL)more {
    if(_services.count>=64)return;[_services addObject:service];service.delegate=self;[service resolveWithTimeout:5];
}
- (void)netServiceBrowser:(NSNetServiceBrowser*)browser didRemoveService:(NSNetService*)service moreComing:(BOOL)more {
    [_services removeObject:service];_screen->lost(bytes(service.name));
}
- (void)netServiceDidResolveAddress:(NSNetService*)service {
    NSDictionary* txt=[NSNetService dictionaryFromTXTRecordData:service.TXTRecordData ?: [NSData data]];
    NSString* peerId=[[NSString alloc] initWithData:txt[@"id"] ?: [NSData data] encoding:NSUTF8StringEncoding];
    NSString* version=[[NSString alloc] initWithData:txt[@"protocol"] ?: [NSData data] encoding:NSUTF8StringEncoding];
    NSString* peerName=[[NSString alloc] initWithData:txt[@"name"] ?: [NSData data] encoding:NSUTF8StringEncoding];
    std::vector<std::string> addresses;for(NSData* address in service.addresses)addresses.emplace_back(static_cast<const char*>(address.bytes),address.length);
    if(const auto computer=announced(bytes(peerId ?: @""),bytes(version ?: @""),bytes(peerName ?: @""),addresses.size(),service.port,_identityId))_screen->found(bytes(service.name),*computer,addresses);
}
// The page's sections and rows, as pageOf() gave them; each kind of row has one drawing.
- (NSInteger)numberOfSectionsInTableView:(UITableView*)view {return _page.sections.size();}
- (NSInteger)tableView:(UITableView*)view numberOfRowsInSection:(NSInteger)section {return _page.sections[section].rows.size();}
- (UIView*)tableView:(UITableView*)view viewForHeaderInSection:(NSInteger)section {
    switch(_page.sections[section].heading) {
        case PageSection::Heading::Computers:return FHHeading(NSLocalizedString(@"computers",nil),NO);
        case PageSection::Heading::Setup:return FHHeading(FHText(@"setup_heading"),NO);
        case PageSection::Heading::None:break;
    }
    return nil;
}
- (UIView*)tableView:(UITableView*)view viewForFooterInSection:(NSInteger)section {
    return _page.viewerLocked && _page.sections[section].heading==PageSection::Heading::Setup?FHHeading(NSLocalizedString(@"viewer_disconnect",nil),YES):nil;
}
- (UITableViewCell*)tableView:(UITableView*)view cellForRowAtIndexPath:(NSIndexPath*)path {
    const PageRow& row=_page.sections[path.section].rows[path.row];UITableViewCell* cell=nil;
    UIColor* accent=FHColor(@"AccentColor");
    switch(row.kind) {
        case PageRow::Kind::Mode:return FHModeCell(_tracked,self.title,_tracked?FHText(@"mode_vr_line"):FHText(@"mode_flat_line"));
        case PageRow::Kind::Pairing:return FHCard([UIImage imageNamed:@"Emblem"],accent,FHText(@"pairing_required"),_sentence,NO);
        case PageRow::Kind::Failure:return FHCard(FHSymbol(@"xmark.octagon.fill"),FHColor(@"ErrorText"),_sentence,failureNote(_code),YES);
        case PageRow::Kind::Status:cell=FHCell(nil,accent,nil,_sentence);cell.selectionStyle=UITableViewCellSelectionStyleNone;break;
        case PageRow::Kind::Computer:
            cell=FHCell(FHSymbol(row.linked?@"checkmark.circle.fill":@"desktopcomputer"),row.linked?FHColor(@"LinkedMark"):accent,text(row.computer.name),row.says?_sentence:row.ready?sessionText(SessionStatus::Idle):nil);
            cell.accessoryType=row.linked?UITableViewCellAccessoryCheckmark:UITableViewCellAccessoryDisclosureIndicator;break;
        case PageRow::Kind::Viewer:
            cell=FHCell(FHSymbol(@"eyeglasses"),_page.viewerLocked?FHColor(@"SecondaryText"):accent,NSLocalizedString(@"viewer_title",nil),[FHViewerSettings name]);
            cell.accessoryType=_page.viewerLocked?UITableViewCellAccessoryNone:UITableViewCellAccessoryDisclosureIndicator;break;
        case PageRow::Kind::Codec:cell=FHCell(FHSymbol(@"film"),accent,FHText(@"codec_title"),[FHViewerSettings codecName]);cell.accessoryType=UITableViewCellAccessoryDisclosureIndicator;break;
    }
    if(row.done>=0)FHBar(cell,row.done);
    if(row.busy)FHBusy(cell);
    return cell;
}
- (void)tableView:(UITableView*)view didSelectRowAtIndexPath:(NSIndexPath*)path {
    [view deselectRowAtIndexPath:path animated:YES];
    const PageRow row=_page.sections[path.section].rows[path.row]; // A copy: what is done here draws the page again.
    switch(row.kind) {
        case PageRow::Kind::Computer:_screen->tapped(row.computer.id);break;
        case PageRow::Kind::Viewer:_screen->viewerPressed();break;
        case PageRow::Kind::Codec:[self chooseCodec];break;
        case PageRow::Kind::Mode: case PageRow::Kind::Pairing: case PageRow::Kind::Failure: case PageRow::Kind::Status:break;
    }
}
- (void)link:(const LastComputer&)computer at:(const std::vector<std::string>&)addresses {
    SessionLog::shared().write("linking a computer of the list: "+std::to_string(addresses.size())+" address(es)");
    const std::string peerId=computer.id;std::string pin;Identity identity;NSString* group;
    try {group=sharedGroup();identity=loadSharedIdentity(group);pin=sharedPeerPin(group,peerId);SharedTrust trust(certificatePin(identity.certificate),pin);}
    catch(...) {
        const auto refusal=thrown(LinkFailure::Keychain);
        SessionLog::shared().write(std::string("the link cannot begin: ")+refusal.what());_screen->linkRefused(peerId,refusal.kind);return;
    }
    std::shared_ptr<const Viewer> viewer;
    try {viewer=[FHViewerSettings viewerForWindow:self.view.window];}
    catch(...){_viewerReason=viewerRefused("the link cannot begin: ");_screen->linkRefused(peerId,LinkFailure::Viewer);return;}
    if(_run)_run->stop();auto run=std::make_shared<Run>();_run=run;const NSUInteger generation=++_generation;
    UIScreen* screen=self.view.window.screen;
    const CGRect bounds=screen.nativeBounds;
    PanelSize panel{static_cast<int>(std::max(bounds.size.width,bounds.size.height)),static_cast<int>(std::min(bounds.size.width,bounds.size.height)),static_cast<int>(screen.maximumFramesPerSecond*1000),viewer->profileId()};
    panel.tracked=_tracked;const BOOL tracked=_tracked;
    const std::uint16_t rotation=displayRotation([FHViewerSettings turnedOf:self.view.window]);
    __weak FHComputersController* weak=self;
    std::thread([run,identity,peerId,pin,addresses,weak,generation,panel,viewer,group,tracked,rotation]{@autoreleasepool {
        LinkFailure otherwise=LinkFailure::Network; // What an error without a kind of its own is: until the computer proved itself, and after.
        try {
            const SharedTrust trust(certificatePin(identity.certificate),pin);
            auto checkTrust=[&]{requireSharedTrust(group,peerId,trust);};
            checkTrust();
            std::unique_ptr<PairingChannel> proved;
            reachComputer(addresses,[&](const std::string& address){
                if(address.size()<sizeof(sockaddr) || address.size()>sizeof(sockaddr_storage))return false;
                sockaddr_storage storage{};std::copy(address.begin(),address.end(),reinterpret_cast<char*>(&storage));const auto* sa=reinterpret_cast<const sockaddr*>(&storage);
                if(sa->sa_family!=AF_INET && sa->sa_family!=AF_INET6)return false;
                int fd=socket(sa->sa_family,SOCK_STREAM,0);if(fd<0)return false;
                {std::lock_guard<std::mutex> lock(run->mutex);run->fd=fd;}
                int flags=fcntl(fd,F_GETFL,0);if(flags<0 || fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0)throw std::runtime_error("Socket setup failed");
                int result=connect(fd,sa,static_cast<socklen_t>(address.size()));
                if(result<0 && errno==EINPROGRESS){pollfd p{fd,POLLOUT,0};result=poll(&p,1,5000);int error=0;socklen_t size=sizeof(error);if(result>0 && getsockopt(fd,SOL_SOCKET,SO_ERROR,&error,&size)==0 && !error)result=0;else result=-1;}
                if(result==0 && !run->canceled){if(fcntl(fd,F_SETFL,flags)<0)throw std::runtime_error("Socket setup failed");return true;}
                run->closeSocket();return false;
            },[&]{
                proved=std::make_unique<PairingChannel>(run->fd,identity);
                try {proved->handshake(peerId,pin);}
                catch(const OtherPeer& peer){SessionLog::shared().write(std::string("one address answered with another identity: ")+peer.what());throw LinkRefusal(LinkFailure::OtherIdentity,peer.what());}
            },[&]{proved.reset();run->closeSocket();},[&]{return run->canceled.load();});
            if(run->canceled)throw std::runtime_error("Connection canceled");
            PairingChannel& channel=*proved;otherwise=LinkFailure::Session;
            sockaddr_storage endpoint{};socklen_t length=sizeof(endpoint);char host[NI_MAXHOST];
            if(getpeername(run->fd,reinterpret_cast<sockaddr*>(&endpoint),&length)!=0 ||
               getnameinfo(reinterpret_cast<sockaddr*>(&endpoint),length,host,sizeof(host),nullptr,0,NI_NUMERICHOST)!=0)throw std::runtime_error("Peer address unavailable");
            const auto verifiedPin=certificatePin(channel.certificate());
            SessionControl control(peerId,verifiedPin,certificatePin(identity.certificate),host,panel);
            bool authorized=false;SessionStatus shown=SessionStatus::Untrusted;
            RdpSession::Failure failure=RdpSession::Failure::None;std::string failureName,codecReason;
            auto publish=[&](SessionStatus status){
                __weak FHComputersController* recipient=weak;const auto epoch=generation;const auto task=run;
                std::shared_ptr<Frames> frames;std::shared_ptr<DecoderChoice> choice;std::shared_ptr<HeadsetVideo> headset;
                std::shared_ptr<PoseLink> poseLink;std::shared_ptr<osd::MessageKeys> menuKeys;CatchSettings settings;
                SessionLog::shared().write(std::string("status: ")+statusName(status));
                const auto why=failure;const std::string whyName=failureName,whyCodec=codecReason;
                {std::lock_guard<std::mutex> lock(run->mutex);if(run->rdp){frames=run->rdp->frames();choice=run->rdp->decoderChoice();headset=run->rdp->headsetVideo();}poseLink=run->pose;menuKeys=run->menuKeys;settings=run->settings;}
                dispatch_async(dispatch_get_main_queue(), ^{
                    FHComputersController* strong=recipient;if(!strong || strong->_generation!=epoch || task->canceled)return;
                    const SessionView view=strong->_screen->sessionChanged(status,why==RdpSession::Failure::Codec,frames && frames->active(),strong->_desktop!=nil,strong.navigationController.topViewController==strong);
                    NSString* sentence=sessionText(status);std::string code;
                    switch(view.text) {
                        case SessionView::Text::Status:break;
                        case SessionView::Text::Failure:sentence=failureText(why);code=whyName;break;
                        // HEVC that could not be used ends the session with its reason, and "Use H.264" is offered after going back.
                        case SessionView::Text::Hevc:
                            strong->_codecNotice=[NSString stringWithFormat:NSLocalizedString(@"headset_hevc_failed",nil),text(whyCodec)];
                            sentence=strong->_codecNotice;code=whyName;break;
                    }
                    if(view.say)[strong tell:lineOf(status) text:sentence code:code];
                    if(view.open) {
                        FHDesktopController* desktop=[[FHDesktopController alloc] initWithFrames:frames decoderChoice:choice viewer:viewer headset:headset catchSettings:settings];
                        desktop.onStop=^{task->stopRdp();task->action=5;};strong->_desktop=desktop;
                        if(poseLink){[desktop usePose:poseLink menuKeys:menuKeys];[desktop showPoseState:strong->_poseState reason:strong->_poseReason source:strong->_poseSource rate:strong->_poseRate];}
                        __weak FHComputersController* owner=strong;
                        desktop.onCodecNotice=^(NSString* notice){FHComputersController* o=owner;if(o)o->_codecNotice=notice;};
                        [strong.navigationController pushViewController:desktop animated:NO];
                    }
                    [strong->_desktop showSessionStatus:view.text==SessionView::Text::Status?sentence:failureMessage(sentence,code) terminal:view.ends failed:view.failed];
                    [strong offerCodecNotice];
                });
            };
            auto send=[&](const Json& value){if(!value.is_null())channel.send(value);};
            auto finish=[&](SessionStatus status){
                std::shared_ptr<RdpSession> session;
                {std::lock_guard<std::mutex> lock(run->mutex);session=std::move(run->rdp);}
                if(session)session->stop();send(control.stop(status));
            };
            checkTrust();run->approved=true;
            const LastComputer itself{peerId,channel.peerName()}; // The name the computer gave after it proved itself, whatever anybody announces.
            dispatch_async(dispatch_get_main_queue(), ^{FHComputersController* strong=weak;if(strong && strong->_generation==generation && run->approved)strong->_screen->linkMade(itself);});
            while(!run->canceled) {
                checkTrust();
                const int action=run->action.exchange(0);
                if(!authorized) {
                    control.authorize(verifiedPin);authorized=true;send(control.capabilities());send(control.capabilityRequest());
                }
                if(action==4 && run->approved)send(control.request(mono()));
                if(action==5) {
                    finish(SessionStatus::Stopped);
                    // Left with the Home button: the computer has been told, so the link closes now (see leftApp).
                    if(run->leaving){SessionLog::shared().write("the desktop session stopped and the computer was told, because the app was left");break;}
                }
                if(run->rdp && run->rdp->decoderChoice()->state()==DecoderChoice::State::Waiting)control.waitingForDecoderChoice(mono());
                // A kept ask the computer never answered ends with its own sentence (NoAnswer); a request, Timeout.
                if(control.expire(mono()))finish(control.status());
                // Row 762i, continuation 10: the question again while a kept ask waits, or the request once the answer says yes.
                send(control.poll(mono()));
                if(run->rdp) {
                    const auto rdpState=run->rdp->state();
                    if(rdpState==RdpSession::State::Connected)send(control.connected());
                    else if(rdpState==RdpSession::State::CertificateRejected)finish(SessionStatus::Certificate);
                    else if(rdpState==RdpSession::State::Refused)finish(SessionStatus::Refused);
                    else if(rdpState==RdpSession::State::Failed){failure=run->rdp->failure();failureName=run->rdp->failureName();codecReason=run->rdp->codecFailure();finish(SessionStatus::Failed);}
                    else if(rdpState==RdpSession::State::Stopped)finish(SessionStatus::Stopped);
                }
                if(authorized && shown!=control.status()){shown=control.status();publish(shown);}
                Json value;if(!channel.receive(value,200))continue;
                if(value["type"]!="kdeconnect.pair") {
                    if(value["type"]!="kdeconnect.virtualmonitor" && value["type"]!="kdeconnect.virtualmonitor.request")continue;
                    if(!authorized || !run->approved){publish(SessionStatus::Untrusted);continue;}
                    control.receive(value,mono());
                    if(auto grant=control.takeGrant()) {
                        checkTrust();
                        // The codec is read at each grant, so a change applies from the next desktop caught.
                        // iStereoVR: Core Motion behind the pose channel, in the same RDP session (Session/PoseLink.hpp).
                        std::shared_ptr<PoseLink> poseLink;std::shared_ptr<osd::MessageKeys> menuKeys;
                        if(tracked) {
                            CatchSettings settings;{std::lock_guard<std::mutex> lock(run->mutex);settings=run->settings;}
                            NSString* record=nil;
                            if(settings.recordMotion) {
                                NSDateFormatter* format=[NSDateFormatter new];format.dateFormat=@"yyyyMMdd-HHmmss";
                                format.locale=[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
                                record=documentsFile([NSString stringWithFormat:@"motion-%@.rec",[format stringFromDate:NSDate.date]]);
                            }
                            auto link=std::make_shared<std::weak_ptr<PoseLink>>();
                            auto sensor=makeMotionSensor([link](const pose::Reading& reading){if(auto l=link->lock())l->offer(reading);},rotation,record?bytes(record):std::string());
                            __weak FHComputersController* recipient=weak;const auto epoch=generation;
                            poseLink=std::make_shared<PoseLink>(sensor,[]{return motionClock();},[recipient,epoch](pose::State state,pose::Reason reason,std::uint16_t source,std::uint16_t rate){
                                dispatch_async(dispatch_get_main_queue(),^{
                                    FHComputersController* strong=recipient;if(!strong || strong->_generation!=epoch)return;
                                    strong->_poseState=state;strong->_poseReason=reason;strong->_poseSource=source;strong->_poseRate=rate;
                                    [strong->_desktop showPoseState:state reason:reason source:source rate:rate];
                                });
                            });
                            *link=poseLink;
                            poseLink->setRecenterCancelled([recipient,epoch]{
                                dispatch_async(dispatch_get_main_queue(),^{
                                    FHComputersController* strong=recipient;if(strong && strong->_generation==epoch)[strong->_desktop recenterCancelled];
                                });
                            });
                            // Round 8: the menu takes the keys of the computer's controller (MENU_KEY on the pose channel,
                            // docs/pose-channel-menu-keys.md), so HELLO offers them; set before the channel can open. The
                            // pose worker hands each key to this queue; the desktop screen applies them on its menu timer.
                            menuKeys=std::make_shared<osd::MessageKeys>();
                            poseLink->setMenuKeys([menuKeys](const pose::MenuKeyEvent& e){menuKeys->push(e.key==pose::MenuKeyCode::Up?osd::Key::Up:osd::Key::Down,e.pressed,e.cancelled);});
                        }
                        auto session=std::make_shared<RdpSession>(std::move(grant),[FHViewerSettings codec],HeadsetVideo::DecoderFactory{},poseLink);
                        {std::lock_guard<std::mutex> lock(run->mutex);
                            // Forget/background may race the reply. Publish and start under
                            // the same lock that stopRdp uses to obtain the active adapter.
                            if(!run->approved || run->canceled){control.revoke();authorized=false;session->stop();continue;}
                            run->rdp=session;run->pose=poseLink;run->menuKeys=menuKeys;session->start();
                        }
                    }
                    const auto status=control.status();
                    if(status==SessionStatus::Invalid || status==SessionStatus::Refused || status==SessionStatus::Stopped || status==SessionStatus::Unavailable || status==SessionStatus::Timeout)finish(status);
                    continue;
                }
                // KDE Connect is the sole pairing UI and trust writer. A peer asking
                // to pair again cannot grant a session through this receiver.
                run->approved=false;finish(SessionStatus::Untrusted);control.revoke();
                throw LinkRefusal(LinkFailure::PairingGone,"Pair in KDE Connect");
            }
            run->approved=false;control.revoke();run->stopRdp();run->closeSocket();
            __weak FHComputersController* recipient=weak;const auto epoch=generation;
            // The loop ends without an error only when the app was left (a link closed here has another generation).
            dispatch_async(dispatch_get_main_queue(), ^{FHComputersController* strong=recipient;if(strong && strong->_generation==epoch)[strong leftLinkClosed];});
        }catch(...) {run->approved=false;run->stopRdp();run->closeSocket();__weak FHComputersController* recipient=weak;const auto epoch=generation;const auto task=run;
            // Only an error that says so is a pairing that is gone (continuation 17, settled point 4).
            const auto refusal=thrown(otherwise);
            if(!task->canceled)SessionLog::shared().write(failureLog(refusal.kind,refusal.what()));
            // A desktop's page is open only over a link that was made: it says what the status line does, and ends.
            dispatch_async(dispatch_get_main_queue(), ^{FHComputersController* strong=recipient;if(strong && strong->_generation==epoch && !task->canceled){
                strong->_screen->linkFailed(peerId,refusal.kind,refusal.strangers);
                [strong->_desktop showSessionStatus:failureMessage(strong->_sentence,strong->_code) terminal:YES failed:YES];}});}
    }}).detach();
    _screen->linkBegan(peerId);
}
@end
