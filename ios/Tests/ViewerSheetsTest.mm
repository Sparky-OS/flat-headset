// SPDX-License-Identifier: GPL-3.0-or-later
// Sources/ViewerSheets.mm and Sources/ViewerSettings.mm themselves, run on Linux as Tests/ComputersGlueTest.mm runs the Computers
// page: the rows a person touches in the Viewer and Codec sheets, and what is stored. Not here: how UIKit shows a sheet, the keyboard.
#include "ObjCRun/Kit.h"
#import "../Sources/CustomViewerPage.h"
#import "../Sources/PatternPage.h"
#import "../Sources/ViewerSettings.h"
#import "../Sources/ViewerSheets.h"
#include "../Session/SessionLog.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <cstring>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>
using namespace flatheadset;
// The phone it runs on.
static const char* machine="iPhone10,5";
extern "C" int uname(struct utsname* u) noexcept {std::memset(u,0,sizeof(*u));std::strcpy(u->machine,machine);return 0;}
static custom::Geometry begun;static std::string begunName;static void (^savedAs)(NSString*)=nil;
@implementation FHCustomViewerController
- (instancetype)initWithGeometry:(const custom::Geometry&)g name:(NSString*)n saved:(void (^)(NSString*))s {begun=g;begunName=kit::str(n);savedAs=s;return self;}
@end
@implementation FHPatternController
@end
@interface NSObject (FHSheetTest)
- (NSInteger)numberOfSectionsInTableView:(UITableView*)v;
- (UIView*)tableView:(UITableView*)v viewForHeaderInSection:(NSInteger)s;
- (UIView*)tableView:(UITableView*)v viewForFooterInSection:(NSInteger)s;
- (NSInteger)tableView:(UITableView*)v numberOfRowsInSection:(NSInteger)s;
- (UITableViewCell*)tableView:(UITableView*)v cellForRowAtIndexPath:(NSIndexPath*)p;
- (CGFloat)tableView:(UITableView*)v heightForRowAtIndexPath:(NSIndexPath*)p;
- (void)tableView:(UITableView*)v didSelectRowAtIndexPath:(NSIndexPath*)p;
@end
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());std::fflush(stdout);if(!ok)++failures;}
int told=0;
struct Person {
    UIWindow* window=[UIWindow new];UINavigationController* pages=nil;UIViewController* list=nil;
    Person(){list=[UIViewController new];pages=[[UINavigationController alloc] initWithRootViewController:list];kit::show(list,window);}
    void shown(){if(sheet())@autoreleasepool {kit::show(sheet(),window);kit::show(page(),window);}kit::turn();}
    void viewer(){@autoreleasepool {FHOpenViewerSheet(list,^{++told;});}shown();}
    void codec(){@autoreleasepool {FHOpenCodecSheet(list,^{++told;});}shown();}
    UINavigationController* sheet(){return static_cast<UINavigationController*>(list.presentedViewController);}
    UITableViewController* page(){return static_cast<UITableViewController*>(sheet().topViewController);}
    struct Seen { kit::Cell cell;NSIndexPath* at; };
    std::vector<Seen> seen() {
        std::vector<Seen> all;
        @autoreleasepool {id p=page();UITableView* v=page().tableView;for(int s=0;s<[p numberOfSectionsInTableView:v];++s)for(int i=0;i<[p tableView:v numberOfRowsInSection:s];++i){NSIndexPath* at=kit::path(s,i);all.push_back({kit::read([p tableView:v cellForRowAtIndexPath:at]),at});}}
        return all;
    }
    std::string rows(){std::string all;for(const auto& s:seen())all+=(s.cell.check?"*":"")+s.cell.title+(s.cell.more?">":"")+"|";return all;}
    std::string marked(){std::string all;for(const auto& s:seen())if(s.cell.check)all+=s.cell.title+"|";return all;}
    std::string foot(int s){@autoreleasepool {return kit::read([(id)page() tableView:page().tableView viewForFooterInSection:s]).title;}}
    std::string head(int s){@autoreleasepool {return kit::read([(id)page() tableView:page().tableView viewForHeaderInSection:s]).title;}}
    void touch(const std::string& title){for(const auto& s:seen())if(s.cell.title==title){@autoreleasepool {[(id)page() tableView:page().tableView didSelectRowAtIndexPath:s.at];}shown();return;}check(false,"no row \""+title+"\"");}
    void done(){kit::act(page().navigationItem.rightBarButtonItem);}
    // The page of the link: its field, its button.
    UITextField* field(){@autoreleasepool {id p=page();UITableViewCell* c=[p tableView:page().tableView cellForRowAtIndexPath:kit::path(1,0)];return static_cast<UITextField*>(kit::find(c.contentView,UITextField.class));}}
    void use(){kit::press(kit::find(page().tableView.tableFooterView,UIButton.class));}
};
NSUserDefaults* prefs(){return NSUserDefaults.standardUserDefaults;}
std::string stored(){return std::to_string(static_cast<int>([prefs() integerForKey:@"viewer.mode"]))+":"+kit::str([prefs() stringForKey:@"viewer.qr"] ?: @"");}
const std::string Link="https://google.com/cardboard/cfg?p=CgZHb29nbGUSEkNhcmRib2FyZCBJL08gMjAxNR0rGBU9JQHegj0qEAAASEIAAEhCAABIQgAASEJYADUpXA89OggeZnc-Ej6aPlAAYAM";
}
int main() {
    char folder[]="/tmp/viewer-sheets-XXXXXX";if(!mkdtemp(folder))return 2;
    setenv("FH_DOCUMENTS",folder,1);const std::string file=std::string(folder)+"/"+custom::ProfilesName;
    SessionLog::shared().open(std::string(folder)+"/log.txt");
    [prefs() setInteger:0 forKey:@"viewer.mode"];
    {
        Person p;p.viewer();
        check(p.rows()=="*Uncorrected|Shinecon fitted (D)|Cardboard v1|Import viewer QR link>|Custom viewer…>|Test pattern>|","the Viewer sheet: every way the menu had, the one in use marked (got \""+p.rows()+"\")");
        check(p.head(0)=="Built-in viewers" && p.head(1)=="Saved custom viewers" && p.head(2).empty() && p.foot(0).empty() && p.foot(1).empty(),"   under their headings");
        told=0;p.touch("Shinecon fitted (D)");
        check(stored()=="1:" && told==1 && p.marked()=="Shinecon fitted (D)|" && p.sheet(),"the fitted viewer touched: in use at once, the page is told, the sheet stays");
        check(p.foot(0).find("Check the picture through your lenses.")!=std::string::npos,"   and what its fit is stands under the list (got \""+p.foot(0)+"\")");
        p.touch("Cardboard v1");check(stored()=="2:" && p.marked()=="Cardboard v1|" && p.foot(0).empty(),"Cardboard v1 touched: the same, without that note");
        p.touch("Uncorrected");check(stored()=="0:" && told==3,"uncorrected touched: the same");
        p.touch("Import viewer QR link");
        check(p.page().title.length && p.field().text.length==0,"the QR link: its own page, the field empty while no link is in use");
        p.field().text=@"";p.use();check(stored()=="0:" && p.seen().back().cell.image=="xmark.octagon.fill" && told==3,"   used with no link: said on the page, nothing stored");
        p.field().text=@"not a link";p.use();check(stored()=="0:" && p.seen().back().cell.image=="xmark.octagon.fill" && kit::str(p.field().text)=="not a link","   with something else: said, and what was typed stays");
        p.field().text=kit::ns(Link);p.use();check(stored()=="2:"+Link && told==4,"   with a viewer's link: in use (stored \""+stored()+"\")");
        check(p.marked()=="Import viewer QR link|" && p.seen()[3].cell.text=="Cardboard QR profile","   back in the list, its row marked");
        p.touch("Import viewer QR link");check(kit::str(p.field().text)==Link,"   opened again: the link in use stands in the field");
        check([(id)p.page() tableView:p.page().tableView heightForRowAtIndexPath:kit::path(1,0)]>=50,"   the field is high enough to touch");
        @autoreleasepool {[p.sheet() popViewControllerAnimated:NO];}
        // A link opened from another app while the sheet is there.
        [prefs() setInteger:0 forKey:@"viewer.mode"];told=0;kit::turn();
        @autoreleasepool {[FHViewerSettings importLink:kit::ns(Link) from:p.sheet() changed:nil];}
        check(kit::question()=="Use this scanned viewer profile for the next connection?" && stored().substr(0,1)=="0","a link from another app: asked first");
        kit::answer("Use this viewer");check(stored()=="2:"+Link && p.marked()=="Import viewer QR link|" && told==1,"   accepted: in use, and the sheet that is open marks it");
        @autoreleasepool {[FHViewerSettings importLink:@"nonsense" from:p.sheet() changed:nil];}
        check(kit::question().find("could not be verified")!=std::string::npos && stored()=="2:"+Link,"   a link that is no viewer: said, nothing changed");
        machine="iPhone99,9";[prefs() setInteger:0 forKey:@"viewer.mode"];told=0;kit::question()="";p.touch("Cardboard v1");machine="iPhone10,5";
        check(stored().substr(0,1)=="0" && told==0 && kit::question().find("could not be verified")!=std::string::npos,"a phone whose screen's size this version does not know: the Cardboard is refused, with the reason, and the one in use stays");
        kit::answer("Go back");@autoreleasepool {[p.page() dismissViewControllerAnimated:NO completion:nil];}
        p.done();check(!p.sheet() && p.pages.topViewController==p.list,"Done: the sheet goes");
    }
    {
        Person p;p.viewer();p.touch("Test pattern");check(!p.sheet() && [p.pages.topViewController isKindOfClass:FHPatternController.class],"the test pattern: the sheet goes, the pattern opens over the list");
    }
    {   // The Custom viewer: no profile, then two saved, one in use.
        [prefs() setInteger:0 forKey:@"viewer.mode"];Person p;p.viewer();p.touch("Custom viewer…");
        check(!p.sheet() && [p.pages.topViewController isKindOfClass:FHCustomViewerController.class] && begunName.empty() && begun.panelWidth==1920 && begun.panelHeight==1080,"a new Custom viewer: its page, from the whole panel");
        custom::Profile mine{};mine.viewer="Mine";mine.phone=kit::str(FHViewerSettings.phoneModel);mine.geometry=begun;mine.orientation=[FHViewerSettings orientationOf:p.window];
        custom::Profile hers=mine;hers.viewer="Hers";hers.geometry.middle+=4;BOOL replaced=NO;NSString* error=nil;
        check([FHViewerSettings saveProfile:mine replaced:&replaced error:&error] && [FHViewerSettings saveProfile:hers replaced:&replaced error:&error],"   two are saved"+(error?": "+kit::str(error):std::string()));
        told=0;savedAs(@"Mine");check(stored()=="3:Mine" && told>0,"   the saved one is in use, and the page is told");
        Person q;q.viewer();check(q.rows().find("*Mine|Hers|Custom viewer…>|")!=std::string::npos,"both are listed, the one in use marked (got \""+q.rows()+"\")");
        q.touch("Hers");check(stored()=="3:Hers" && q.marked()=="Hers|","   the other touched: in use");
        q.touch("Custom viewer…");check(begunName=="Hers" && begun.middle==hers.geometry.middle,"   the page starts from the one in use");
    }
    {   // The person's file cannot be read: said in the sheet, the built-in viewers stay.
        {std::ofstream f(file);f<<"{ no";}
        Person p;p.viewer();check(p.foot(1).find(custom::ProfilesName)!=std::string::npos && p.marked()=="Hers|","the profiles file cannot be read: said under the saved viewers, the one in use still marked (got \""+p.foot(1)+"\")");
        p.touch("Uncorrected");check(stored()=="0:","   a built-in viewer can be chosen");
        std::ifstream f(file);std::string text;std::getline(f,text);check(text=="{ no","   and the file is as it was");
    }
    {
        Person p;p.codec();check(p.rows()=="*Automatic (HEVC when possible)|Use HEVC|Use H.264|" && p.foot(0)=="Applies to the next desktop you catch.","the Codec sheet: the three ways, Automatic in use, and when a choice counts (got \""+p.rows()+"\")");
        told=0;p.touch("Use HEVC");check(FHViewerSettings.codec==HeadsetVideo::Codec::Hevc && p.marked()=="Use HEVC|" && told==1 && p.sheet(),"HEVC touched: in use at once, the page is told, the sheet stays");
        p.touch("Use H.264");check(FHViewerSettings.codec==HeadsetVideo::Codec::H264,"H.264 touched: in use");
        p.touch("Automatic (HEVC when possible)");check(FHViewerSettings.codec==HeadsetVideo::Codec::Automatic,"Automatic again");
        p.done();check(!p.sheet(),"Done: the sheet goes");
    }
    unlink(file.c_str());unlink((std::string(folder)+"/log.txt").c_str());rmdir(folder);
    std::printf("%s\n",failures?(std::to_string(failures)+" checks failed").c_str():"viewer sheets: all checks passed");return failures?1:0;
}
