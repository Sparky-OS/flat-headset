// SPDX-License-Identifier: GPL-3.0-or-later
// Authored syntax-test doubles, inferred from our call sites. NOT an Apple SDK.
#pragma once
#ifndef FH_OBJC_SYNTAX_ONLY
#error These test doubles must never enter a product build
#endif
#include <cstddef>
#include <cstdint>
using NSUInteger = unsigned long;
using NSInteger = long;
using CGFloat = double;
using BOOL = bool;
#define YES true
#define NO false
#define CGFLOAT_MAX 1.7976931348623157e308
#define nil nullptr
#define MAX(a,b) ((a)>(b)?(a):(b))
#define MIN(a,b) ((a)<(b)?(a):(b))
struct CGPoint { CGFloat x, y; };
struct CGSize { CGFloat width, height; };
struct CGRect { CGPoint origin; CGSize size; };
struct NSRange { NSUInteger location, length; };
constexpr NSUInteger NSNotFound = ~NSUInteger(0);
CGRect CGRectMake(CGFloat, CGFloat, CGFloat, CGFloat);
extern const CGRect CGRectZero;
CGSize CGSizeMake(CGFloat, CGFloat);
@class UITextField, NSString, NSData, NSCharacterSet, NSIndexSet, UIWindow, UINavigationController, UINavigationItem;
@protocol NSObject
- (BOOL)isEqual:(id)other;
@end
__attribute__((objc_root_class))
@interface NSObject <NSObject>
+ (instancetype)alloc;
+ (instancetype)new;
- (instancetype)init;
- (id)copy;
- (id)mutableCopy;
@end
@class NSDictionary<KeyType, ObjectType>;
@interface NSString : NSObject
@property(readonly) NSUInteger length;
@property(readonly) const char* UTF8String;
- (instancetype)initWithBytes:(const void*)bytes length:(NSUInteger)length encoding:(NSUInteger)encoding;
- (instancetype)initWithData:(NSData*)data encoding:(NSUInteger)encoding;
- (BOOL)isEqualToString:(NSString*)string;
- (NSRange)rangeOfCharacterFromSet:(NSCharacterSet*)set;
+ (instancetype)stringWithFormat:(NSString*)format, ...;
@end
constexpr NSUInteger NSUTF8StringEncoding = 1;
NSString* NSLocalizedString(NSString*, NSString*);
@interface NSData : NSObject
+ (instancetype)data;
+ (instancetype)dataWithBytes:(const void*)bytes length:(NSUInteger)length;
@property(readonly) NSUInteger length;
@property(readonly) const void* bytes;
@end
@interface NSNumber : NSObject
+ (instancetype)numberWithBool:(BOOL)value;
@property(readonly) double doubleValue;
@end
@interface NSError : NSObject
@property(readonly) NSString* localizedDescription;
@end
// Round 8: key-value observing, only what Desktop.mm uses to observe the output volume (SDK names: NSKeyValueObserving's
// addObserver:forKeyPath:options:context:, removeObserver:forKeyPath:context:, observeValueForKeyPath:ofObject:change:context:,
// NSKeyValueObservingOptionNew, NSKeyValueChangeNewKey).
using NSKeyValueChangeKey = NSString*;
extern NSKeyValueChangeKey NSKeyValueChangeNewKey;
using NSKeyValueObservingOptions = NSUInteger;
constexpr NSKeyValueObservingOptions NSKeyValueObservingOptionNew = 1;
@interface NSObject (NSKeyValueObserving)
- (void)addObserver:(NSObject*)observer forKeyPath:(NSString*)keyPath options:(NSKeyValueObservingOptions)options context:(void*)context;
- (void)removeObserver:(NSObject*)observer forKeyPath:(NSString*)keyPath context:(void*)context;
- (void)observeValueForKeyPath:(NSString*)keyPath ofObject:(id)object change:(NSDictionary<NSKeyValueChangeKey, id>*)change context:(void*)context;
@end
// Round 8: a repeating timer with a block (SDK: scheduledTimerWithTimeInterval:repeats:block:, invalidate).
@interface NSTimer : NSObject
+ (NSTimer*)scheduledTimerWithTimeInterval:(double)interval repeats:(BOOL)repeats block:(void (^)(NSTimer* timer))block;
- (void)invalidate;
@end
// Only enough of fast enumeration to let Clang check the caller's loop.
struct NSFastEnumerationState;
@protocol NSFastEnumeration
- (NSUInteger)countByEnumeratingWithState:(NSFastEnumerationState*)state objects:(id __unsafe_unretained*)objects count:(NSUInteger)count;
@end
@interface NSArray<ObjectType> : NSObject <NSFastEnumeration>
+ (instancetype)array;
+ (instancetype)arrayWithObjects:(const id[])objects count:(NSUInteger)count;
@property(readonly) NSUInteger count;
@property(readonly) ObjectType firstObject;
- (ObjectType)objectAtIndexedSubscript:(NSUInteger)index;
- (BOOL)containsObject:(ObjectType)object;
@end
@interface NSMutableArray<ObjectType> : NSArray<ObjectType>
- (void)addObject:(ObjectType)object;
- (void)removeObject:(ObjectType)object;
- (void)removeAllObjects;
- (NSArray<ObjectType>*)objectsAtIndexes:(NSIndexSet*)indexes;
- (void)replaceObjectAtIndex:(NSUInteger)index withObject:(ObjectType)object;
- (void)removeObjectsAtIndexes:(NSIndexSet*)indexes;
- (NSIndexSet*)indexesOfObjectsPassingTest:(BOOL (^)(ObjectType, NSUInteger, BOOL*))predicate;
@end
@interface NSDictionary<KeyType, ObjectType> : NSObject
+ (instancetype)dictionaryWithObjects:(const id[])objects forKeys:(const id[])keys count:(NSUInteger)count;
- (ObjectType)objectForKeyedSubscript:(KeyType)key;
@end
@interface NSMutableDictionary<KeyType, ObjectType> : NSDictionary<KeyType, ObjectType>
- (void)addEntriesFromDictionary:(NSDictionary*)other;
@end
@interface NSIndexSet : NSObject
@end
@interface NSIndexPath : NSObject
@property(readonly) NSInteger row;
@end
@interface NSCharacterSet : NSObject
@property(class,readonly) NSCharacterSet* controlCharacterSet;
@end
@interface NSNotificationCenter : NSObject
+ (instancetype)defaultCenter;
- (void)addObserver:(id)observer selector:(SEL)selector name:(NSString*)name object:(id)object;
- (void)removeObserver:(id)observer;
@end
@protocol NSNetServiceBrowserDelegate @end
@protocol NSNetServiceDelegate @end
@interface NSNetService : NSObject
@property(weak) id<NSNetServiceDelegate> delegate;
@property(readonly) NSData* TXTRecordData;
@property(readonly) NSArray<NSData*>* addresses;
@property(readonly) NSInteger port;
+ (NSDictionary*)dictionaryFromTXTRecordData:(NSData*)data;
- (void)stop;
- (void)resolveWithTimeout:(double)timeout;
@end
@interface NSNetServiceBrowser : NSObject
@property(weak) id<NSNetServiceBrowserDelegate> delegate;
- (void)stop;
- (void)searchForServicesOfType:(NSString*)type inDomain:(NSString*)domain;
@end
// Values deliberately carry no API/ABI promise.
enum { UIViewAutoresizingFlexibleWidth=1, UIViewAutoresizingFlexibleHeight=2,
    NSTextAlignmentCenter, UIButtonTypeSystem, UIControlStateNormal, UIControlEventTouchUpInside,
    UIBarButtonSystemItemDone, UIBarButtonItemStylePlain, UIApplicationStateActive,
    UITableViewRowActionStyleDestructive, UITableViewCellStyleSubtitle, UITableViewCellStyleDefault,
    UIAlertControllerStyleAlert, UIAlertActionStyleCancel, UIAlertActionStyleDefault };
