// SPDX-License-Identifier: GPL-3.0-or-later
// Bodies for the declarations of Tests/ObjCStubs that Sources/Computers.mm calls: a stand-in for Foundation, UIKit, the
// keychain and Bonjour in one Linux test. Ours, written from the call sites; not Apple's code and no claim about it.
#include "Kit.h"
#import <AVFoundation/AVFoundation.h>
#import <MediaPlayer/MediaPlayer.h>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <sys/stat.h>
#include <time.h>
extern "C" { id fh_alloc(Class) __attribute__((ns_returns_retained));void fh_dispose(void*);bool fh_responds(void*,SEL);bool fh_kind(void*,Class); }
static void *watching=nullptr,*watchedWith=nullptr;static std::string watchedPath;
@implementation NSObject
+ (instancetype)alloc {return fh_alloc(self);}
+ (instancetype)new {return [[self alloc] init];}
+ (Class)class {return self;}
- (instancetype)init {return self;}
- (id)copy {return self;}
- (id)mutableCopy {return self;}
- (BOOL)isEqual:(id)other {return self==other;}
- (BOOL)respondsToSelector:(SEL)s {return fh_responds((__bridge void*)self,s);}
- (BOOL)isKindOfClass:(Class)c {return fh_kind((__bridge void*)self,c);}
- (void)dealloc {fh_dispose((__bridge void*)self);}
// Key-value observing: of the phone's volume alone (kit::volume).
- (void)addObserver:(NSObject*)o forKeyPath:(NSString*)k options:(NSUInteger)w context:(void*)c {watching=(__bridge void*)o;watchedWith=c;watchedPath=kit::str(k);++kit::sound().listeners;}
- (void)removeObserver:(NSObject*)o forKeyPath:(NSString*)k context:(void*)c {if(watching==(__bridge void*)o && watchedWith==c){watching=nullptr;--kit::sound().listeners;}}
- (void)observeValueForKeyPath:(NSString*)k ofObject:(id)o change:(NSDictionary*)h context:(void*)c {++kit::sound().strangers;}
@end
// Strings.
@interface FHString : NSString
@end
@implementation FHString {@public std::string _s;}
- (const char*)UTF8String {return _s.c_str();}
@end
@interface NSConstantString : NSString
@end
@implementation NSConstantString {const char* _p;unsigned _n;}
- (const char*)UTF8String {return _p;}
@end
namespace kit {
std::string str(NSString* s){const char* p=s?s.UTF8String:nullptr;return p?p:"";}
NSString* ns(const std::string& s){FHString* n=[FHString new];n->_s=s;return n;}
static NSString* printed(NSString* format,va_list a) {
    std::string out;const std::string f=str(format);
    for(std::size_t i=0;i<f.size();++i) {
        if(f[i]!='%' || ++i>=f.size()){out+=f[i];continue;}
        if(f[i]=='@'){id o=va_arg(a,id);out+=o?str(o):"(null)";}
        else if(f[i]=='d')out+=std::to_string(va_arg(a,int));
        else if(f[i]=='%')out+='%';
        else {std::fprintf(stderr,"a format this test does not know: %s\n",f.c_str());std::abort();}
    }
    return ns(out);
}
}
using namespace kit;
@implementation NSString
- (NSUInteger)length {return std::strlen(self.UTF8String);} // Bytes: the texts of this test are ASCII where it matters.
- (const char*)UTF8String {return "";}
- (instancetype)initWithBytes:(const void*)b length:(NSUInteger)n encoding:(NSUInteger)e {return ns(std::string(static_cast<const char*>(b),n));}
- (instancetype)initWithData:(NSData*)d encoding:(NSUInteger)e {return ns(std::string(static_cast<const char*>(d.bytes),d.length));}
- (BOOL)isEqualToString:(NSString*)o {return o && str(self)==str(o);}
- (BOOL)isEqual:(id)o {return [self isEqualToString:o];}
- (NSRange)rangeOfCharacterFromSet:(NSCharacterSet*)s {
    const std::string v=str(self);for(std::size_t i=0;i<v.size();++i)if(static_cast<unsigned char>(v[i])<32 || v[i]==127)return {i,1};
    return {NSNotFound,0};
}
+ (instancetype)stringWithFormat:(NSString*)f, ... {va_list a;va_start(a,f);NSString* s=printed(f,a);va_end(a);return s;}
+ (instancetype)stringWithUTF8String:(const char*)s {return ns(s);}
- (NSString*)stringByAppendingPathComponent:(NSString*)c {return ns(str(self)+"/"+str(c));}
@end
@implementation NSCharacterSet
+ (NSCharacterSet*)controlCharacterSet {return [NSCharacterSet new];}
@end
// Data, numbers, lists.
@interface NSData () {@public std::string _d;}
@end
@implementation NSData
+ (instancetype)data {return [NSData new];}
+ (instancetype)dataWithBytes:(const void*)b length:(NSUInteger)n {NSData* d=[NSData new];d->_d.assign(static_cast<const char*>(b),n);return d;}
+ (instancetype)dataWithContentsOfFile:(NSString*)path {
    std::ifstream f(str(path),std::ios::binary);if(!f)return nil;std::stringstream s;s<<f.rdbuf();const std::string v=s.str();return [NSData dataWithBytes:v.data() length:v.size()];
}
+ (instancetype)dataWithContentsOfFile:(NSString*)p options:(NSUInteger)o error:(NSError**)e {NSData* d=[self dataWithContentsOfFile:p];if(!d && e)*e=[NSError new];return d;}
- (BOOL)writeToFile:(NSString*)p options:(NSUInteger)o error:(NSError**)e {std::ofstream f(str(p),std::ios::binary);f<<_d;f.close();if(!f && e)*e=[NSError new];return static_cast<bool>(f);}
- (NSUInteger)length {return _d.size();}
- (const void*)bytes {return _d.data();}
@end
@interface NSNumber () {@public double _v;}
@end
@implementation NSNumber
+ (instancetype)numberWithBool:(BOOL)v {NSNumber* n=[NSNumber new];n->_v=v;return n;}
+ (NSNumber*)numberWithInt:(int)v {NSNumber* n=[NSNumber new];n->_v=v;return n;}
+ (NSNumber*)numberWithLongLong:(long long)v {NSNumber* n=[NSNumber new];n->_v=static_cast<double>(v);return n;}
+ (NSNumber*)numberWithUnsignedLong:(unsigned long)v {return [self numberWithLongLong:static_cast<long long>(v)];}
- (unsigned long long)unsignedLongLongValue {return static_cast<unsigned long long>(_v);}
- (const char*)UTF8String {thread_local std::string t;t=std::to_string(static_cast<long long>(_v));return t.c_str();}
- (double)doubleValue {return _v;}
- (int)intValue {return static_cast<int>(_v);}
- (unsigned long)unsignedLongValue {return static_cast<unsigned long>(_v);}
- (NSUInteger)unsignedIntegerValue {return static_cast<NSUInteger>(_v);}
@end
@interface NSArray () {@public std::vector<id> _all;}
@end
@implementation NSArray
+ (instancetype)array {return [self new];}
+ (instancetype)arrayWithObjects:(const id[])o count:(NSUInteger)n {NSArray* a=[self new];for(NSUInteger i=0;i<n;++i)a->_all.push_back(o[i]);return a;}
- (NSUInteger)count {return _all.size();}
- (NSString*)componentsJoinedByString:(NSString*)s {std::string all;for(id x:_all)all+=(all.empty()?"":str(s))+str(x);return ns(all);}
- (id)firstObject {return _all.empty()?nil:_all.front();}
- (id)lastObject {return _all.empty()?nil:_all.back();}
- (id)objectAtIndexedSubscript:(NSUInteger)i {if(i>=_all.size()){std::fprintf(stderr,"beyond the list's end\n");std::abort();}return _all[i];}
- (BOOL)containsObject:(id)o {for(id x:_all)if([x isEqual:o])return YES;return NO;}
- (id)copy {NSArray* a=[NSArray new];a->_all=_all;return a;}
struct NSFastEnumerationState { unsigned long state;id __unsafe_unretained* itemsPtr;unsigned long* mutationsPtr;unsigned long extra[5]; };
- (NSUInteger)countByEnumeratingWithState:(NSFastEnumerationState*)s objects:(id __unsafe_unretained*)o count:(NSUInteger)n {
    static unsigned long never=0;NSUInteger k=0;
    for(;k<n && s->state<_all.size();++k,++s->state)o[k]=_all[s->state];
    s->itemsPtr=o;s->mutationsPtr=&never;return k;
}
@end
@interface NSIndexSet () {@public std::vector<NSUInteger> _at;}
@end
@implementation NSIndexSet
@end
@implementation NSMutableArray
- (void)addObject:(id)o {_all.push_back(o);}
- (void)removeObject:(id)o {std::vector<id> left;for(id x:_all)if(![x isEqual:o])left.push_back(x);_all=left;}
- (void)removeAllObjects {_all.clear();}
- (NSArray*)objectsAtIndexes:(NSIndexSet*)i {NSArray* a=[NSArray new];for(NSUInteger k:i->_at)a->_all.push_back(_all[k]);return a;}
- (void)replaceObjectAtIndex:(NSUInteger)i withObject:(id)o {_all.at(i)=o;}
- (void)removeObjectsAtIndexes:(NSIndexSet*)i {for(auto k=i->_at.rbegin();k!=i->_at.rend();++k)_all.erase(_all.begin()+static_cast<long>(*k));}
- (NSIndexSet*)indexesOfObjectsPassingTest:(BOOL (^)(id,NSUInteger,BOOL*))t {
    NSIndexSet* s=[NSIndexSet new];BOOL stop=NO;for(NSUInteger i=0;i<_all.size() && !stop;++i)if(t(_all[i],i,&stop))s->_at.push_back(i);return s;
}
@end
@interface NSDictionary () {@public std::vector<std::pair<id,id>> _p;}
@end
@implementation NSDictionary
+ (instancetype)dictionaryWithObjects:(const id[])o forKeys:(const id[])k count:(NSUInteger)n {NSDictionary* d=[self new];for(NSUInteger i=0;i<n;++i)d->_p.push_back({k[i],o[i]});return d;}
- (id)objectForKeyedSubscript:(id)k {for(auto i=_p.rbegin();i!=_p.rend();++i)if([i->first isEqual:k])return i->second;return nil;}
- (id)mutableCopy {NSMutableDictionary* d=[NSMutableDictionary new];d->_p=_p;return d;}
@end
@implementation NSMutableDictionary
- (void)addEntriesFromDictionary:(NSDictionary*)o {for(auto& p:o->_p)_p.push_back(p);}
@end
@interface NSIndexPath () {@public NSInteger _row,_section;}
@end
@implementation NSIndexPath
- (NSInteger)row {return _row;}
- (NSInteger)section {return _section;}
@end
// The clock, the queues.
static double ahead=0;
static double real(){timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return static_cast<double>(t.tv_sec)+static_cast<double>(t.tv_nsec)/1e9;}
static double clockNow(){static const double start=real();static std::mutex m;std::lock_guard<std::mutex> l(m);return 1000+(real()-start)+ahead;}
// Every steady clock of the program is this one, so that ten seconds pass when the test says so.
std::chrono::steady_clock::time_point std::chrono::steady_clock::now() noexcept {return time_point(duration(static_cast<long long>(clockNow()*1e9)));}
@implementation FHTestQueue
@end
static std::mutex queues;static std::deque<void (^)(void)> mainBlocks,otherBlocks;static std::multimap<double,void (^)(void)> timers;
static FHTestQueue *mainQueue,*otherQueue;
dispatch_queue_t dispatch_get_main_queue(){static std::once_flag f;std::call_once(f,[]{mainQueue=[FHTestQueue new];});return mainQueue;}
dispatch_queue_t dispatch_get_global_queue(long,unsigned long){static std::once_flag f;std::call_once(f,[]{otherQueue=[FHTestQueue new];});return otherQueue;}
void dispatch_async(dispatch_queue_t q,void (^b)(void)){void (^kept)(void)=b;dispatch_queue_t main=dispatch_get_main_queue();std::lock_guard<std::mutex> l(queues);(q==main?mainBlocks:otherBlocks).push_back(kept);}
uint64_t dispatch_time(uint64_t,int64_t d){return static_cast<uint64_t>(d);}
void dispatch_after(uint64_t d,dispatch_queue_t,void (^b)(void)){void (^kept)(void)=b;const double at=clockNow()+static_cast<double>(d)/1e9;std::lock_guard<std::mutex> l(queues);timers.insert({at,kept});}
namespace kit {
double now(){return clockNow();}
static bool one() {
    void (^b)(void)=nil;
    {
        std::lock_guard<std::mutex> l(queues);
        if(!otherBlocks.empty()){b=otherBlocks.front();otherBlocks.pop_front();}
        else if(!mainBlocks.empty()){b=mainBlocks.front();mainBlocks.pop_front();}
        else if(!timers.empty() && timers.begin()->first<=clockNow()){b=timers.begin()->second;timers.erase(timers.begin());}
    }
    if(!b)return false;
    @autoreleasepool {b();}
    return true;
}
void turn(){while(one()){}}
void sleep(double seconds) {
    const double end=clockNow()+seconds;
    for(;;) {
        turn();double next=end;
        {std::lock_guard<std::mutex> l(queues);if(!timers.empty())next=std::min(next,timers.begin()->first);}
        const double left=next-clockNow();if(left>0)ahead+=left;
        turn();if(clockNow()>=end)return;
    }
}
}
// iOS: notifications, settings, the bundle, files.
struct Observer { __weak id who;SEL what;std::string name; };
static std::vector<Observer> observers;
@implementation NSNotificationCenter
+ (instancetype)defaultCenter {static NSNotificationCenter* c=[NSNotificationCenter new];return c;}
- (void)addObserver:(id)o selector:(SEL)s name:(NSString*)n object:(id)x {observers.push_back({o,s,str(n)});}
- (void)removeObserver:(id)o {}
- (void)postNotificationName:(NSString*)n object:(id)x {kit::notify(n);}
@end
extern "C" void objc_msgSend(void);
static void send(id to,SEL s,id with){if(to)reinterpret_cast<void (*)(id,SEL,id)>(objc_msgSend)(to,s,with);}
NSString* UIApplicationDidEnterBackgroundNotification=@"background";
NSString* UIApplicationDidBecomeActiveNotification=@"active";
NSString* UIApplicationWillResignActiveNotification=@"resigns";
@interface NSNotification () {@public NSDictionary* _info;}
@end
@implementation NSNotification
- (NSDictionary*)userInfo {return _info;}
@end
NSString* const NSNetServicesErrorCode=@"NSNetServicesErrorCode";
@implementation NSUserDefaults {std::map<std::string,std::string> _all;}
+ (NSUserDefaults*)standardUserDefaults {static NSUserDefaults* d=[NSUserDefaults new];return d;}
- (NSString*)stringForKey:(NSString*)k {const auto i=_all.find(str(k));return i==_all.end()?nil:ns(i->second);}
- (void)setObject:(id)v forKey:(NSString*)k {_all[str(k)]=str(v);}
- (id)objectForKey:(NSString*)k {return [self stringForKey:k];}
- (void)setInteger:(NSInteger)v forKey:(NSString*)k {_all[str(k)]=std::to_string(v);}
- (NSInteger)integerForKey:(NSString*)k {return std::atoi(_all[str(k)].c_str());}
- (void)setBool:(BOOL)v forKey:(NSString*)k {[self setInteger:v forKey:k];}
- (BOOL)boolForKey:(NSString*)k {return [self integerForKey:k]!=0;}
- (void)removeObjectForKey:(NSString*)k {_all.erase(str(k));}
@end
// The English table of the app, as the phone shows it to a person whose language is English.
static std::map<std::string,std::string>& table() {
    static std::map<std::string,std::string> t=[]{
        std::map<std::string,std::string> all;std::ifstream f(FH_STRINGS);std::string line;
        const auto read=[](const std::string& s,std::size_t& i){std::string v;i=s.find('"',i)+1;for(;s[i]!='"';++i)if(s[i]=='\\'){++i;v+=s[i]=='n'?'\n':s[i];}else v+=s[i];++i;return v;};
        while(std::getline(f,line)){if(line.empty() || line[0]!='"')continue;std::size_t i=0;const std::string k=read(line,i);all[k]=read(line,i);}
        if(all.empty()){std::fprintf(stderr,"no string table\n");std::abort();}
        return all;}();
    return t;
}
void NSLog(NSString*,...){}
NSString* NSLocalizedString(NSString* k,NSString*){const auto i=table().find(str(k));return i==table().end()?k:ns(i->second);}
@implementation NSBundle
+ (NSBundle*)mainBundle {static NSBundle* b=[NSBundle new];return b;}
- (NSString*)localizedStringForKey:(NSString*)k value:(NSString*)v table:(NSString*)t {const auto i=table().find(str(k));return i==table().end()?v:ns(i->second);}
- (NSString*)pathForResource:(NSString*)n ofType:(NSString*)t {return nil;}
+ (instancetype)bundleWithPath:(NSString*)p {return nil;}
@end
NSString* const NSFileType=@"type";NSString* const NSFileTypeDirectory=@"folder";NSString* const NSFileTypeRegular=@"file";NSString* const NSFileSize=@"size";
@implementation NSError
- (NSString*)localizedDescription {return @"it could not be done";}
@end
@implementation NSFileManager
+ (NSFileManager*)defaultManager {static NSFileManager* m=[NSFileManager new];return m;}
- (BOOL)fileExistsAtPath:(NSString*)p {struct stat s{};return stat(str(p).c_str(),&s)==0;}
- (NSDictionary*)attributesOfItemAtPath:(NSString*)p error:(NSError**)e {
    struct stat s{};if(stat(str(p).c_str(),&s)!=0){if(e)*e=[NSError new];return nil;}
    return @{NSFileType:S_ISDIR(s.st_mode)?NSFileTypeDirectory:NSFileTypeRegular,NSFileSize:[NSNumber numberWithInt:static_cast<int>(s.st_size)]};
}
@end
NSArray<NSString*>* NSSearchPathForDirectoriesInDomains(NSUInteger,NSUInteger,BOOL){const char* d=std::getenv("FH_DOCUMENTS");return d?@[ns(d)]:@[];}
@implementation NSDate
+ (NSDate*)date {return [NSDate new];}
@end
@implementation NSLocale
+ (instancetype)localeWithLocaleIdentifier:(NSString*)i {return [NSLocale new];}
@end
@implementation NSDateFormatter
- (NSString*)stringFromDate:(NSDate*)d {return @"now";}
@end
// Bonjour.
@interface NSNetService () {@public std::string _name;NSArray* _addresses;std::string _id,_peer,_protocol;bool _resolving;}
@end
@implementation NSNetService
- (NSData*)TXTRecordData {const std::string t=_id+"\n"+_protocol+"\n"+_peer;return [NSData dataWithBytes:t.data() length:t.size()];}
- (NSArray<NSData*>*)addresses {return _addresses;}
- (NSInteger)port {return 1716;}
- (NSString*)name {return ns(_name);}
+ (NSDictionary*)dictionaryFromTXTRecordData:(NSData*)d {
    const std::string t(static_cast<const char*>(d.bytes),d.length);const auto n=t.find('\n');if(n==std::string::npos)return @{};
    const auto data=[](const std::string& s){return [NSData dataWithBytes:s.data() length:s.size()];};
    const auto m=t.find('\n',n+1);return @{@"id":data(t.substr(0,n)),@"protocol":data(t.substr(n+1,m-n-1)),@"name":data(t.substr(m+1))};
}
- (void)stop {}
- (void)resolveWithTimeout:(double)t {_resolving=true;}
@end
@implementation NSNetServiceBrowser
- (void)stop {if(kit::network().browser==self)kit::network().searching=false;}
- (void)searchForServicesOfType:(NSString*)t inDomain:(NSString*)d {auto& n=kit::network();n.browser=self;n.searching=true;++n.searches;}
@end
// UIKit.
CGRect CGRectMake(CGFloat x,CGFloat y,CGFloat w,CGFloat h){return {{x,y},{w,h}};}
CGPoint CGPointMake(CGFloat x,CGFloat y){return {x,y};}
CGSize CGSizeMake(CGFloat w,CGFloat h){return {w,h};}
const CGRect CGRectZero{};
@interface UIView () {@public NSMutableArray* _in;__weak UIView* _on;UIWindow* _shownIn;__weak id _target;SEL _action;}
- (void)setWindow:(UIWindow*)w;
@property BOOL clipsToBounds;
@property(strong) UIColor* tintColor;
@end
@implementation UIView {CALayer* _layer;}
- (instancetype)initWithFrame:(CGRect)f {self.frame=f;self.bounds=CGRectMake(0,0,f.size.width,f.size.height);self.userInteractionEnabled=YES;return self;} // Apple: "The default value of this property is true."
- (void)addSubview:(UIView*)v {if(!_in)_in=[NSMutableArray new];[_in addObject:v];v->_on=self;}
- (void)removeFromSuperview {[_on->_in removeObject:self];_on=nil;}
- (UIWindow*)window {UIView* on=_on;return _shownIn ?: [on isKindOfClass:UIWindow.class] ? (UIWindow*)on : on.window;}
- (void)setWindow:(UIWindow*)w {_shownIn=w;}
- (NSArray*)subviews {return _in;}
- (void)setNeedsLayout {}
- (void)layoutSubviews {}
- (CALayer*)layer {if(!_layer)_layer=[CALayer new];return _layer;}
- (UIEdgeInsets)safeAreaInsets {return {};}
- (CGSize)sizeThatFits:(CGSize)s {return CGSizeMake(s.width,50);}
- (UITraitCollection*)traitCollection {return nil;}
@end
@implementation CALayer
+ (instancetype)layer {return [self new];}
- (void)insertSublayer:(CALayer*)l atIndex:(unsigned)i {}
@end
@interface CAGradientLayer ()
@property CGRect frame;
@end
@implementation CAGradientLayer
@end
@interface UIColor () {@public std::string _name;}
@end
@implementation UIColor
+ (UIColor*)colorNamed:(NSString*)n {UIColor* c=[UIColor new];c->_name=str(n);return c;}
+ (UIColor*)labelColor {return [self colorNamed:@"label"];}
+ (UIColor*)whiteColor {return [self colorNamed:@"white"];}
+ (UIColor*)systemGroupedBackgroundColor {return [self colorNamed:@"page"];}
+ (UIColor*)secondarySystemGroupedBackgroundColor {return [self colorNamed:@"cell"];}
+ (UIColor*)colorWithRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b alpha:(CGFloat)a {return [self colorNamed:@"mixed"];}
- (void*)CGColor {return nullptr;}
@end
UIFontTextStyle const UIFontTextStyleBody=@"body";UIFontTextStyle const UIFontTextStyleHeadline=@"headline";UIFontTextStyle const UIFontTextStyleSubheadline=@"subheadline";
@implementation UIFont
+ (UIFont*)preferredFontForTextStyle:(UIFontTextStyle)s {return [UIFont new];}
- (CGFloat)lineHeight {return 20;}
@end
@interface UIImage () {@public std::string _name;}
@end
@implementation UIImage
+ (UIImage*)imageNamed:(NSString*)n {UIImage* i=[UIImage new];i->_name=str(n);return i;}
+ (UIImage*)systemImageNamed:(NSString*)n {return [self imageNamed:n];}
@end
// The configurations a cell, a heading and a button are drawn by. Each is a copy, as UIKit's are: a change shows only once it is set again.
@implementation UIListContentTextProperties
@end
@implementation UIListContentImageProperties
@end
@implementation UIListContentConfiguration {UIListContentTextProperties *_one,*_two;UIListContentImageProperties* _picture;}
- (instancetype)init {_one=[UIListContentTextProperties new];_two=[UIListContentTextProperties new];_picture=[UIListContentImageProperties new];return self;}
+ (instancetype)subtitleCellConfiguration {return [self new];}
+ (instancetype)groupedHeaderConfiguration {return [self new];}
+ (instancetype)groupedFooterConfiguration {return [self new];}
- (UIListContentTextProperties*)textProperties {return _one;}
- (UIListContentTextProperties*)secondaryTextProperties {return _two;}
- (UIListContentImageProperties*)imageProperties {return _picture;}
- (id)copy {UIListContentConfiguration* c=[UIListContentConfiguration new];c.image=self.image;c.text=self.text;c.secondaryText=self.secondaryText;c->_one=_one;c->_two=_two;c->_picture=_picture;return c;}
@end
@implementation UIBackgroundConfiguration
+ (instancetype)listGroupedCellConfiguration {return [self new];}
@end
@implementation UIActivityIndicatorView
- (instancetype)initWithActivityIndicatorStyle:(NSInteger)s {return self;}
- (void)startAnimating {}
@end
@implementation UIProgressView
@end
@implementation UIControl
- (void)addTarget:(id)t action:(SEL)a forControlEvents:(NSUInteger)e {_target=t;_action=a;}
@end
@implementation UISegmentedControl
- (instancetype)initWithItems:(NSArray*)i {return self;}
@end
@implementation UIRefreshControl
- (void)endRefreshing {}
@end
@implementation UIButtonConfiguration
+ (instancetype)filledButtonConfiguration {return [self new];}
+ (instancetype)grayButtonConfiguration {return [self new];}
@end
@interface UIButton ()
@property(copy) UIButtonConfiguration* configuration;
@end
@implementation UIButton
+ (instancetype)buttonWithType:(NSInteger)t {return [self new];}
- (void)addTarget:(id)t action:(SEL)a forControlEvents:(NSUInteger)e {_target=t;_action=a;}
@end
@implementation UILabel
@end
@implementation UIScreen
+ (UIScreen*)mainScreen {static UIScreen* s=[UIScreen new];return s;}
- (CGRect)nativeBounds {return CGRectMake(0,0,1080,1920);}
- (NSInteger)maximumFramesPerSecond {return 60;}
@end
static UIInterfaceOrientation heldTurned=UIInterfaceOrientationLandscapeRight;
@implementation UIWindowSceneGeometryPreferences
@end
@implementation UIWindowSceneGeometryPreferencesIOS
- (instancetype)initWithInterfaceOrientations:(UIInterfaceOrientationMask)o {return self;}
@end
@implementation UIWindowScene
- (UIInterfaceOrientation)interfaceOrientation {return heldTurned;}
- (void)requestGeometryUpdateWithPreferences:(UIWindowSceneGeometryPreferences*)p errorHandler:(void (^)(NSError*))h {}
@end
@implementation UIWindow
- (UIScreen*)screen {return UIScreen.mainScreen;}
- (UIWindowScene*)windowScene {static UIWindowScene* s=[UIWindowScene new];return s;}
@end
static bool applicationIsActive=true;
@implementation UIApplication
+ (UIApplication*)sharedApplication {static UIApplication* a=[UIApplication new];return a;}
- (NSInteger)applicationState {return applicationIsActive?UIApplicationStateActive:UIApplicationStateActive+100;}
- (UIBackgroundTaskIdentifier)beginBackgroundTaskWithName:(NSString*)n expirationHandler:(void (^)(void))h {return 7;}
- (void)endBackgroundTask:(UIBackgroundTaskIdentifier)i {}
@end
const UIBackgroundTaskIdentifier UIBackgroundTaskInvalid=0;
@interface UINavigationItem ()
@property(strong) UIBarButtonItem* rightBarButtonItem;
@property(copy) NSString* backButtonTitle;
@end
@implementation UINavigationItem
@end
@interface UIBarButtonItem () {@public __weak id _target;SEL _action;}
@end
@implementation UIBarButtonItem
- (instancetype)initWithBarButtonSystemItem:(NSInteger)i target:(id)t action:(SEL)a {self.title=@"Done";_target=t;_action=a;return self;}
- (instancetype)initWithTitle:(NSString*)s style:(NSInteger)y target:(id)t action:(SEL)a {self.title=s;_target=t;_action=a;return self;}
@end
@interface UIViewController ()
@property(weak) UIViewController* over; // The one it was presented from.
@property(readwrite,strong) UINavigationController* navigationController; // Let go when the test closes the screen.
@property(readwrite,strong) UIViewController* presentedViewController;
@property(readwrite) BOOL isBeingDismissed;
@end
@implementation UIViewController {UIView* _v;UINavigationItem* _item;UISheetPresentationController* _sheet;}
- (instancetype)initWithNibName:(NSString*)n bundle:(id)b {return self;}
- (void)setView:(UIView*)v {_v=v;}
- (void)viewDidLayoutSubviews {}
- (void)setNeedsUpdateOfSupportedInterfaceOrientations {}
- (UIInterfaceOrientationMask)supportedInterfaceOrientations {return UIInterfaceOrientationMaskAllButUpsideDown;} // An iPhone's default.
- (UIView*)view {if(!_v){_v=[UIView new];[self viewDidLoad];}return _v;}
- (UINavigationItem*)navigationItem {if(!_item)_item=[UINavigationItem new];return _item;}
- (void)viewDidLoad {}
- (void)viewDidAppear:(BOOL)a {}
- (void)viewWillDisappear:(BOOL)a {}
- (BOOL)isMovingFromParentViewController {return NO;}
// As UIKit: it takes away what this page presented, or else the sheet this page is in.
- (void)dismissViewControllerAnimated:(BOOL)a completion:(void (^)(void))c {
    UIViewController* from=self.presentedViewController?self:self.over ?: self.navigationController.over;
    from.presentedViewController=nil;if(c)c();
}
- (UISheetPresentationController*)sheetPresentationController {if(!_sheet)_sheet=[UISheetPresentationController new];return _sheet;}
- (void)presentViewController:(UIViewController*)v animated:(BOOL)a completion:(void (^)(void))c {self.presentedViewController=v;v.over=self;}
@end
@implementation UINavigationBar
@end
@interface UINavigationController ()
@property(weak) id<UINavigationControllerDelegate> delegate;
@end
@implementation UINavigationController {NSMutableArray* _stack;UINavigationBar* _bar;}
- (UINavigationBar*)navigationBar {if(!_bar)_bar=[UINavigationBar new];return _bar;}
- (void)setViewControllers:(NSArray<UIViewController*>*)all {_stack=[NSMutableArray new];for(UIViewController* c in all)[self pushViewController:c animated:NO];}
- (instancetype)initWithRootViewController:(UIViewController*)c {[self pushViewController:c animated:NO];return self;}
- (UIViewController*)popViewControllerAnimated:(BOOL)a {[_stack removeObject:_stack.lastObject];return nil;}
- (NSArray<UIViewController*>*)viewControllers {return _stack;}
- (UIViewController*)topViewController {return _stack.lastObject;}
- (void)pushViewController:(UIViewController*)c animated:(BOOL)a {if(!_stack)_stack=[NSMutableArray new];c.navigationController=self;[_stack addObject:c];}
- (NSArray*)popToViewController:(UIViewController*)c animated:(BOOL)a {while(_stack.count && _stack.lastObject!=c)[_stack removeObject:_stack.lastObject];return @[];}
@end
@implementation UISheetPresentationControllerDetent
+ (UISheetPresentationControllerDetent*)mediumDetent {return [self new];}
+ (UISheetPresentationControllerDetent*)largeDetent {return [self new];}
@end
@implementation UISheetPresentationController
@end
@interface UITextField ()
@property(strong) UIFont* font;
@property(copy) NSString* accessibilityLabel;
@property BOOL adjustsFontForContentSizeCategory;
@property NSInteger clearButtonMode;
@end
@implementation UITextField
@end
@interface UITableView ()
@property(strong) UIView* tableFooterView;
@property(weak) id<UITableViewDataSource> dataSource;
@property(weak) id<UITableViewDelegate> delegate;
@property(strong) UIRefreshControl* refreshControl;
@end
@implementation UITableView
- (instancetype)initWithFrame:(CGRect)f style:(UITableViewStyle)s {return [self initWithFrame:f];}
- (void)reloadData {}
- (void)deselectRowAtIndexPath:(NSIndexPath*)p animated:(BOOL)a {}
@end
@interface UITableViewCell ()
@property(copy) id<UIContentConfiguration> contentConfiguration;
@property(copy) UIBackgroundConfiguration* backgroundConfiguration;
@property UITableViewCellAccessoryType accessoryType;
@property(strong) UIView* accessoryView;
@property NSInteger selectionStyle;
@end
@implementation UITableViewCell {UIView* _content;}
- (instancetype)initWithStyle:(NSInteger)s reuseIdentifier:(NSString*)i {return self;}
- (UIView*)contentView {if(!_content)_content=[UIView new];return _content;}
@end
@implementation UITableViewController {UITableView* _list;}
- (instancetype)initWithStyle:(UITableViewStyle)s {return self;}
- (void)setTableView:(UITableView*)v {_list=v;}
- (UITableView*)tableView {if(!_list){_list=[UITableView new];[self.view addSubview:_list];}return _list;}
@end
@implementation UITableViewHeaderFooterView
- (instancetype)initWithReuseIdentifier:(NSString*)i {return self;}
@end
@interface UIAlertAction () {@public std::string _title;void (^_done)(UIAlertAction*);}
@end
static std::vector<UIAlertAction*> asked;
@implementation UIAlertAction
+ (instancetype)actionWithTitle:(NSString*)t style:(NSInteger)s handler:(void (^)(UIAlertAction*))h {UIAlertAction* a=[UIAlertAction new];a->_title=str(t);a->_done=h;return a;}
@end
@implementation UIAlertController
+ (instancetype)alertControllerWithTitle:(NSString*)t message:(NSString*)m preferredStyle:(NSInteger)s {kit::question()=str(m);asked.clear();return [UIAlertController new];}
- (void)addAction:(UIAlertAction*)a {asked.push_back(a);}
@end
// The phone's sound and Apple's volume control: a slider in a view, whose value reaches the phone when its events are sent.
NSKeyValueChangeKey NSKeyValueChangeNewKey=@"new";AVAudioSessionCategory AVAudioSessionCategoryAmbient=@"ambient";
NSString* AVAudioSessionRouteChangeNotification=@"route";NSString* AVAudioSessionRouteChangeReasonKey=@"reason";NSString* AVAudioSessionRouteChangePreviousRouteKey=@"previous";
NSString* AVAudioSessionInterruptionNotification=@"interruption";NSString* AVAudioSessionInterruptionTypeKey=@"type";
@implementation AVAudioSessionPortDescription {@public std::string _type,_uid;}
- (NSString*)portType {return ns(_type);}
- (NSString*)UID {return ns(_uid);}
@end
@implementation AVAudioSessionRouteDescription {@public std::string _output,_id;}
- (NSArray<AVAudioSessionPortDescription*>*)outputs {if(_output.empty())return @[];AVAudioSessionPortDescription* p=[AVAudioSessionPortDescription new];p->_type=_output;p->_uid=_id;return @[p];}
@end
namespace kit {id route(const std::string& output,const std::string& id){AVAudioSessionRouteDescription* r=[AVAudioSessionRouteDescription new];r->_output=output;r->_id=id;return r;}}
@implementation AVAudioSession
+ (AVAudioSession*)sharedInstance {static AVAudioSession* a=[AVAudioSession new];return a;}
- (BOOL)setCategory:(AVAudioSessionCategory)c error:(NSError**)e {if(kit::sound().refusesCategory){*e=[NSError new];return NO;}kit::sound().category=str(c);return YES;}
- (BOOL)setActive:(BOOL)a error:(NSError**)e {if(kit::sound().refusesActive){*e=[NSError new];return NO;}kit::sound().active=a;return YES;}
- (float)outputVolume {return kit::sound().volume;}
- (AVAudioSessionRouteDescription*)currentRoute {return kit::route(kit::sound().output,kit::sound().id);}
@end
@implementation UISlider
- (void)setValue:(float)v animated:(BOOL)a {kit::sound().slider=v;}
- (void)sendActionsForControlEvents:(NSUInteger)e {auto& s=kit::sound();s.events.push_back(e);if((e&UIControlEventValueChanged) && !s.holds && self.window)kit::volume(s.slider);} // In a window only: whether Apple's control works outside one its pages do not say, so the app must not count on it.
@end
@implementation MPVolumeView
- (instancetype)initWithFrame:(CGRect)f {self=[super initWithFrame:f];++kit::sound().controls;[self addSubview:[UIView new]];if(!kit::sound().without)[self addSubview:[UISlider new]];return self;}
- (void)dealloc {--kit::sound().controls;}
@end
// The keychain.
#define KEY(name) CFTypeRef name=(__bridge CFTypeRef)@#name;
KEY(kSecClass) KEY(kSecClassGenericPassword) KEY(kSecAttrService) KEY(kSecAttrAccount) KEY(kSecReturnData) KEY(kSecMatchLimit) KEY(kSecMatchLimitOne)
KEY(kSecValueData) KEY(kSecReturnAttributes) KEY(kSecAttrAccessGroup) KEY(kSecClassIdentity) KEY(kSecClassCertificate) KEY(kSecReturnRef) KEY(kSecMatchLimitAll) KEY(kSecAttrLabel)
static NSData* blob(const std::string& s){return [NSData dataWithBytes:s.data() length:s.size()];}
static CFTypeRef given(id o){return (__bridge_retained CFTypeRef)o;}
OSStatus SecItemAdd(CFDictionaryRef,CFTypeRef*){return errSecDuplicateItem;}
OSStatus SecItemCopyMatching(CFDictionaryRef q,CFTypeRef* out) {
    NSDictionary* query=(__bridge NSDictionary*)q;const std::string kind=str(query[(__bridge id)kSecClass]);auto& k=kit::keychain();
    if(kind=="kSecClassGenericPassword"){if(k.group!=errSecSuccess)return k.group;*out=given(@{(__bridge id)kSecAttrAccessGroup:@"TEAM.org.sparkyos.flatheadset"});return errSecSuccess;}
    if(str(query[(__bridge id)kSecAttrAccessGroup])!="TEAM.org.sparkyos.kdeconnect"){std::fprintf(stderr,"another access group was asked\n");std::abort();}
    if(kind=="kSecClassIdentity"){++k.reads;if(k.identity==errSecSuccess)*out=given(k.identities==1?@[@"identity"]:@[@"identity",@"another"]);return k.identity;}
    if(k.pin!=errSecSuccess)return k.pin;
    if(str(query[(__bridge id)kSecAttrLabel])!=k.peerId)return errSecItemNotFound;
    *out=given(blob(++k.pinReads>=k.nextAt && k.nextAt?k.next:k.peerCertificate));return errSecSuccess;
}
OSStatus SecIdentityCopyCertificate(SecIdentityRef,SecCertificateRef* c){*c=reinterpret_cast<SecCertificateRef>(given([NSObject new]));return errSecSuccess;}
OSStatus SecIdentityCopyPrivateKey(SecIdentityRef,SecKeyRef* c){*c=reinterpret_cast<SecKeyRef>(given([NSObject new]));return errSecSuccess;}
CFDataRef SecCertificateCopyData(SecCertificateRef){return given(blob(kit::keychain().certificate));}
CFDataRef SecKeyCopyExternalRepresentation(SecKeyRef,CFTypeRef*){return given(blob(kit::keychain().key));}
void CFRelease(CFTypeRef r){id gone=(__bridge_transfer id)r;(void)gone;}
namespace kit {
Keychain& keychain(){static Keychain k;return k;}
Network& network(){static Network n;return n;}
void notify(NSString* name,NSDictionary* info){NSNotification* n=[NSNotification new];n->_info=info;const auto all=observers;for(const auto& o:all)if(o.name==str(name)){@autoreleasepool {send(o.who,o.what,n);}}turn();}
Sound& sound(){static Sound s;return s;}
void volume(double to) {
    sound().volume=static_cast<float>(to);if(!watching || watchedPath!="outputVolume")return;
    @autoreleasepool {NSNumber* v=[NSNumber new];v->_v=sound().volume;[(__bridge NSObject*)watching observeValueForKeyPath:@"outputVolume" ofObject:AVAudioSession.sharedInstance change:@{NSKeyValueChangeNewKey:v} context:watchedWith];}
}
void act(UIBarButtonItem* b){@autoreleasepool {send(b->_target,b->_action,b);}turn();}
void press(UIView* v){@autoreleasepool {send(v->_target,v->_action,v);}turn();}
UIView* find(UIView* in,Class kind){for(UIView* v in in.subviews){if([v isKindOfClass:kind])return v;if(UIView* deeper=find(v,kind))return deeper;}return nil;}
NSIndexPath* path(int section,int row){NSIndexPath* p=[NSIndexPath new];p->_section=section;p->_row=row;return p;}
Cell read(UIView* v) {
    Cell c;if(!v)return c;
    UITableViewCell* cell=[v isKindOfClass:UITableViewCell.class]?(UITableViewCell*)v:nil;
    UIListContentConfiguration* has=(UIListContentConfiguration*)(cell?cell.contentConfiguration:((UITableViewHeaderFooterView*)v).contentConfiguration);
    c.title=str(has.text);c.text=str(has.secondaryText);if(has.image)c.image=has.image->_name;
    if(!cell)return c;
    c.busy=[cell.accessoryView isKindOfClass:UIActivityIndicatorView.class];c.check=cell.accessoryType==UITableViewCellAccessoryCheckmark;c.more=cell.accessoryType==UITableViewCellAccessoryDisclosureIndicator;
    c.bar=find(cell.backgroundConfiguration.customView,UIProgressView.class)!=nil;return c;
}
std::string nameOf(UIImage* i){return i?i->_name:"";}
void hold(UIInterfaceOrientation t){heldTurned=t;}
NSNetService* service(const std::string& name,const std::string& id,const std::string& peerName,const std::vector<std::string>& addresses) {
    NSNetService* s=[NSNetService new];s->_name=name;s->_id=id;s->_peer=peerName;s->_protocol=network().protocol;s->_resolving=false;NSMutableArray* a=[NSMutableArray new];
    for(const auto& x:addresses)[a addObject:blob(x)];
    s->_addresses=a;return s;
}
bool resolving(NSNetService* s){return s->_resolving;}
std::string& question(){static std::string q;return q;}
void answer(const std::string& button){const auto all=asked;for(UIAlertAction* a:all)if(a->_title==button){if(a->_done){@autoreleasepool {a->_done(a);}}turn();return;}std::fprintf(stderr,"no button %s\n",button.c_str());std::abort();}
void show(UIViewController* c,UIWindow* w){c.view.window=w;}
void onTop(UINavigationController* n,UIViewController* c){[n pushViewController:c animated:NO];}
void going(UIViewController* c,bool d){c.isBeingDismissed=d;}
void applicationActive(bool a){applicationIsActive=a;}
}
