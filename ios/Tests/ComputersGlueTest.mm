// SPDX-License-Identifier: GPL-3.0-or-later
// Sources/Computers.mm itself, run on Linux (row 762i, continuation 18, settled point 4): the file the phone runs, with the app's
// own pairing, session control and log, on Tests/ObjCRun's stand-in for Foundation, UIKit, the keychain and Bonjour. The
// computers are real TLS peers on this machine with certificates of their own. A row says a rule and reads what the person
// would: the status line, the list, the Viewer menu; and what the computer got. Not here: when iOS sends its events, Apple's keychain and
// Bonjour, the desktop's own page and FreeRDP.
#include "ObjCRun/Kit.h"
#import "../Sources/Computers.h"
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
#include <atomic>
#include <csignal>
#include <cstdio>
#include <functional>
#include <memory>
#include <mutex>
#include <poll.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
using namespace flatheadset;
namespace flatheadset {
// The desktop session: never granted here.
struct RdpSession::Native {};
RdpSession::RdpSession(std::unique_ptr<SessionGrant> grant,HeadsetVideo::Codec,HeadsetVideo::DecoderFactory,std::shared_ptr<PoseLink> pose):grant_(std::move(grant)),pose_(std::move(pose)){}
RdpSession::~RdpSession()=default;
void RdpSession::start(){}
void RdpSession::stop(){}
std::string RdpSession::codecFailure() const {return {};}
std::string RdpSession::failureName() const {return {};}
std::shared_ptr<pose::Sensor> makeMotionSensor(std::function<void(const pose::Reading&)>,std::uint16_t,std::string){return {};}
std::uint64_t motionClock(){return 0;}
const char* Viewer::profileId() const {return "none";} // The viewers have their own tests.
}
static int viewerMenus=0;static std::string viewerRefusal;
@implementation FHViewerSettings
+ (std::shared_ptr<const Viewer>)viewerForWindow:(UIWindow*)w {
    if(!viewerRefusal.empty())throw FHViewerRefusal(viewerRefusal);
    if(!w)throw std::runtime_error("no screen");
    auto v=std::make_shared<Viewer>();v->mode=LensMode::None;v->width=1920;v->height=1080;return v;
}
+ (FHFit)builtInFitForScreen:(UIScreen*)s {return FHFit{};}
+ (NSString*)name {return @"Viewer";}
+ (void)chooseFrom:(UIViewController*)p changed:(void (^)(void))c {++viewerMenus;}
+ (HeadsetVideo::Codec)codec {return HeadsetVideo::Codec::Automatic;}
+ (NSString*)codecName {return @"Automatic";}
+ (void)useH264 {}
+ (void)chooseCodecFrom:(UIViewController*)p changed:(void (^)(void))c {}
@end
@implementation FHDesktopController
- (instancetype)initWithFrames:(std::shared_ptr<Frames>)f decoderChoice:(std::shared_ptr<DecoderChoice>)c viewer:(std::shared_ptr<const Viewer>)v headset:(std::shared_ptr<HeadsetVideo>)h catchSettings:(const CatchSettings&)s {return self;}
- (void)showSessionStatus:(NSString*)s terminal:(BOOL)t {}
- (void)usePose:(std::shared_ptr<PoseLink>)p menuKeys:(std::shared_ptr<osd::MessageKeys>)k {}
- (void)recenterCancelled {}
- (void)showPoseState:(pose::State)s reason:(pose::Reason)r source:(uint16_t)o rate:(uint16_t)a {}
- (void)appWasLeft {}
@end
@interface UIViewController (FHGlueTest)
- (void)setNavigationController:(UINavigationController*)n;
@end
@interface NSObject (FHGlueTest)
- (NSInteger)tableView:(UITableView*)v numberOfRowsInSection:(NSInteger)s;
- (void)netServiceBrowser:(id)b didFindService:(NSNetService*)s moreComing:(BOOL)m;
- (void)netServiceBrowser:(id)b didRemoveService:(NSNetService*)s moreComing:(BOOL)m;
- (void)netServiceBrowser:(id)b didNotSearch:(NSDictionary*)e;
- (void)netServiceDidResolveAddress:(NSNetService*)s;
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
// A computer on the network with KDE Connect: it answers at ADDRESS until it is switched off.
class Computer {
public:
    explicit Computer(const Device& d):device_(d) {
        listener_=socket(AF_INET,SOCK_STREAM,0);sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        if(bind(listener_,reinterpret_cast<sockaddr*>(&a),sizeof(a))!=0 || listen(listener_,8)!=0)std::abort();
        socklen_t n=sizeof(a);getsockname(listener_,reinterpret_cast<sockaddr*>(&a),&n);
        address.assign(reinterpret_cast<const char*>(&a),sizeof(a));thread_=std::thread([this]{run();});
    }
    ~Computer(){off();}
    void off(){over_=true;if(thread_.joinable())thread_.join();if(listener_>=0){close(listener_);listener_=-1;}}
    void drop(){drop_=true;}     // The connection breaks.
    void unpair(){unpair_=true;} // It asks to pair: it no longer trusts the phone.
    std::string address;std::atomic<int> links{0},desktops{0};std::atomic<bool> linked{false}; // DESKTOPS: how often the desktop was asked for.
private:
    Device device_;int listener_=-1;std::thread thread_;std::atomic<bool> over_{false},drop_{false},unpair_{false};
    void run(){while(!over_){pollfd p{listener_,POLLIN,0};if(poll(&p,1,20)>0){const int fd=accept(listener_,nullptr,nullptr);if(fd>=0){serve(fd);close(fd);linked=false;}}}}
    void serve(int fd) {
        timeval limit{5,0};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof(limit));
        char c;std::string line;while(read(fd,&c,1)==1 && c!='\n')line+=c;
        SSL_CTX* ctx=SSL_CTX_new(TLS_method());BIO* b=BIO_new_mem_buf(device_.pem.data(),-1);X509* cert=PEM_read_bio_X509(b,nullptr,nullptr,nullptr);BIO_free(b);
        b=BIO_new_mem_buf(device_.key.data(),-1);EVP_PKEY* key=PEM_read_bio_PrivateKey(b,nullptr,nullptr,nullptr);BIO_free(b);
        SSL_CTX_use_certificate(ctx,cert);SSL_CTX_use_PrivateKey(ctx,key);SSL_CTX_set_verify(ctx,SSL_VERIFY_NONE,nullptr);
        SSL* tls=SSL_new(ctx);SSL_set_fd(tls,fd);
        const auto say=[&](const Json& v){const auto t=v.dump()+"\n";SSL_write(tls,t.data(),static_cast<int>(t.size()));};
        if(SSL_connect(tls)==1) {
            Identity me;me.id=device_.id;say(identityPacket(me));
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
                    if(v["body"]["action"]=="request")++desktops;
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
    UIWindow* window=[UIWindow new];UINavigationController* pages=[UINavigationController new];FHComputersController* screen=nil;UIViewController* page=nil;
    Phone(){kit::applicationActive(true);open();}
    ~Phone(){@autoreleasepool {close();}kit::turn();settle();}
    void open(){@autoreleasepool {screen=[[FHComputersController alloc] initTracked:YES];kit::onTop(pages,screen);kit::show(screen,window);[screen viewDidAppear:NO];}kit::turn();}
    void cover(){@autoreleasepool {[screen viewWillDisappear:NO];kit::show(screen,nil);page=[UIViewController new];kit::onTop(pages,page);}kit::turn();} // The Custom viewer's page.
    void uncover(){@autoreleasepool {[pages popToViewController:screen animated:NO];kit::show(screen,window);[screen viewDidAppear:NO];}kit::turn();}
    void leave(){kit::applicationActive(false);kit::notify(UIApplicationDidEnterBackgroundNotification);}
    void comeBack(){kit::applicationActive(true);kit::notify(UIApplicationDidBecomeActiveNotification);}
    void close(){if(!screen)return;kit::going(screen,true);[screen viewWillDisappear:NO];[screen setNavigationController:nil];screen=nil;}
    std::string status(){@autoreleasepool {return kit::str(static_cast<UILabel*>(screen.tableView.tableHeaderView).text);}}
    int listed(){@autoreleasepool {return static_cast<int>([(id)screen tableView:screen.tableView numberOfRowsInSection:0]);}}
    void press(NSUInteger button){UIBarButtonItem* b=nil;@autoreleasepool {b=screen.navigationItem.rightBarButtonItems[button];}kit::act(b);}
    void viewer(){press(0);}
    void disconnect(){press(2);}
    void pressCatch(){press(3);}
    // Bonjour finds a computer, or it goes.
    NSNetService* found(const std::string& name,const std::string& identity,const std::string& peer,const std::vector<std::string>& at) {
        NSNetService* s=kit::service(name,identity,peer,at);id browser=kit::network().browser;
        @autoreleasepool {[(id)screen netServiceBrowser:browser didFindService:s moreComing:NO];[(id)screen netServiceDidResolveAddress:s];}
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
    {   // Each order is obeyed: found, linked; a Catch that waited is done, once.
        Computer computer(desk);Phone p;
        check(p.status()=="Looking for Studio…" && net.searching,"the screen opens: the last computer is looked for, and the status says so"+got(p));
        p.pressCatch();check(p.status()=="Looking for Studio…","Catch with no link: answered on the screen"+got(p));
        p.found("a",deskId,"Studio",{computer.address});
        check(until([&]{return computer.links==1;}),"it is found: linked without a tap"+got(p));
        check(until([&]{return computer.desktops>0;}),"the Catch that waited for it is done: the computer is asked for its desktop");
        settle();check(computer.desktops==1,"   once");
        p.viewer();check(viewerMenus==0 && has(p.status(),"Disconnect before changing the viewer."),"a link lives: the Viewer menu stays shut and says why"+got(p));
        p.disconnect();check(until([&]{return !computer.linked;}) && p.status()=="Disconnected","Disconnect: the computer sees the link end");
        p.viewer();check(viewerMenus==1,"no link: the Viewer menu opens");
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
        const auto reason=[&](Phone& p){return has(p.status(),"[") || has(p.status(),"Pairing failed");};
        Phone p;p.found("a",deskId,"Studio",nowhere);until([&]{return !has(p.status(),"Connecting") && !has(p.status(),"Looking");});
        check(has(p.status(),"did not answer") && !reason(p),"nothing answers at its address: that is what is said, with no reason in the program's words"+got(p));
        const std::string said=p.status();p.found("b",otherId,"Laptop",nowhere);check(p.status()==said,"another computer is found: the sentence stays"+got(p));
        const int menus=viewerMenus;p.viewer();check(viewerMenus==menus+1,"after a link that failed the Viewer menu opens"+got(p));
        Computer wrong(impostor);Phone q;q.found("a",deskId,"Studio",{wrong.address});until([&]{return !has(q.status(),"Connecting") && !has(q.status(),"Looking");});
        check(has(q.status(),"another identity") && !reason(q) && kept()==deskId,"another device answers under its name: said so, not forgotten"+got(q));
        Computer computer(desk);Phone s;s.found("a",deskId,"Studio",{computer.address});until([&]{return has(s.status(),"Paired");});computer.drop();
        until([&]{return !has(s.status(),"Paired");});check(has(s.status(),"The desktop connection failed.") && !reason(s),"a link that lived is cut: said so"+got(s));
        Phone v;viewerRefusal="This viewer cannot be used.";v.found("a",deskId,"Studio",{computer.address});check(v.status()=="This viewer cannot be used.","the viewer is refused: its own sentence"+got(v));viewerRefusal.clear();
        Phone n;@autoreleasepool {[(id)n.screen netServiceBrowser:net.browser didNotSearch:@{NSNetServicesErrorCode:@YES}];}kit::turn();
        check(has(n.status(),"search") && !reason(n),"the search does not start: said so"+got(n));
        Phone k;k.found("a",deskId,"Studio",{computer.address});until([&]{return has(k.status(),"Paired");});keys.pin=-25308;
        until([&]{return !has(k.status(),"Paired");});check(has(k.status(),"keychain did not give") && !reason(k) && kept()==deskId,"the pairing cannot be read while the link lives: said as that"+got(k));pair();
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
    std::printf("%s\n",failures?(std::to_string(failures)+" checks failed").c_str():"computers glue: all checks passed");
    return failures?1:0;
}