using UIInterfaceOrientationMask = NSUInteger;
constexpr UIInterfaceOrientationMask UIInterfaceOrientationMaskLandscape = 1;
@interface UIColor : NSObject
@property(class,readonly) UIColor* blackColor;
@property(class,readonly) UIColor* whiteColor;
+ (UIColor*)colorWithWhite:(CGFloat)white alpha:(CGFloat)alpha;
@end
@interface UIView : NSObject
- (instancetype)initWithFrame:(CGRect)frame;
@property CGRect frame;
@property CGRect bounds;
@property NSUInteger autoresizingMask;
@property(strong) UIColor* backgroundColor;
@property BOOL hidden;
@property BOOL opaque;
@property NSInteger tag;
@property BOOL userInteractionEnabled;
@property(readonly) UIWindow* window;
- (void)addSubview:(UIView*)view;
- (UIView*)viewWithTag:(NSInteger)tag;
- (void)setNeedsLayout;
@end
@interface UILabel : UIView
@property(copy) NSString* text;
@property(strong) UIColor* textColor;
@property NSInteger textAlignment;
@property NSInteger numberOfLines;
@end
@interface UIButton : UIView
+ (instancetype)buttonWithType:(NSInteger)type;
@property(readonly) UILabel* titleLabel;
- (void)setTitle:(NSString*)title forState:(NSUInteger)state;
- (void)addTarget:(id)target action:(SEL)selector forControlEvents:(NSUInteger)events;
@end
@interface UIViewController : NSObject
- (instancetype)initWithNibName:(NSString*)name bundle:(id)bundle;
@property(strong) UIView* view;
@property(copy) NSString* title;
@property(readonly) UINavigationController* navigationController;
@property(readonly) UINavigationItem* navigationItem;
@property(readonly) UIViewController* presentedViewController;
@property(readonly) BOOL isBeingDismissed;
@property(readonly) BOOL isMovingFromParentViewController;
- (void)viewDidLoad;
- (void)viewWillAppear:(BOOL)animated;
- (void)viewDidAppear:(BOOL)animated;
- (void)viewWillDisappear:(BOOL)animated;
- (void)viewDidLayoutSubviews;
- (void)dismissViewControllerAnimated:(BOOL)animated completion:(void (^)(void))completion;
- (void)presentViewController:(UIViewController*)controller animated:(BOOL)animated completion:(void (^)(void))completion;
@end
@interface UINavigationController : UIViewController
@property(readonly) UIViewController* topViewController;
- (void)setNavigationBarHidden:(BOOL)hidden animated:(BOOL)animated;
- (UIViewController*)popViewControllerAnimated:(BOOL)animated;
- (void)pushViewController:(UIViewController*)controller animated:(BOOL)animated;
@end
@interface UIBarButtonItem : NSObject
@property(copy) NSString* title;
- (instancetype)initWithBarButtonSystemItem:(NSInteger)item target:(id)target action:(SEL)action;
- (instancetype)initWithTitle:(NSString*)title style:(NSInteger)style target:(id)target action:(SEL)action;
@end
@interface UINavigationItem : NSObject
@property(strong) UIBarButtonItem* leftBarButtonItem;
@property(copy) NSArray<UIBarButtonItem*>* rightBarButtonItems;
@end
@interface UIScreen : NSObject
@property(readonly) CGRect nativeBounds;
@property(readonly) NSInteger maximumFramesPerSecond;
@end
@interface UIWindow : UIView
@property(readonly) UIScreen* screen;
@end
@interface UIApplication : NSObject
@property(class,readonly) UIApplication* sharedApplication;
@property BOOL idleTimerDisabled;
@property(readonly) NSInteger applicationState;
@end
extern NSString* UIApplicationDidEnterBackgroundNotification;
extern NSString* UIApplicationDidBecomeActiveNotification;
@interface UITableView : UIView
@property(strong) UIView* tableHeaderView;
- (void)reloadData;
@end
@interface UITableViewController : UIViewController
@property(strong) UITableView* tableView;
@end
@interface UITableViewCell : UIView
- (instancetype)initWithStyle:(NSInteger)style reuseIdentifier:(NSString*)identifier;
@property(readonly) UILabel* textLabel;
@property(readonly) UILabel* detailTextLabel;
@end
@interface UITableViewRowAction : NSObject
+ (instancetype)rowActionWithStyle:(NSInteger)style title:(NSString*)title handler:(void (^)(UITableViewRowAction*, NSIndexPath*))handler;
@end
@interface UIAlertAction : NSObject
+ (instancetype)actionWithTitle:(NSString*)title style:(NSInteger)style handler:(void (^)(UIAlertAction*))handler;
@end
@interface UITextField : UIView
@property(copy) NSString* text;
@property NSInteger autocorrectionType;
@property NSInteger autocapitalizationType;
@property NSInteger keyboardType;
@end
enum { UITextAutocorrectionTypeNo, UITextAutocapitalizationTypeNone, UIKeyboardTypeURL };
@interface NSUserDefaults : NSObject
@property(class,readonly) NSUserDefaults* standardUserDefaults;
- (NSInteger)integerForKey:(NSString*)key;
- (NSString*)stringForKey:(NSString*)key;
- (void)setInteger:(NSInteger)value forKey:(NSString*)key;
- (BOOL)boolForKey:(NSString*)key;
- (void)setBool:(BOOL)value forKey:(NSString*)key;
- (void)setObject:(id)value forKey:(NSString*)key;
@end
@interface UIAlertController : UIViewController
@property(readonly) NSArray<UITextField*>* textFields;
- (void)addTextFieldWithConfigurationHandler:(void (^)(UITextField*))handler;
+ (instancetype)alertControllerWithTitle:(NSString*)title message:(NSString*)message preferredStyle:(NSInteger)style;
- (void)addAction:(UIAlertAction*)action;
@end
@interface FHTestSemaphore : NSObject @end
@interface FHTestQueue : NSObject @end
using dispatch_semaphore_t = FHTestSemaphore*;
using dispatch_queue_t = FHTestQueue*;
constexpr uint64_t DISPATCH_TIME_NOW = 0;
constexpr int QOS_CLASS_USER_INITIATED = 1;
dispatch_semaphore_t dispatch_semaphore_create(long);
long dispatch_semaphore_wait(dispatch_semaphore_t, uint64_t);
long dispatch_semaphore_signal(dispatch_semaphore_t);
dispatch_queue_t dispatch_get_main_queue();
dispatch_queue_t dispatch_get_global_queue(long, unsigned long);
void dispatch_async(dispatch_queue_t, void (^)(void));

