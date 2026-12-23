// SPDX-License-Identifier: GPL-3.0-or-later
// Sources/Computers.mm itself, run on Linux (row 762i, continuation 18, settled point 4): the file the phone runs, with the app's
// own pairing, session control and log, on Tests/ObjCRun's stand-in for Foundation, UIKit, the keychain and Bonjour. The
// computers are real TLS peers on this machine with certificates of their own. A row says a rule and reads what the person
// would: the page's cards, rows and buttons, the Viewer menu; and what the computer got. Not here: when iOS sends its events, Apple's keychain and
// Bonjour, the desktop's own page and FreeRDP.
#include "ObjCRun/Kit.h"
#import "../Sources/Computers.h"
#import "../Sources/Root.h"
#import "../Sources/Desktop.h"
#import "../Sources/ViewerSettings.h"
#import "../Sources/MotionSensor.h"
#include "../Pairing/Pairing.hpp"
#include "../Session/RdpSession.hpp"
#include "../Session/SessionLog.hpp"
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <arpa/inet.h>
#include <cstdarg>
#include <dlfcn.h>
#include <fcntl.h>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <poll.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
using namespace flatheadset;
// A socket that cannot be set up, while SETUPFAILS.
static std::atomic<bool> setupFails{false};
static int setUp(const char* real,int fd,int what,long with){if(setupFails && what==F_SETFL){errno=EINVAL;return -1;}return reinterpret_cast<int (*)(int,int,...)>(dlsym(RTLD_NEXT,real))(fd,what,with);}
extern "C" int fcntl(int fd,int what,...){va_list a;va_start(a,what);const long with=va_arg(a,long);va_end(a);return setUp("fcntl",fd,what,with);}
extern "C" int fcntl64(int fd,int what,...){va_list a;va_start(a,what);const long with=va_arg(a,long);va_end(a);return setUp("fcntl64",fd,what,with);}
namespace flatheadset {
// The desktop session: connected at once, with a picture, until FAILS() ends it by its kind. STOPTHROWS: it cannot be ended.
static std::atomic<RdpSession::Failure> endsBy{RdpSession::Failure::None};static std::atomic<bool> stopThrows{false};static std::atomic<RdpSession*> running{nullptr};
static const std::thread::id mainThread=std::this_thread::get_id();
struct RdpSession::Native {};
RdpSession::RdpSession(std::unique_ptr<SessionGrant> grant,HeadsetVideo::Codec,HeadsetVideo::DecoderFactory,std::shared_ptr<PoseLink> pose):grant_(std::move(grant)),frames_(std::make_shared<Frames>(1920,1080)),decoderChoice_(std::make_shared<DecoderChoice>(frames_)),pose_(std::move(pose)){}
RdpSession::~RdpSession(){RdpSession* self=this;running.compare_exchange_strong(self,nullptr);}
void RdpSession::start(){running=this;status_=State::Connected;}
void RdpSession::stop(){if(status_==State::Connected)status_=State::Stopped;if(stopThrows && std::this_thread::get_id()!=mainThread)throw std::runtime_error("the session did not end");}
void RdpSession::headsetFailed(){failure_=endsBy.load();status_=State::Failed;}
std::string RdpSession::codecFailure() const {return "no HEVC decoder";}
std::string RdpSession::failureName() const {return "ERRCONNECT_TEST";}
std::shared_ptr<pose::Sensor> makeMotionSensor(std::function<void(const pose::Reading&)>,std::uint16_t,std::string){return {};}
std::uint64_t motionClock(){return 0;}
const char* Viewer::profileId() const {return "none";} // The viewers have their own tests.
}
static void fails(RdpSession::Failure f){endsBy=f;if(auto* s=running.load())s->headsetFailed();}
static int viewerMenus=0,codecMenus=0;static std::string viewerName="Viewer";static void (^viewerTold)(void)=nil;static std::string viewerRefusal;
@implementation FHViewerSettings
+ (std::shared_ptr<const Viewer>)viewerForWindow:(UIWindow*)w {
    if(!viewerRefusal.empty())throw FHViewerRefusal(viewerRefusal);
    if(!w)throw std::runtime_error("no screen");
    auto v=std::make_shared<Viewer>();v->mode=LensMode::None;v->width=1920;v->height=1080;return v;
}
+ (FHFit)builtInFitForScreen:(UIScreen*)s {return FHFit{};}
+ (flatheadset::Turned)turnedOf:(UIWindow*)w {return Turned::HomeRight;}
+ (NSString*)name {return kit::ns(viewerName);}
+ (void)chooseFrom:(UIViewController*)p changed:(void (^)(void))c {++viewerMenus;viewerTold=c;}
+ (HeadsetVideo::Codec)codec {return HeadsetVideo::Codec::Automatic;}
+ (NSString*)codecName {return @"Automatic";}
+ (void)useH264 {}
+ (void)chooseCodecFrom:(UIViewController*)p changed:(void (^)(void))c {++codecMenus;}
@end
// The desktop's page: what it was told.
struct Page { int opened=0,left=0;std::string says;bool ended=false,failed=false; };static Page desktopPage;
@implementation FHDesktopController
- (instancetype)initWithFrames:(std::shared_ptr<Frames>)f decoderChoice:(std::shared_ptr<DecoderChoice>)c viewer:(std::shared_ptr<const Viewer>)v headset:(std::shared_ptr<HeadsetVideo>)h catchSettings:(const CatchSettings&)s {++desktopPage.opened;return self;}
- (void)showSessionStatus:(NSString*)s terminal:(BOOL)t failed:(BOOL)f {desktopPage.says=kit::str(s);desktopPage.ended=t;desktopPage.failed=f;}
- (void)usePose:(std::shared_ptr<PoseLink>)p menuKeys:(std::shared_ptr<osd::MessageKeys>)k {}
- (void)recenterCancelled {}
- (void)showPoseState:(pose::State)s reason:(pose::Reason)r source:(uint16_t)o rate:(uint16_t)a {}
- (void)appWasLeft {++desktopPage.left;}
@end
@interface UIViewController (FHGlueTest)
- (void)setNavigationController:(UINavigationController*)n;
- (void)viewDidLayoutSubviews;
- (UIInterfaceOrientationMask)navigationControllerSupportedInterfaceOrientations:(UINavigationController*)n;
@end
@interface NSObject (FHGlueTest)
- (NSInteger)numberOfSectionsInTableView:(UITableView*)v;
- (UIView*)tableView:(UITableView*)v viewForHeaderInSection:(NSInteger)s;
- (UIView*)tableView:(UITableView*)v viewForFooterInSection:(NSInteger)s;
- (NSInteger)tableView:(UITableView*)v numberOfRowsInSection:(NSInteger)s;
- (UITableViewCell*)tableView:(UITableView*)v cellForRowAtIndexPath:(NSIndexPath*)p;
- (void)tableView:(UITableView*)v didSelectRowAtIndexPath:(NSIndexPath*)p;
- (void)netServiceBrowser:(id)b didFindService:(NSNetService*)s moreComing:(BOOL)m;
- (void)netServiceBrowser:(id)b didRemoveService:(NSNetService*)s moreComing:(BOOL)m;
- (void)netServiceBrowser:(id)b didNotSearch:(NSDictionary*)e;
- (void)netServiceDidResolveAddress:(NSNetService*)s;
@end
// A page above the list with sides of its own, as the Custom viewer's.
@interface FHSidePage : UIViewController
@end
@implementation FHSidePage
- (UIInterfaceOrientationMask)supportedInterfaceOrientations {return UIInterfaceOrientationMaskLandscape;}
@end
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());std::fflush(stdout);if(!ok)++failures;}
// KDE Connect's kind of identity: a P-256 key and a certificate signed by it, whose name is the device's.
struct Device { std::string id,der,raw,pem,key; };
Device device(const std::string& id) {
    Device d;d.id=id;
    EVP_PKEY* k=EVP_EC_gen("P-256");X509* c=X509_new();X509_set_version(c,2);ASN1_INTEGER_set(X509_get_serialNumber(c),1);
    X509_gmtime_adj(X509_getm_notBefore(c),-86400);X509_gmtime_adj(X509_getm_notAfter(c),8640000);X509_set_pubkey(c,k);
    X509_NAME* n=X509_NAME_new();X509_NAME_add_entry_by_txt(n,"CN",MBSTRING_ASC,reinterpret_cast<const unsigned char*>(id.c_str()),-1,-1,0);
    X509_set_subject_name(c,n);X509_set_issuer_name(c,n);X509_NAME_free(n);X509_sign(c,k,EVP_sha256());
    unsigned char* out=nullptr;int size=i2d_X509(c,&out);d.der.assign(reinterpret_cast<char*>(out),static_cast<std::size_t>(size));OPENSSL_free(out);
    std::size_t length=0;unsigned char pub[65];EVP_PKEY_get_octet_string_param(k,"pub",pub,sizeof(pub),&length);BIGNUM* s=nullptr;EVP_PKEY_get_bn_param(k,"priv",&s);
    unsigned char scalar[32];BN_bn2binpad(s,scalar,32);BN_clear_free(s);d.raw.assign(reinterpret_cast<char*>(pub),65);d.raw.append(reinterpret_cast<char*>(scalar),32);
    d.pem=certificateFromDer(d.der);BIO* b=BIO_new(BIO_s_mem());PEM_write_bio_PrivateKey(b,k,nullptr,nullptr,0,nullptr,nullptr);
    char* text=nullptr;const long count=BIO_get_mem_data(b,&text);d.key.assign(text,static_cast<std::size_t>(count));BIO_free(b);X509_free(c);EVP_PKEY_free(k);
    return d;
}
// A computer on the network with KDE Connect: it answers at ADDRESS until it is switched off. NAME: what it says it is called once it
// proved itself. GRANTS: it gives the desktop it is asked for. MANNERS: what it does with a connection.
enum class Manners { Link, Silent, NotTls };
class Computer {
public:
    explicit Computer(const Device& d,Manners m=Manners::Link):device_(d),manners_(m) {
        listener_=socket(AF_INET,SOCK_STREAM,0);sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        if(bind(listener_,reinterpret_cast<sockaddr*>(&a),sizeof(a))!=0 || listen(listener_,8)!=0)std::abort();
        socklen_t n=sizeof(a);getsockname(listener_,reinterpret_cast<sockaddr*>(&a),&n);
        address.assign(reinterpret_cast<const char*>(&a),sizeof(a));thread_=std::thread([this]{run();});
    }
    ~Computer(){off();}
    void off(){over_=true;if(thread_.joinable())thread_.join();if(listener_>=0){close(listener_);listener_=-1;}}
    void drop(){drop_=true;}     // The connection breaks.
    void unpair(){unpair_=true;} // It asks to pair: it no longer trusts the phone.
    std::string address,name="Studio";bool grants=false;std::atomic<int> links{0},desktops{0},stops{0},took{0}; // TOOK: connections.
    std::atomic<bool> linked{false}; // DESKTOPS: how often the desktop was asked for.
private:
    Device device_;Manners manners_;int listener_=-1;std::thread thread_;std::atomic<bool> over_{false},drop_{false},unpair_{false};
    void run(){while(!over_){pollfd p{listener_,POLLIN,0};if(poll(&p,1,20)>0){const int fd=accept(listener_,nullptr,nullptr);if(fd>=0){serve(fd);close(fd);linked=false;}}}}
    void serve(int fd) {
        timeval limit{5,0};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof(limit));
        ++took;char c;std::string line;while(read(fd,&c,1)==1 && c!='\n')line+=c;
        if(manners_==Manners::NotTls){const char no[]="not TLS at all\n";(void)!write(fd,no,sizeof(no));return;}
        if(manners_==Manners::Silent){while(!over_)usleep(5000);return;}
        SSL_CTX* ctx=SSL_CTX_new(TLS_method());BIO* b=BIO_new_mem_buf(device_.pem.data(),-1);X509* cert=PEM_read_bio_X509(b,nullptr,nullptr,nullptr);BIO_free(b);
        b=BIO_new_mem_buf(device_.key.data(),-1);EVP_PKEY* key=PEM_read_bio_PrivateKey(b,nullptr,nullptr,nullptr);BIO_free(b);
        SSL_CTX_use_certificate(ctx,cert);SSL_CTX_use_PrivateKey(ctx,key);SSL_CTX_set_verify(ctx,SSL_VERIFY_NONE,nullptr);
        SSL* tls=SSL_new(ctx);SSL_set_fd(tls,fd);
        const auto say=[&](const Json& v){const auto t=v.dump()+"\n";SSL_write(tls,t.data(),static_cast<int>(t.size()));};
        if(SSL_connect(tls)==1) {
            Identity me;me.id=device_.id;Json greeting=identityPacket(me);greeting["body"]["deviceName"]=name;say(greeting);
            std::string pending;drop_=unpair_=false;
            while(!over_ && !drop_) {
                if(unpair_.exchange(false))say(packet("kdeconnect.pair",{{"pair",true},{"timestamp",1}}));
                pollfd p{fd,POLLIN,0};if(!SSL_pending(tls) && poll(&p,1,10)<=0)continue;
                char buffer[4096];const int n=SSL_read(tls,buffer,sizeof(buffer));if(n<=0)break;pending.append(buffer,static_cast<std::size_t>(n));
                for(std::size_t end;(end=pending.find('\n'))!=std::string::npos;pending.erase(0,end+1)) {
                    const Json v=parsePacket(pending.substr(0,end));
                    if(v["type"]=="kdeconnect.identity"){++links;linked=true;}
                    if(v["type"]!="kdeconnect.virtualmonitor.request")continue;
                    if(v["body"]["action"]=="requestCapabilities")say(packet("kdeconnect.virtualmonitor",{{"protocolVersion",2},{"action","capabilities"},{"supports_remote_desktop",true},{"supports_virt_mon",true},{"nativePanelVersion",1}}));
                    if(v["body"]["action"]=="stop")++stops;
                    if(v["body"]["action"]!="request")continue;
                    ++desktops;
                    if(grants)say(packet("kdeconnect.virtualmonitor.request",{{"protocolVersion",2},{"action","connect"},{"sessionId",v["body"]["sessionId"]},{"protocol","rdp"},{"security","nla"},
                        {"certificateHash","sha256"},{"status","ready"},{"panel",v["body"]["panel"]},{"port",3389},{"username","u"},{"password","p"},{"certificateFingerprint",std::string(64,'a')}}));
                }
            }
        }
        SSL_free(tls);SSL_CTX_free(ctx);X509_free(cert);EVP_PKEY_free(key);shutdown(fd,SHUT_RDWR);
    }
};
bool until(const std::function<bool()>& what,double seconds=6) {
    for(int i=0;i<seconds*200;++i){kit::turn();if(what())return true;usleep(5000);}
    return false;
}
void settle(){for(int i=0;i<60;++i){kit::turn();usleep(5000);}} // What was not to happen had its time.
// The phone with the Computers screen, worked by a person.
struct Phone {
    UIWindow* window=[UIWindow new];FHRootController* pages=nil;FHComputersController* screen=nil;UIViewController* page=nil;
    explicit Phone(LaunchTarget target=LaunchTarget::IStereoVR){kit::applicationActive(true);open(target);}
    ~Phone(){@autoreleasepool {close();}kit::turn();settle();}
    void open(LaunchTarget target){@autoreleasepool {pages=[[FHRootController alloc] initWithTarget:target];shown();}kit::turn();}
    void shown(){screen=static_cast<FHComputersController*>(pages.viewControllers.firstObject);kit::show(screen,window);[screen viewDidAppear:NO];} // The first page comes into view.
    void cover(){@autoreleasepool {[screen viewWillDisappear:NO];kit::show(screen,nil);page=[FHSidePage new];kit::onTop(pages,page);}kit::turn();} // The Custom viewer's page.
    void uncover(){@autoreleasepool {[pages popToViewController:screen animated:NO];kit::show(screen,window);[screen viewDidAppear:NO];}kit::turn();}
    void leave(){kit::applicationActive(false);kit::notify(UIApplicationDidEnterBackgroundNotification);}
    void comeBack(){kit::applicationActive(true);kit::notify(UIApplicationDidBecomeActiveNotification);}
    void close(){if(!screen)return;kit::going(screen,true);[screen viewWillDisappear:NO];[screen setNavigationController:nil];screen=nil;}
    // The page as it is drawn, read by what each row shows.
    struct Seen { kit::Cell cell;NSIndexPath* at;std::string kind; };
    std::vector<Seen> seen() {
        std::vector<Seen> all;
        @autoreleasepool {
            id page=screen;UITableView* list=screen.tableView;const int sections=static_cast<int>([page numberOfSectionsInTableView:list]);
            for(int s=0;s<sections;++s)for(int i=0;i<static_cast<int>([page tableView:list numberOfRowsInSection:s]);++i) {
                NSIndexPath* at=kit::path(s,i);const auto c=kit::read([page tableView:list cellForRowAtIndexPath:at]);
                all.push_back({c,at,c.image=="Emblem"?"pairing":c.image=="xmark.octagon.fill"?"failure":c.image=="OrbitMark" || c.image=="FlatMark"?"mode":c.image=="eyeglasses"?"viewer":c.image=="film"?"codec":c.title.empty()?"status":"computer"});
            }
        }
        return all;
    }
    std::string heading(bool footer,int section){@autoreleasepool {id page=screen;return kit::read(footer?[page tableView:screen.tableView viewForFooterInSection:section]:[page tableView:screen.tableView viewForHeaderInSection:section]).title;}}
    std::string footer(){std::string all;for(int s=0;s<static_cast<int>([(id)screen numberOfSectionsInTableView:screen.tableView]);++s)all+=heading(true,s);return all;}
    // How things stand, wherever the page says it; a failure with its card's note.
    std::string status() {
        std::string card,line,row;
        for(const auto& s:seen()){if(s.kind=="pairing")card=s.cell.text;if(s.kind=="failure")card=s.cell.title+"\n\n"+s.cell.text;if(s.kind=="status")line=s.cell.text;if(s.kind=="computer" && !s.cell.text.empty())row=s.cell.text;}
        return !card.empty()?card:!line.empty()?line:row;
    }
    Seen the(const std::string& kind){for(const auto& s:seen())if(s.kind==kind)return s;return {};}
    int listed(){int n=0;for(const auto& s:seen())n+=s.kind=="computer";return n;}
    void touch(NSIndexPath* at){if(!at){check(false,"there is that row to touch");return;}@autoreleasepool {[(id)screen tableView:screen.tableView didSelectRowAtIndexPath:at];}kit::turn();}
    UIView* part(Class kind){UIView* v=kit::find(screen.view,kind);if(!v)v=kit::find(screen.tableView.tableHeaderView,kind);return v;}
    std::string foot(){@autoreleasepool {UIButton* b=static_cast<UIButton*>(part(UIButton.class));const auto image=kit::nameOf(b.configuration.image);return kit::str(b.configuration.title)+" ("+image+")";}}
    void press(){kit::press(part(UIButton.class));}      // The button at the foot.
    void viewer(){touch(the("viewer").at);}
    bool canDisconnect(){return screen.navigationItem.rightBarButtonItem!=nil;}
    void disconnect(){if(!canDisconnect()){check(false,"there is a Disconnect to press");return;}kit::act(screen.navigationItem.rightBarButtonItem);}
    void pressCatch(){press();}
    void stop(){press();}
    void pull(){kit::press(screen.tableView.refreshControl);}
    void choose(int mode){UISegmentedControl* s=static_cast<UISegmentedControl*>(part(UISegmentedControl.class));s.selectedSegmentIndex=mode;kit::press(s);}
    int mode(){return static_cast<int>(static_cast<UISegmentedControl*>(part(UISegmentedControl.class)).selectedSegmentIndex);}
    std::string row(){return the("computer").cell.title;}
    void tap(){touch(the("computer").at);}
    bool desktop(){@autoreleasepool {return [pages.topViewController isKindOfClass:FHDesktopController.class];}}
    bool alone(){@autoreleasepool {return pages.topViewController==screen;}}
    void notSearched(NSNumber* code){@autoreleasepool {[(id)screen netServiceBrowser:kit::network().browser didNotSearch:@{NSNetServicesErrorCode:code}];}kit::turn();}
    // Bonjour finds a computer, or it goes.
    NSNetService* found(const std::string& name,const std::string& identity,const std::string& peer,const std::vector<std::string>& at) {
        NSNetService* s=kit::service(name,identity,peer,at);id browser=kit::network().browser;
        @autoreleasepool {[(id)screen netServiceBrowser:browser didFindService:s moreComing:NO];if(kit::resolving(s))[(id)screen netServiceDidResolveAddress:s];}
        kit::turn();return s;
    }
    void lost(NSNetService* s){@autoreleasepool {[(id)screen netServiceBrowser:kit::network().browser didRemoveService:s moreComing:NO];}kit::turn();}
};
bool has(const std::string& text,const std::string& part){return text.find(part)!=std::string::npos;}
std::string got(Phone& p){return " (got \""+p.status()+"\")";}
const std::string PairThere="Open KDE Connect and pair this computer there first.";
std::string kept(){return kit::str([NSUserDefaults.standardUserDefaults stringForKey:@"computer.last.id"] ?: @"");}
}
int main() {
    std::signal(SIGPIPE,SIG_IGN);
    const std::string deskId(32,'a'),otherId(32,'b'),phoneId(32,'c');
    const Device phone=device(phoneId),desk=device(deskId),impostor=device(deskId),other=device(otherId);
    auto& keys=kit::keychain();const auto& net=kit::network();
    const auto pair=[&]{keys={};keys.certificate=phone.der;keys.key=phone.raw;keys.peerId=deskId;keys.peerCertificate=desk.der;};
    const auto remember=[&]{[NSUserDefaults.standardUserDefaults setObject:kit::ns(deskId) forKey:@"computer.last.id"];[NSUserDefaults.standardUserDefaults setObject:@"Studio" forKey:@"computer.last.name"];};
    const std::vector<std::string> nowhere=[]{ // An address where nothing answers any more.
        Computer gone(device(std::string(32,'d')));const auto a=gone.address;gone.off();return std::vector<std::string>{a};}();
    pair();remember();
    // What the app finds in Documents, and its log.
    char folder[]="/tmp/fh-glue-XXXXXX";if(!mkdtemp(folder))return 2;setenv("FH_DOCUMENTS",folder,1);
    const std::string logFile=std::string(folder)+"/log.txt",settingsFile=std::string(folder)+"/"+CatchSettingsName;SessionLog::shared().open(logFile);
    const auto logged=[&]{std::ifstream f(logFile);return std::string(std::istreambuf_iterator<char>(f),{});};
    const auto over=[](Phone& p){return until([&]{return !has(p.status(),"Connecting") && !has(p.status(),"Looking");},12);};
    {   // Each order is obeyed: found, linked; a Catch that waited is done, once.
        Computer computer(desk);Phone p;
        check(p.status()=="Looking for Studio…" && net.searching,"the screen opens: the last computer is looked for, and the status says so"+got(p));
        p.pressCatch();check(p.status()=="Looking for Studio…","Catch with no link: answered on the screen"+got(p));
        p.found("a",deskId,"Studio",{computer.address});
        check(until([&]{return computer.links==1;}),"it is found: linked without a tap"+got(p));
        check(until([&]{return computer.desktops>0;}),"the Catch that waited for it is done: the computer is asked for its desktop");
        settle();check(computer.desktops==1,"   once");
        check(has(p.footer(),"Disconnect before changing the viewer.") && !p.the("viewer").cell.more,"a link lives: the page says that the viewer waits for Disconnect");const std::string stands=p.status();
        p.viewer();check(viewerMenus==0 && p.status()==stands,"   the Viewer row touched: its menu stays shut, and how things stand is still said"+got(p));
        check(p.canDisconnect(),"   Disconnect is offered");p.disconnect();check(until([&]{return !computer.linked;}) && p.status()=="Disconnected" && !p.canDisconnect() && p.footer().empty(),"Disconnect: the computer sees the link end, and nothing is left to disconnect"+got(p));
        p.viewer();check(viewerMenus==1,"no link: the Viewer menu opens");
        viewerName="Cardboard v1";viewerTold();check(p.the("viewer").cell.text=="Cardboard v1","   another viewer is chosen: its row names it");viewerName="Viewer";p.touch(p.the("codec").at);check(codecMenus==1 && p.the("codec").cell.text=="Automatic","the Codec row names the codec in use and opens its choice");
    }
    {   // What the clock says is told whatever is on top.
        Phone p;p.cover();kit::sleep(12);
        check(has(p.status(),"Studio was not found."),"ten seconds pass under another page: \"was not found\" is what stands"+got(p));
        Computer computer(desk);p.found("a",deskId,"Studio",{computer.address});settle();
        check(computer.links==0 && p.listed()==1,"found under another page: in the list, no link begins there");
        const int before=net.searches;p.uncover();
        check(net.searches>before,"the page closes: searched again");
        p.found("a",deskId,"Studio",{computer.address});check(until([&]{return computer.links==1;}),"   and linked"+got(p));
    }
    {   // Nothing is searched for while the person is elsewhere.
        Phone p;p.cover();const int before=net.searches;p.leave();p.comeBack();
        check(net.searches==before,"back in the app with another page on top: no search begins there");
        p.uncover();check(net.searches>before,"   it begins when that page closes");
    }
    {   // Settled point 1: KDE Connect's identity is read again.
        keys.identity=errSecItemNotFound;Computer computer(desk);Phone p;
        check(has(p.status(),PairThere),"no KDE Connect identity on the phone: told to pair there"+got(p));
        const int reads=keys.reads;p.pressCatch();check(keys.reads==reads+1 && has(p.status(),PairThere),"Catch, still none: read once more, the same sentence"+got(p));
        p.leave();pair();p.comeBack();
        check(p.status()=="Looking for Studio…","the person paired in KDE Connect and comes back: looked for"+got(p));
        p.found("a",deskId,"Studio",{computer.address});check(until([&]{return computer.links==1;}),"   and linked, without the screen being closed"+got(p));
    }
    {
        Phone p;p.leave();keys.identity=errSecItemNotFound;p.comeBack();
        check(has(p.status(),PairThere),"KDE Connect's identity went while the app was left, a search had run: back, it is said"+got(p));pair();
    }
    {
        keys.identity=-25308;Computer computer(desk);Phone p;
        check(!has(p.status(),"Looking") && !has(p.status(),PairThere),"the keychain does not answer when the screen opens: said, and not as a pairing that is missing"+got(p));
        pair();p.cover();p.uncover();p.found("a",deskId,"Studio",{computer.address});
        check(until([&]{return computer.links==1;}),"it answers when the screen comes into view again: linked"+got(p));
    }
    {
        keys.identity=errSecItemNotFound;Computer computer(desk);Phone p;pair();p.pressCatch();p.found("a",deskId,"Studio",{computer.address});
        check(until([&]{return computer.desktops==1;}),"no identity at the start, there at the next Catch: linked, and that Catch is done"+got(p));
    }
    {   // Which keychain answer is which: only "no such item" is a pairing that is gone.
        Computer computer(desk);Phone p;keys.pin=-25308;p.found("a",deskId,"Studio",{computer.address});settle();
        check(kept()==deskId && !has(p.status(),PairThere) && computer.links==0,"the pairing cannot be read: said, the computer is not forgotten"+got(p));
        keys.pin=errSecSuccess;p.pressCatch();check(until([&]{return computer.desktops==1;}),"   it answers again: Catch links and catches"+got(p));
    }
    {
        Computer computer(desk);Phone p;keys.pin=errSecItemNotFound;p.found("a",deskId,"Studio",{computer.address});settle();
        check(kept().empty() && has(p.status(),PairThere),"the pairing is gone from the phone: told to pair, forgotten"+got(p));pair();remember();
        Phone again;again.found("a",deskId,"Studio",{computer.address});until([&]{return computer.linked.load();});computer.unpair();
        check(until([&]{return kept().empty();}) && has(again.status(),PairThere),"the computer asks to pair: the same"+got(again));remember();
    }
    {   // Settled points 5 and 7: each failure in its own words, which stay; the Viewer menu opens after it.
        const auto reason=[&](Phone& p){const auto s=p.status();const auto at=s.find("\n\n");return has(s,"[") || has(s,"Pairing failed") || (at!=std::string::npos && s.substr(at+2)!="The log is in the Files app, in the Flat Headset folder.");};
        Phone p;p.found("a",deskId,"Studio",nowhere);until([&]{return !has(p.status(),"Connecting") && !has(p.status(),"Looking");});
        check(has(p.status(),"did not answer") && !reason(p),"nothing answers at its address: that is what is said, with no reason in the program's words"+got(p));
        const std::string said=p.status();p.found("b",otherId,"Laptop",nowhere);check(p.status()==said,"another computer is found: the sentence stays"+got(p));
        const int menus=viewerMenus;p.viewer();check(viewerMenus==menus+1,"after a link that failed the Viewer menu opens"+got(p));
        Computer wrong(impostor);Phone q;q.found("a",deskId,"Studio",{wrong.address});until([&]{return !has(q.status(),"Connecting") && !has(q.status(),"Looking");});
        check(has(q.status(),"another identity") && !reason(q) && kept()==deskId,"another device answers under its name: said so, not forgotten"+got(q));
        Computer computer(desk);Phone s;s.found("a",deskId,"Studio",{computer.address});until([&]{return has(s.status(),"Paired");});computer.drop();
        until([&]{return !has(s.status(),"Paired");});check(has(s.status(),"The link to Studio ended.") && !has(s.status(),"desktop") && !reason(s),"a link that lived is cut, no desktop asked for: told as the link's end"+got(s));
        setupFails=true;Phone z;z.found("a",deskId,"Studio",{computer.address});until([&]{return !has(z.status(),"Connecting") && !has(z.status(),"Looking");});setupFails=false;
        check(has(logged(),"Socket setup failed") && has(z.status(),"The computer did not answer.") && !has(z.status(),"ended") && !has(z.status(),"desktop") && !reason(z),"a failure of no kind before the computer proved itself (the socket cannot be set up): no link was there to end"+got(z));
        Phone v;viewerRefusal="This viewer cannot be used.";v.found("a",deskId,"Studio",{computer.address});check(v.the("failure").cell.title=="This viewer cannot be used.","the viewer is refused: its own sentence"+got(v));viewerRefusal.clear();
        Phone n;n.notSearched(@(-72008));check(has(n.status(),"could not start.") && !has(n.status(),"access") && !reason(n),"the search does not start: only that is said"+got(n));
        Phone d;d.notSearched(@(-65570));check(has(d.status(),"local network access") && !reason(d),"   iOS's policy denied it: its access in Settings is what is said"+got(d));
        Phone k;k.found("a",deskId,"Studio",{computer.address});until([&]{return has(k.status(),"Paired");});keys.pin=-25308;
        until([&]{return !has(k.status(),"Paired");});check(has(k.status(),"keychain does not let") && has(k.status(),"Press Catch") && !reason(k) && kept()==deskId,"the pairing cannot be read while the link lives: said as that"+got(k));pair();
    }
    {   // Settled point 6: a newer address is told, and nobody who announces its identity hides the paired computer.
        Phone p;p.found("a",deskId,"Studio",nowhere);until([&]{return !has(p.status(),"Connecting") && !has(p.status(),"Looking");});
        Computer computer(desk);p.found("a",deskId,"Studio",{computer.address});
        check(until([&]{return computer.links==1;}),"its link failed and it announces itself at another address: linked by itself"+got(p));
        for(const bool first:{true,false}) {
            Computer paired(desk),stranger(impostor);Phone q;q.pressCatch();
            q.found(first?"a":"b",deskId,"Studio",{first?paired.address:stranger.address});q.found(first?"b":"a",deskId,"Studio",{first?stranger.address:paired.address});
            check(until([&]{return paired.desktops==1;}) && q.listed()==1,std::string("a second device announces the same identity, ")+(first?"after":"before")+" the paired computer: the paired one is linked and its desktop asked for"+got(q));
        }
        // Both seen before the link begins.
        Computer paired(desk),stranger(impostor);Phone r;r.cover();r.found("a",deskId,"Studio",{paired.address});r.found("b",deskId,"Studio",{stranger.address});r.uncover();
        check(until([&]{return paired.links==1;}),"   both seen under another page: the paired one is linked when it closes"+got(r));
    }
    {   // The Home button, and a computer that goes.
        Computer computer(desk);Phone p;p.found("a",deskId,"Studio",{computer.address});until([&]{return computer.linked.load();});
        p.leave();check(until([&]{return !computer.linked;}),"the app is left: the computer sees the link end");
        p.comeBack();p.found("a",deskId,"Studio",{computer.address});check(until([&]{return computer.links==2;}),"   back: linked again"+got(p));
        p.disconnect();NSNetService* s=p.found("b",otherId,"Laptop",nowhere);check(p.listed()==1,"another computer is listed");p.lost(s);check(p.listed()==0,"   it goes: the list has it no more");
        Phone c;c.found("a",deskId,"Studio",{computer.address});until([&]{return computer.links==3 && computer.linked;});c.close();check(until([&]{return !computer.linked;}),"the screen closes: its link ends");
    }
    {   // Continuation 19, part B, point 1: the name is the proved peer's.
        for(const bool last:{true,false}) {
            Computer paired(desk),stranger(impostor);paired.name="Workshop";Phone r;r.cover();
            if(last)r.found("a",deskId,"Studio",{paired.address});
            r.found("b",deskId,"Evil",{stranger.address});
            if(!last)r.found("a",deskId,"Studio",{paired.address});
            check(r.row()=="Studio",std::string("a second device announces the paired identity as \"Evil\", ")+(last?"last":"first")+": the row has the proved name (got \""+r.row()+"\")");
            r.uncover();until([&]{return has(r.status(),"Paired");});
            check(r.row()=="Workshop","   linked: the row has the name the computer gave itself (got \""+r.row()+"\")");
            Phone again;check(again.status()=="Looking for Workshop…","   and so has the next start"+got(again));remember();
        }
        Computer stranger(impostor);Phone q;q.found("b",deskId,"Studio",{stranger.address});over(q);const std::string said=q.status();const int before=stranger.took;
        for(int i=0;i<5;++i){q.found("b",deskId,"Studio",{stranger.address});settle();}
        check(stranger.took==before && q.status()==said && has(said,"another identity"),"a stranger alone announces itself five times more: no link by itself, the sentence stands (got "+std::to_string(stranger.took-before)+")"+got(q));
        Computer paired(desk);q.found("a",deskId,"Studio",{paired.address});check(until([&]{return paired.links==1;}) && stranger.took==before,"   the paired computer announces itself: linked by itself, the stranger not asked"+got(q));
    }
    {   // Point 2: something took the connection and did not finish the link.
        for(const auto manners:{Manners::NotTls,Manners::Silent}) {
            Computer odd(desk,manners);Phone p;p.found("a",deskId,"Studio",{odd.address});over(p);
            check(odd.took>0 && has(p.status(),"took the connection but did not complete the link") && !has(p.status(),"Check that it is on"),std::string("it takes the connection and ")+(manners==Manners::Silent?"stays silent":"sends what is not the protocol")+": not \"did not answer\""+got(p));
        }
        keys.identities=2;Phone two;check(has(two.status(),"more than one KDE Connect identity") && !has(two.status(),"Catch"),"two identities in the keychain: said as that, no cure named"+got(two));
        two.pressCatch();check(has(two.status(),"more than one KDE Connect identity"),"   Catch: the same"+got(two));keys.identities=1;
        for(const bool group:{true,false}) {
            (group?keys.group:keys.identity)=-34018;Phone k;check(has(k.status(),"could not read KDE Connect") && !has(k.status(),"Catch"),std::string("the keychain refuses ")+(group?"the shared group":"the identity")+": said, no cure named"+got(k));pair();
        }
    }
    {   // Point 3: the reason of a refused Catch stays.
        {std::ofstream f(settingsFile);f<<"{ not json";}
        Computer computer(desk);Phone p;p.pressCatch();p.found("a",deskId,"Studio",{computer.address});until([&]{return computer.linked.load();});settle();
        check(computer.links==1 && has(p.status(),"Catch did not start") && computer.desktops==0,"a waiting Catch, the settings file is faulty: linked, and the reason stays"+got(p));
        check(has(logged(),"Catch refused: the hidden Catch settings are faulty: "),"   it is in the log too");
        unlink(settingsFile.c_str());p.pressCatch();check(until([&]{return computer.desktops==1 && !has(p.status(),"did not start");}),"   the file is gone: the next Catch asks for the desktop"+got(p));
        p.stop();until([&]{return has(p.foot(),"Catch");});viewerRefusal="This viewer cannot be used.";p.pressCatch();settle();check(p.the("failure").cell.title=="This viewer cannot be used." && computer.desktops==1,"the viewer is refused at Catch: its sentence, nothing asked"+got(p));viewerRefusal.clear();
    }
    {   // Point 4: the reason in the program's words is in the log, and nowhere else.
        Phone p;p.found("a",deskId,"Studio",nowhere);over(p);check(has(logged(),"the link to the computer failed: No address of the computer answered"),"a link that failed: its reason is logged");
        keys.pin=-34018;Phone q;q.found("a",deskId,"Studio",nowhere);check(has(logged(),"the link cannot begin: KDE Connect's pairing cannot be read: keychain -34018"),"a link that cannot begin: its reason is logged");pair();
    }
    {   // Point 5: what is listed, and when the pairing is read.
        Phone p;p.found("a",phoneId,"Myself",nowhere);kit::network().protocol="7";p.found("b",otherId,"Old",nowhere);kit::network().protocol="8";check(p.listed()==0,"the phone's own announcement and another version of the protocol: not listed");
        p.found("c",otherId,"Laptop",nowhere);check(p.listed()==1,"   a computer: listed");
        Computer computer(desk);Phone changed;keys.next=other.der;keys.nextAt=keys.pinReads+2;changed.found("a",deskId,"Studio",{computer.address});over(changed);
        check(has(changed.status(),"pairing in KDE Connect changed") && computer.took==0,"the pairing changes as the link begins: read before anything is sent to the computer"+got(changed));pair();
    }
    {   // The desktop: its page, its end, the app left with it.
        Computer computer(desk);computer.grants=true;desktopPage={};Phone p;p.pressCatch();p.found("a",deskId,"Studio",{computer.address});
        check(until([&]{return p.desktop();}) && desktopPage.opened==1 && !desktopPage.ended,"the computer gives the desktop: its page opens");
        p.stop();check(until([&]{return desktopPage.ended;}) && !desktopPage.failed && has(desktopPage.says,"Desktop session stopped.") && computer.stops>0,"Stop: the computer is told, the page says it (got \""+desktopPage.says+"\")");
        p.uncover();check(p.alone() && has(p.status(),"Desktop session stopped."),"   back in the list: the same sentence"+got(p));
        const int before=computer.stops;desktopPage={};p.pressCatch();until([&]{return p.desktop();});@autoreleasepool {[p.screen viewWillDisappear:NO];}
        p.leave();check(desktopPage.left==1 && p.alone(),"the app is left with a desktop: its page is told and goes");
        check(until([&]{return computer.stops>before && !computer.linked;}),"   the computer is told that it ends, then the link closes");
        check(until([&]{return p.status()=="Disconnected";}) && has(logged(),"the desktop session stopped and the computer was told"),"   and the screen knows"+got(p));
        p.uncover();p.comeBack();check(p.status()=="Looking for Studio…","   back in the app: looked for"+got(p));
        p.found("a",deskId,"Studio",{computer.address});p.pressCatch();until([&]{return p.desktop();});stopThrows=true;p.leave();
        check(until([&]{return p.status()=="Disconnected";}) && until([&]{return !computer.linked;}),"left, and the computer could not be told: the link is over, not a failure"+got(p));stopThrows=false;
    }
    {   // A desktop that fails, by its kind.
        Computer computer(desk);computer.grants=true;Phone p;p.pressCatch();p.found("a",deskId,"Studio",{computer.address});until([&]{return p.desktop();});kit::question().clear();
        fails(RdpSession::Failure::Codec);
        check(until([&]{return desktopPage.ended && has(desktopPage.says,"no HEVC decoder");}) && kit::question().empty(),"HEVC cannot be used: the page says why, nothing is asked over it (got \""+desktopPage.says+"\")");
        p.uncover();check(has(kit::question(),"no HEVC decoder"),"   back in the list: H.264 is offered with the reason (got \""+kit::question()+"\")");
        kit::question().clear();p.pressCatch();until([&]{return p.desktop();});@autoreleasepool {[p.screen presentViewController:[UIViewController new] animated:NO completion:nil];}UIViewController* sheet=p.screen.presentedViewController;
        fails(RdpSession::Failure::Codec);until([&]{return desktopPage.ended;});p.uncover();check(p.screen.presentedViewController==sheet && kit::question().empty(),"back in the list with a sheet open: the sheet stays, the question is not put over it");
        @autoreleasepool {[p.screen dismissViewControllerAnimated:NO completion:nil];}p.uncover();check(has(kit::question(),"no HEVC decoder"),"   the sheet is closed: H.264 is offered then");
        p.pressCatch();until([&]{return p.desktop();});fails(RdpSession::Failure::Unreachable);
        check(until([&]{return desktopPage.ended && has(desktopPage.says,"could not open the connection") && has(desktopPage.says,"[ERRCONNECT_TEST]") && desktopPage.failed;}),"the desktop's service cannot be reached: its own sentence, with the name of the error (got \""+desktopPage.says+"\")");
        p.uncover();p.pressCatch();until([&]{return p.desktop() && !desktopPage.ended;});computer.drop();
        check(until([&]{return desktopPage.ended;}) && desktopPage.failed && has(desktopPage.says,"The desktop connection failed.") && p.the("failure").cell.title==desktopPage.says.substr(0,p.the("failure").cell.title.size()) && has(p.status(),"The desktop connection failed."),"the link is cut under a desktop: the desktop's failure, on the page and in the list (got \""+desktopPage.says+"\")");
    }
    {   // His first thing to try, as it is worded (row 762i, continuation 20): the app from its icon opens Flat Headset; the switch; Catch at once.
        Computer computer(desk);computer.grants=true;desktopPage={};Phone p(LaunchTarget::None);const bool flat=!p.screen.tracked;p.choose(1);p.shown();
        check(flat && p.screen.tracked && kit::str(p.screen.title)=="iStereoVR","his first: iStereoVR tapped in the switch at the top: the iStereoVR page opens");
        p.pressCatch();const bool asked=!p.desktop();p.found("a",deskId,"Studio",{computer.address});
        check(until([&]{return p.desktop();}) && asked && computer.desktops==1,"his first: Catch pressed at once: the desktop appears by itself once the computer is found"+got(p));
    }
    {   // The look's Computers page: the switch at its top, in Flat Headset and back.
        remember();Computer computer(desk);Phone p(LaunchTarget::None);
        check(!p.screen.tracked && p.mode()==0 && kit::str(p.screen.title)=="Flat Headset" && p.the("mode").cell.text=="Fixed stereo screen" && has(logged(),"opened the Computers screen"),"the app is opened from its icon: the Computers page of Flat Headset, and its card says what that is");
        check(p.foot()=="Catch (play.fill)" && p.heading(false,1)=="Computers" && p.heading(false,2)=="Setup","   Catch with the play mark; the headings");
        p.found("a",deskId,"Studio",{computer.address});until([&]{return computer.linked.load();});
        check(until([&]{return p.the("computer").cell.check && p.status()=="Paired. Tap Catch to request the desktop.";}) && p.the("computer").cell.image=="checkmark.circle.fill","   linked: its row is marked, and says what to do"+got(p));
        FHComputersController* first=p.screen;p.choose(1);
        check(until([&]{return !computer.linked;}) && !first.navigationItem.rightBarButtonItem,"iStereoVR is chosen: the first page's link ends with the choice, whoever still holds that page");first=nil;
        p.shown();check(p.screen.tracked && p.mode()==1 && kit::str(p.screen.title)=="iStereoVR" && p.the("mode").cell.text=="Head-tracked VR" && p.foot()=="Catch (OrbitMark)" && p.pages.viewControllers.count==1,"iStereoVR is chosen: its page in the other's place, Catch with the orbit mark");
        p.found("a",deskId,"Studio",{computer.address});check(until([&]{return computer.links==2;}),"   and this one links again"+got(p));
        FHComputersController* same=p.screen;p.choose(1);@autoreleasepool {[p.pages showTarget:LaunchTarget::IStereoVR];}check(p.pages.viewControllers.firstObject==same && computer.linked,"the mode it is in, chosen again or asked for from the Home Screen: nothing changes");
        @autoreleasepool {[p.pages showTarget:LaunchTarget::None];}check(p.pages.viewControllers.firstObject==same,"   nothing asked for: the same");
        @autoreleasepool {[p.screen presentViewController:[UIViewController new] animated:NO completion:nil];[p.pages presentViewController:[UIViewController new] animated:NO completion:nil];[p.pages showTarget:LaunchTarget::Computers];}p.shown();
        check(!p.screen.tracked && !p.pages.presentedViewController,"the Catch link, from iStereoVR with a sheet open: the sheet goes, Flat Headset's page opens");
        viewerName="Shinecon";@autoreleasepool {[p.pages viewerChanged];}viewerName="Viewer";
        p.cover();check([(id)p.pages navigationControllerSupportedInterfaceOrientations:p.pages]==UIInterfaceOrientationMaskLandscape && p.screen.supportedInterfaceOrientations==UIInterfaceOrientationMaskAllButUpsideDown,"the Computers page may be held upright; a page above it has its own sides");
    }
    {   // What stands where while things go on.
        Computer computer(desk);Phone p;auto s=p.the("status").cell;check(s.busy && p.canDisconnect(),"the last computer is looked for: the first line, busy, and Disconnect ends it"+got(p));
        const int before=net.searches;p.pull();check(net.searches==before+1 && p.status()=="Looking for Studio…","the list is pulled down: searched again"+got(p));
        Computer slow(desk,Manners::Silent);p.found("a",deskId,"Studio",{slow.address});s=p.the("computer").cell;check(s.busy && !s.check && s.text=="Connecting…","a link is being made: its row says so, busy"+got(p));p.disconnect();
        Phone q;q.found("b",otherId,"Laptop",nowhere);q.found("a",deskId,"Studio",{computer.address});q.pressCatch();until([&]{return computer.desktops==1;});
        check(q.foot()=="Stop (stop.fill)" && !q.the("status").at,"a desktop is asked for: the button is Stop, and no line of its own"+got(q));
        int says=0,plain=0;for(const auto& c:q.seen())if(c.kind=="computer"){says+=c.cell.busy && c.cell.bar && !c.cell.text.empty();plain+=c.cell.text.empty() && c.cell.more && !c.cell.busy;}
        check(says==1 && plain==1,"   the linked computer's row has the bar and says it; the other says nothing, and not that it must be paired");
        q.stop();check(until([&]{return q.foot()=="Catch (OrbitMark)";}),"   stopped before it came: Catch again"+got(q));
        q.pressCatch();until([&]{return computer.desktops==2;});q.disconnect();
        computer.grants=true;Phone f;f.pressCatch();f.found("a",deskId,"Studio",{computer.address});until([&]{return f.desktop();});fails(RdpSession::Failure::Unreachable);until([&]{return desktopPage.ended;});f.uncover();
        const auto card=f.the("failure").cell;check(has(card.title,"could not open the connection") && has(card.text,"ERRCONNECT_TEST") && has(card.text,"The log is in the Files app"),"a desktop failed: the card has the sentence, the error's name and where the log is");
        check(f.the("computer").cell.text=="Paired. Tap Catch to request the desktop." && f.the("computer").cell.check && f.foot()=="Catch (OrbitMark)","   the link lives: its row says that Catch asks again");
        keys.identity=errSecItemNotFound;Phone none;const auto pairing=none.the("pairing").cell;check(pairing.title=="Pairing required" && has(pairing.text,PairThere) && !none.canDisconnect() && none.listed()==0,"no pairing: its card, with what to do");pair();
        @autoreleasepool {[none.screen viewDidLayoutSubviews];}
    }
    unlink(logFile.c_str());rmdir(folder);
    std::printf("%s\n",failures?(std::to_string(failures)+" checks failed").c_str():"computers glue: all checks passed");
    return failures?1:0;
}