// Main application/launch entry points, authored from this target's call sites.
@class NSURL;
@protocol UIApplicationDelegate @end
@interface UIResponder : NSObject @end
@interface NSURL : NSObject
@property(readonly) NSString* absoluteString;
+ (instancetype)fileURLWithPath:(NSString*)path;
- (BOOL)setResourceValue:(id)value forKey:(NSString*)key error:(NSError**)error;
@end
extern NSString* const NSURLIsExcludedFromBackupKey;
enum { NSDocumentDirectory = 9, NSUserDomainMask = 1 };
NSArray<NSString*>* NSSearchPathForDirectoriesInDomains(NSUInteger, NSUInteger, BOOL);
@interface NSBundle : NSObject
@property(class,readonly) NSBundle* mainBundle;
@property(readonly) NSDictionary<NSString*,id>* infoDictionary;
@end
@interface UIDevice : NSObject
@property(class,readonly) UIDevice* currentDevice;
@property(readonly) NSString* systemVersion;
@end
@interface UIView (FHMainSyntax)
- (void)removeFromSuperview;
- (void)setNeedsDisplay;
@end
@interface UIViewController (FHMainSyntax)
@property NSInteger modalPresentationStyle;
@end
@protocol UINavigationControllerDelegate <NSObject> @end
@interface UIViewController (FHOrientationSyntax)
@property(readonly) UIInterfaceOrientationMask supportedInterfaceOrientations;
@end
@interface UINavigationController (FHMainSyntax)
- (instancetype)initWithRootViewController:(UIViewController*)root;
@property(weak) id<UINavigationControllerDelegate> delegate;
@end
@interface UIScreen (FHMainSyntax)
@property(class,readonly) UIScreen* mainScreen;
@property(readonly) CGRect bounds;
@end
@interface UIWindow (FHMainSyntax)
@property(strong) UIViewController* rootViewController;
- (void)makeKeyAndVisible;
@end
@interface NSObject (FHClassSyntax)
+ (Class)class;
@end
enum { UIModalPresentationFullScreen };
BOOL CGSizeEqualToSize(CGSize, CGSize);
void NSLog(NSString*, ...);
NSString* NSStringFromClass(Class);
int UIApplicationMain(int, char**, NSString*, NSString*);

@interface NSObject (FHProfileSyntax)
- (BOOL)isKindOfClass:(Class)cls;
@end
@interface NSString (FHProfileSyntax)
+ (instancetype)stringWithUTF8String:(const char*)string;
@end

// iStereoVR, the Home button's clean stop, the per-eye overlays and the Catch settings (row 762i part 2).
@class UIEvent, UIGestureRecognizer, UIWindowScene;
@interface UIEvent : NSObject @end
@interface UIFont : NSObject
+ (UIFont*)systemFontOfSize:(CGFloat)size;
@end
@interface UIColor (FHTrackedSyntax)
@property(class,readonly) UIColor* clearColor;
@end
@interface UILabel (FHTrackedSyntax)
@property(strong) UIFont* font;
@property BOOL adjustsFontSizeToFitWidth;
@property CGFloat minimumScaleFactor;
- (CGSize)sizeThatFits:(CGSize)size;
@end
@interface UIGestureRecognizer : NSObject @end
@interface UITapGestureRecognizer : UIGestureRecognizer
- (instancetype)initWithTarget:(id)target action:(SEL)action;
@end
@interface UIView (FHTrackedSyntax)
@property(copy) NSArray<UIGestureRecognizer*>* gestureRecognizers;
- (void)addGestureRecognizer:(UIGestureRecognizer*)recognizer;
- (void)layoutSubviews;
- (BOOL)pointInside:(CGPoint)point withEvent:(UIEvent*)event;
- (void)insertSubview:(UIView*)view belowSubview:(UIView*)sibling;
@end
@interface UIViewController (FHTrackedSyntax)
@property(readonly) BOOL isViewLoaded;
@end
@interface UINavigationController (FHTrackedSyntax)
@property(copy) NSArray<UIViewController*>* viewControllers;
- (NSArray<UIViewController*>*)popToViewController:(UIViewController*)controller animated:(BOOL)animated;
@end
@interface NSArray<ObjectType> (FHTrackedSyntax)
@property(readonly) ObjectType lastObject;
@end
using UITableViewStyle = NSInteger;
enum { UITableViewStylePlain };
@interface UITableViewController (FHTrackedSyntax)
- (instancetype)initWithStyle:(UITableViewStyle)style;
@end
using UIInterfaceOrientation = NSInteger;
enum { UIInterfaceOrientationLandscapeLeft = 4, UIInterfaceOrientationLandscapeRight = 3 };
@interface UIWindowScene : NSObject
@property(readonly) UIInterfaceOrientation interfaceOrientation;
@end
@interface UIWindow (FHTrackedSyntax)
@property(readonly) UIWindowScene* windowScene;
@end
using UIBackgroundTaskIdentifier = NSUInteger;
extern const UIBackgroundTaskIdentifier UIBackgroundTaskInvalid;
@interface UIApplication (FHTrackedSyntax)
- (UIBackgroundTaskIdentifier)beginBackgroundTaskWithName:(NSString*)name expirationHandler:(void (^)(void))handler;
- (void)endBackgroundTask:(UIBackgroundTaskIdentifier)identifier;
@end
extern NSString* UIApplicationWillResignActiveNotification;
@interface UIApplicationShortcutItem : NSObject
@property(readonly) NSString* type;
@end
extern NSString* UIApplicationLaunchOptionsShortcutItemKey;
@interface NSString (FHTrackedSyntax)
- (NSString*)stringByAppendingPathComponent:(NSString*)component;
@end
@interface NSFileManager : NSObject
@property(class,readonly) NSFileManager* defaultManager;
- (BOOL)fileExistsAtPath:(NSString*)path;
@end
@interface NSData (FHTrackedSyntax)
+ (instancetype)dataWithContentsOfFile:(NSString*)path;
@end
@interface NSUserDefaults (FHTrackedSyntax)
- (id)objectForKey:(NSString*)key;
- (void)removeObjectForKey:(NSString*)key;
@end
@interface NSDate : NSObject
@property(class,readonly) NSDate* date;
@end
@interface NSLocale : NSObject
+ (instancetype)localeWithLocaleIdentifier:(NSString*)identifier;
@end
@interface NSDateFormatter : NSObject
@property(copy) NSString* dateFormat;
@property(strong) NSLocale* locale;
- (NSString*)stringFromDate:(NSDate*)date;
@end
constexpr uint64_t NSEC_PER_SEC = 1000000000ULL;
uint64_t dispatch_time(uint64_t, int64_t);
void dispatch_after(uint64_t, dispatch_queue_t, void (^)(void));
// Row 762i, continuation 3 (the Custom viewer, Sources/Text.h's FHText, the viewer profiles file): the names
// Text.h, ViewerSettings.mm and CustomViewerPage.mm call. Authored doubles, not Apple's SDK.
@interface NSBundle (FHCustomViewerSyntax)
- (NSString*)localizedStringForKey:(NSString*)key value:(NSString*)value table:(NSString*)table;
- (NSString*)pathForResource:(NSString*)name ofType:(NSString*)type;
+ (instancetype)bundleWithPath:(NSString*)path;
@end
@interface NSData (FHCustomViewerSyntax)
+ (instancetype)dataWithBytes:(const void*)bytes length:(NSUInteger)length;
- (BOOL)writeToFile:(NSString*)path atomically:(BOOL)atomically;
@end
@interface UIAlertController (FHCustomViewerSyntax)
@property(copy) NSString* message;
@end
@interface UIColor (FHCustomViewerSyntax)
+ (UIColor*)colorWithRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha;
@end
@interface NSSet<ObjectType> : NSObject <NSFastEnumeration>
@property(readonly) ObjectType anyObject;
@end
@interface UITouch : NSObject
- (CGPoint)locationInView:(UIView*)view;
@end
@interface NSCharacterSet (FHCustomViewerSyntax)
@property(class,readonly) NSCharacterSet* whitespaceAndNewlineCharacterSet;
@end
@interface NSString (FHCustomViewerSyntax)
- (NSString*)stringByTrimmingCharactersInSet:(NSCharacterSet*)set;
@end
enum { UIAlertActionStyleDestructive = 2 };
// Row 762i, continuation 4 (the profiles file read with a bound, the save's own error, the side the phone is turned to):
// the names ViewerSettings.mm and Desktop.mm call. Authored doubles, not Apple's SDK.
@interface NSFileHandle : NSObject
+ (instancetype)fileHandleForReadingAtPath:(NSString*)path;
- (NSData*)readDataOfLength:(NSUInteger)length;
- (void)closeFile;
@end
@interface NSNumber (FHCustomViewerSyntax)
+ (NSNumber*)numberWithLongLong:(long long)value;
+ (NSNumber*)numberWithUnsignedLong:(unsigned long)value;
@end
@interface NSArray<ObjectType> (FHCustomViewerSyntax)
- (NSString*)componentsJoinedByString:(NSString*)separator;
@end
using NSDataWritingOptions = NSUInteger;
enum : NSUInteger { NSDataWritingAtomic = 1 };
@interface NSData (FHCustomViewerSyntax4)
- (BOOL)writeToFile:(NSString*)path options:(NSDataWritingOptions)options error:(NSError**)error;
@end
@interface NSError (FHCustomViewerSyntax)
@property(readonly,copy) NSString* localizedDescription;
@end
constexpr UIInterfaceOrientationMask UIInterfaceOrientationMaskLandscapeLeft = 16, UIInterfaceOrientationMaskLandscapeRight = 8;
// Round 5: the profiles file read through its attributes and an error-returning read, a set of listed names, and the
// orientations asked again when the desktop is shown (SDK names: NSFileManager, NSData, NSMutableSet, UIViewController).
extern NSString* const NSFileType;
extern NSString* const NSFileTypeDirectory;
extern NSString* const NSFileTypeRegular;
extern NSString* const NSFileSize;
@interface NSFileManager (FHRound5Syntax)
- (NSDictionary<NSString*, id>*)attributesOfItemAtPath:(NSString*)path error:(NSError**)error;
@end
@interface NSData (FHRound5Syntax)
+ (instancetype)dataWithContentsOfFile:(NSString*)path options:(NSUInteger)options error:(NSError**)error;
@end
@interface NSNumber (FHRound5Syntax)
@property(readonly) unsigned long long unsignedLongLongValue;
@end
@interface NSMutableSet<ObjectType> : NSSet<ObjectType>
+ (instancetype)set;
- (BOOL)containsObject:(ObjectType)object;
- (void)addObject:(ObjectType)object;
@end
@interface UIViewController (FHRound5Syntax)
- (void)setNeedsUpdateOfSupportedInterfaceOrientations;
@end
// Round 6: the Custom viewer's page reads every touch itself, shows a button pressed, and holds the navigation's back
// gestures off while it is shown (SDK names: UIControl's highlighted, UIGestureRecognizer's enabled, UINavigationController's
// interactivePopGestureRecognizer, NSObject's respondsToSelector: and valueForKey:).
@interface UIButton (FHRound6Syntax)
@property BOOL highlighted;
@end
@interface UIGestureRecognizer (FHRound6Syntax)
@property BOOL enabled;
@end
@interface UINavigationController (FHRound6Syntax)
@property(readonly) UIGestureRecognizer* interactivePopGestureRecognizer;
@end
@interface NSObject (FHRound6Syntax)
- (BOOL)respondsToSelector:(SEL)selector;
- (id)valueForKey:(NSString*)key;
@end
SEL NSSelectorFromString(NSString* name);
// Round 7: the menu sets the screen's brightness (SDK name: UIScreen's brightness, settable, 0 to 1).
@interface UIScreen (FHRound7Syntax)
@property CGFloat brightness;
@end
@interface NSNumber (FHRound7Syntax)
+ (NSNumber*)numberWithInt:(int)value;
@end
// Continuation 18: a service by its name, and why a search did not start (SDK names: NSNetService's name,
// NSNetServicesErrorCode, NSNumber's intValue).
@interface NSNetService (FHRound18Syntax)
@property(readonly) NSString* name;
@end
extern NSString* const NSNetServicesErrorCode;
@interface NSNumber (FHRound18Syntax)
@property(readonly) int intValue;
@end
// Continuation 19, the look: colours and marks of the asset catalog, system symbols, a view's layer (SDK names).
@interface UIColor (FHLookSyntax)
+ (UIColor*)colorNamed:(NSString*)name;
@property(class,readonly) UIColor* labelColor;
@property(readonly) void* CGColor;
@end
@interface UIImage : NSObject
+ (UIImage*)systemImageNamed:(NSString*)name;
+ (UIImage*)imageNamed:(NSString*)name;
@end
@interface CALayer : NSObject
@property CGFloat cornerRadius;
@property CGFloat borderWidth;
@property void* borderColor;
@end
@interface UIView (FHLookSyntax)
@property(readonly) CALayer* layer;
@property BOOL clipsToBounds;
@property(strong) UIColor* tintColor;
@end
// Continuation 19, step 2: the Computers page and the app's root (SDK names). Values carry no promise.
struct UIEdgeInsets { CGFloat top, left, bottom, right; };
CGPoint CGPointMake(CGFloat, CGFloat);
typedef struct CGColor* CGColorRef;
enum { UIControlEventValueChanged = 4096, UIViewAutoresizingFlexibleTopMargin = 8 };
constexpr UIInterfaceOrientationMask UIInterfaceOrientationMaskAllButUpsideDown = 26;
using UITableViewCellAccessoryType = NSInteger;
enum { UITableViewCellAccessoryNone, UITableViewCellAccessoryDisclosureIndicator, UITableViewCellAccessoryCheckmark = 3 };
enum { UITableViewCellSelectionStyleNone };
constexpr UITableViewStyle UITableViewStyleInsetGrouped = 2;
@class UITraitCollection;
@interface UITraitCollection : NSObject @end
@interface UIColor (FHPageSyntax)
@property(class,readonly) UIColor* systemGroupedBackgroundColor;
@property(class,readonly) UIColor* secondarySystemGroupedBackgroundColor;
- (UIColor*)resolvedColorWithTraitCollection:(UITraitCollection*)traits;
@end
using UIFontTextStyle = NSString*;
extern UIFontTextStyle const UIFontTextStyleHeadline;
extern UIFontTextStyle const UIFontTextStyleSubheadline;
@interface UIFont (FHPageSyntax)
+ (UIFont*)preferredFontForTextStyle:(UIFontTextStyle)style;
@end
@interface UIView (FHPageSyntax)
@property(readonly) UIEdgeInsets safeAreaInsets;
@property(readonly) UITraitCollection* traitCollection;
@property(readonly,copy) NSArray<UIView*>* subviews;
- (CGSize)sizeThatFits:(CGSize)size;
- (void)traitCollectionDidChange:(UITraitCollection*)before;
@end
@interface CALayer (FHPageSyntax)
@property CGRect frame;
+ (instancetype)layer;
- (void)insertSublayer:(CALayer*)layer atIndex:(unsigned)index;
@end
@interface CAGradientLayer : CALayer
@property(copy) NSArray* colors;
@property CGPoint startPoint;
@property CGPoint endPoint;
@end
@protocol UIContentConfiguration <NSObject> @end
using UIListContentTextTransform = NSInteger;
enum { UIListContentTextTransformNone };
@interface UIListContentTextProperties : NSObject
@property(strong) UIFont* font;
@property(strong) UIColor* color;
@property UIListContentTextTransform transform;
@end
@interface UIListContentImageProperties : NSObject
@property(strong) UIColor* tintColor;
@end
@interface UIListContentConfiguration : NSObject <UIContentConfiguration>
+ (instancetype)subtitleCellConfiguration;
+ (instancetype)groupedHeaderConfiguration;
+ (instancetype)groupedFooterConfiguration;
@property(strong) UIImage* image;
@property(copy) NSString* text;
@property(copy) NSString* secondaryText;
@property(readonly) UIListContentTextProperties* textProperties;
@property(readonly) UIListContentTextProperties* secondaryTextProperties;
@property(readonly) UIListContentImageProperties* imageProperties;
@end
@interface UIBackgroundConfiguration : NSObject
+ (instancetype)listGroupedCellConfiguration;
@property(strong) UIView* customView;
@property CGFloat cornerRadius;
@property(strong) UIColor* backgroundColor;
@property(strong) UIColor* strokeColor;
@property CGFloat strokeWidth;
@end
@interface UITableViewCell (FHPageSyntax)
@property(copy) id<UIContentConfiguration> contentConfiguration;
@property(copy) UIBackgroundConfiguration* backgroundConfiguration;
@property UITableViewCellAccessoryType accessoryType;
@property(strong) UIView* accessoryView;
@property NSInteger selectionStyle;
@end
@interface UITableViewHeaderFooterView : UIView
- (instancetype)initWithReuseIdentifier:(NSString*)identifier;
@property(copy) id<UIContentConfiguration> contentConfiguration;
@end
@interface UIActivityIndicatorView : UIView
- (instancetype)initWithActivityIndicatorStyle:(NSInteger)style;
- (void)startAnimating;
@end
enum { UIActivityIndicatorViewStyleMedium = 100 };
@interface UIProgressView : UIView
@property float progress;
@end
@interface UIControl : UIView
- (void)addTarget:(id)target action:(SEL)selector forControlEvents:(NSUInteger)events;
@end
// Continuation 19, step 3: the menu and the cards in the viewer.
constexpr CGFloat UIFontWeightSemibold = 0.3;
@interface UIFont (FHViewerSyntax)
+ (UIFont*)systemFontOfSize:(CGFloat)size weight:(CGFloat)weight;
@end
@interface NSString (FHViewerSyntax)
- (NSString*)stringByAppendingString:(NSString*)more;
@end
enum { UIViewContentModeScaleAspectFit = 1, NSTextAlignmentNatural = 4 };
@interface UIView (FHViewerSyntax)
@property NSInteger contentMode;
@end
@interface UIImageView : UIView
- (instancetype)initWithImage:(UIImage*)image;
@property(strong) UIImage* image;
@end
using NSAttributedStringKey = NSString*;
extern NSAttributedStringKey const NSFontAttributeName;
extern NSAttributedStringKey const NSForegroundColorAttributeName;
@interface NSAttributedString : NSObject
- (instancetype)initWithString:(NSString*)text attributes:(NSDictionary*)attributes;
@end
@interface NSMutableAttributedString : NSAttributedString
- (void)appendAttributedString:(NSAttributedString*)more;
@end
@interface UILabel (FHViewerSyntax)
@property(copy) NSAttributedString* attributedText;
@end
@interface UISegmentedControl : UIControl
- (instancetype)initWithItems:(NSArray*)items;
@property NSInteger selectedSegmentIndex;
@end
@interface UIRefreshControl : UIControl
- (void)endRefreshing;
@end
using UIButtonConfigurationCornerStyle = NSInteger;
enum { UIButtonConfigurationCornerStyleLarge = 3 };
@interface UIButtonConfiguration : NSObject
+ (instancetype)filledButtonConfiguration;
+ (instancetype)grayButtonConfiguration;
@property(copy) NSString* title;
@property(strong) UIImage* image;
@property CGFloat imagePadding;
@property UIButtonConfigurationCornerStyle cornerStyle;
@property(strong) UIColor* baseBackgroundColor;
@property(strong) UIColor* baseForegroundColor;
@end
@interface UIButton (FHPageSyntax)
@property(copy) UIButtonConfiguration* configuration;
@end
@protocol UITableViewDataSource @end
@protocol UITableViewDelegate @end
@interface UITableView (FHPageSyntax)
- (instancetype)initWithFrame:(CGRect)frame style:(UITableViewStyle)style;
@property(weak) id<UITableViewDataSource> dataSource;
@property(weak) id<UITableViewDelegate> delegate;
@property(strong) UIRefreshControl* refreshControl;
- (void)deselectRowAtIndexPath:(NSIndexPath*)path animated:(BOOL)animated;
@end
@interface NSIndexPath (FHPageSyntax)
@property(readonly) NSInteger section;
@end
@interface UINavigationItem (FHPageSyntax)
@property(strong) UIBarButtonItem* rightBarButtonItem;
@end
@interface UINavigationBar : UIView
@property BOOL prefersLargeTitles;
@end
@interface UINavigationController (FHPageSyntax)
@property(readonly) UINavigationBar* navigationBar;
@end
@interface UIWindowSceneGeometryPreferences : NSObject @end
@interface UIWindowSceneGeometryPreferencesIOS : UIWindowSceneGeometryPreferences
- (instancetype)initWithInterfaceOrientations:(UIInterfaceOrientationMask)orientations;
@end
@interface UIWindowScene (FHPageSyntax)
- (void)requestGeometryUpdateWithPreferences:(UIWindowSceneGeometryPreferences*)preferences errorHandler:(void (^)(NSError*))handler;
@end
extern NSString* UIApplicationLaunchOptionsURLKey;
// Continuation 19, step 4: the Viewer and Codec sheets.
extern UIFontTextStyle const UIFontTextStyleBody;
constexpr CGFloat UITableViewAutomaticDimension = -1;
enum { UITextFieldViewModeWhileEditing = 1 };
@interface NSNotificationCenter (FHSheetSyntax)
- (void)postNotificationName:(NSString*)name object:(id)object;
@end
@interface UIFont (FHSheetSyntax)
@property(readonly) CGFloat lineHeight;
@end
@interface UITextField (FHSheetSyntax)
@property(strong) UIFont* font;
@property(copy) NSString* accessibilityLabel;
@property BOOL adjustsFontForContentSizeCategory;
@property NSInteger clearButtonMode;
@end
@interface UITableView (FHSheetSyntax)
@property(strong) UIView* tableFooterView;
@end
@interface UITableViewCell (FHSheetSyntax)
@property(readonly) UIView* contentView;
@end
@interface UINavigationItem (FHSheetSyntax)
@property(copy) NSString* backButtonTitle;
@end
@interface UISheetPresentationControllerDetent : NSObject
@property(class,readonly) UISheetPresentationControllerDetent* mediumDetent;
@property(class,readonly) UISheetPresentationControllerDetent* largeDetent;
@end
@interface UISheetPresentationController : NSObject
@property(copy) NSArray<UISheetPresentationControllerDetent*>* detents;
@property BOOL prefersGrabberVisible;
@end
@interface UIViewController (FHSheetSyntax)
@property(readonly) UISheetPresentationController* sheetPresentationController;
@end
@interface UINavigationController (FHSheetSyntax)
- (instancetype)initWithRootViewController:(UIViewController*)page;
@end
// Continuation 19, step 5: the desktop's own cards.
@interface UIActivityIndicatorView (FHCardSyntax)
@property(strong) UIColor* color;
@property BOOL hidesWhenStopped;
- (void)stopAnimating;
@end
@interface UIButton (FHCardSyntax)
- (void)setTitleColor:(UIColor*)color forState:(NSUInteger)state;
@end
