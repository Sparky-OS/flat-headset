// SPDX-License-Identifier: GPL-3.0-or-later
#import "ViewerSheets.h"
#import "CustomViewerPage.h"
#import "Look.h"
#import "PatternPage.h"
#import "Text.h"
#import "ViewerSettings.h"
#include "ViewerMenu.hpp"
using namespace flatheadset;
static void openSheet(UITableViewController* page,NSString* title,UIViewController* parent,NSArray<UISheetPresentationControllerDetent*>* heights) {
    page.title=title;page.navigationItem.rightBarButtonItem=[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemDone target:page action:@selector(done)];
    UINavigationController* sheet=[[UINavigationController alloc] initWithRootViewController:page];
    sheet.sheetPresentationController.detents=heights;sheet.sheetPresentationController.prefersGrabberVisible=YES;
    [parent presentViewController:sheet animated:YES completion:nil];
}
static UITableViewCell* choice(NSString* symbol,NSString* title,NSString* text,BOOL chosen) {
    UITableViewCell* cell=FHCell(FHSymbol(symbol),FHColor(chosen?@"AccentColor":@"SecondaryText"),title,text);
    cell.accessoryType=chosen?UITableViewCellAccessoryCheckmark:UITableViewCellAccessoryNone;return cell;
}
// The link of a viewer's QR code, pasted.
@interface FHViewerLinkPage : UITableViewController
@property(nonatomic,weak) UIWindow* window;
@end
@implementation FHViewerLinkPage {UITextField* _link;UIButton* _use;BOOL _refused;}
- (void)viewDidLoad {
    [super viewDidLoad];
    self.title=NSLocalizedString(@"viewer_import",nil);
    _link=[[UITextField alloc] init];_link.text=FHViewerSettings.link;_link.accessibilityLabel=self.title;
    _link.font=[UIFont preferredFontForTextStyle:UIFontTextStyleBody];_link.adjustsFontForContentSizeCategory=YES;_link.clearButtonMode=UITextFieldViewModeWhileEditing;
    _link.autocorrectionType=UITextAutocorrectionTypeNo;_link.autocapitalizationType=UITextAutocapitalizationTypeNone;_link.keyboardType=UIKeyboardTypeURL;
    _use=[UIButton buttonWithType:UIButtonTypeSystem];_use.configuration=FHFootButton(NSLocalizedString(@"viewer_use",nil),nil,NO);
    [_use addTarget:self action:@selector(use) forControlEvents:UIControlEventTouchUpInside];
    UIView* foot=[[UIView alloc] initWithFrame:CGRectZero];[foot addSubview:_use];self.tableView.tableFooterView=foot;
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    UIView* foot=self.tableView.tableFooterView;const CGFloat width=self.tableView.bounds.size.width-40,height=std::max<CGFloat>(50,[_use sizeThatFits:CGSizeMake(width,CGFLOAT_MAX)].height);
    _use.frame=CGRectMake(20,12,width,height);
    if(foot.frame.size.height!=height+24){foot.frame=CGRectMake(0,0,width+40,height+24);self.tableView.tableFooterView=foot;} // Set again, or the table keeps the height it had.
}
- (void)use {
    _refused=!_link.text.length || ![FHViewerSettings use:static_cast<NSInteger>(LensMode::Cardboard) link:_link.text on:self.window.screen]; // Without a link it would be the Cardboard v1.
    if(_refused)[self.tableView reloadData];else [self.navigationController popViewControllerAnimated:YES];
}
- (NSInteger)numberOfSectionsInTableView:(UITableView*)v {return _refused?3:2;}
- (NSInteger)tableView:(UITableView*)v numberOfRowsInSection:(NSInteger)s {return 1;}
- (CGFloat)tableView:(UITableView*)v heightForRowAtIndexPath:(NSIndexPath*)p {return p.section==1?std::max<CGFloat>(50,_link.font.lineHeight+24):UITableViewAutomaticDimension;}
- (UITableViewCell*)tableView:(UITableView*)v cellForRowAtIndexPath:(NSIndexPath*)p {
    if(p.section==0)return FHCard(FHSymbol(@"qrcode"),FHColor(@"AccentColor"),nil,NSLocalizedString(@"viewer_qr_hint",nil),NO);
    if(p.section==2)return FHCard(FHSymbol(@"xmark.octagon.fill"),FHColor(@"ErrorText"),NSLocalizedString(@"viewer_invalid",nil),nil,YES);
    UITableViewCell* cell=[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:nil];cell.selectionStyle=UITableViewCellSelectionStyleNone;
    const CGRect all=cell.contentView.bounds;_link.frame=CGRectMake(16,0,all.size.width-32,all.size.height);
    _link.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;[cell.contentView addSubview:_link];return cell;
}
@end
@interface FHViewerSheet : UITableViewController
@property(nonatomic,weak) UIViewController* parent;
@property(nonatomic,copy) void (^changed)(void);
@end
@implementation FHViewerSheet {ViewerMenu _menu;custom::ProfileFile _file;NSString *_unreadable,*_skipped;}
- (void)viewDidLoad {
    [super viewDidLoad];
    self.navigationItem.backButtonTitle=NSLocalizedString(@"decoder_go_back",nil);
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(chosen) name:FHViewerChosen object:nil];
    [self read];
}
- (void)dealloc {[NSNotificationCenter.defaultCenter removeObserver:self];}
- (void)done {[self dismissViewControllerAnimated:YES completion:nil];}
- (void)read {NSString* unreadable=nil;_file=[FHViewerSettings profileFileOrError:&unreadable];_unreadable=unreadable;_skipped=[FHViewerSettings skippedSentence:_file];_menu=[FHViewerSettings menuOf:_file on:self.parent.view.window.screen];}
- (void)chosen {[self read];[self.tableView reloadData];if(self.changed)self.changed();}
- (const std::vector<ViewerRow>&)rows:(NSInteger)s {return s==0?_menu.builtIn:s==1?_menu.saved:_menu.more;}
- (NSInteger)numberOfSectionsInTableView:(UITableView*)v {return 3;}
- (NSInteger)tableView:(UITableView*)v numberOfRowsInSection:(NSInteger)s {return static_cast<NSInteger>([self rows:s].size());}
- (UIView*)tableView:(UITableView*)v viewForHeaderInSection:(NSInteger)s {return s==0?FHHeading(FHText(@"viewers_built_in"),NO):s==1?FHHeading(FHText(@"viewers_saved"),NO):nil;}
// What cannot be read of the person's file is said here, under the list it is missing from.
- (UIView*)tableView:(UITableView*)v viewForFooterInSection:(NSInteger)s {
    NSString* text=s==0?(_menu.fitNote?[FHViewerSettings fitNoteOn:self.parent.view.window.screen]:nil):s==1?(_unreadable ?: _skipped):nil;
    return text?FHHeading(text,YES):nil;
}
- (UITableViewCell*)tableView:(UITableView*)v cellForRowAtIndexPath:(NSIndexPath*)p {
    const auto& row=[self rows:p.section][static_cast<std::size_t>(p.row)];UITableViewCell* cell=nil;
    switch(row.kind) {
        case ViewerRow::Kind::Uncorrected:return choice(@"rectangle.split.2x1",NSLocalizedString(@"viewer_none",nil),nil,row.chosen);
        case ViewerRow::Kind::Fitted:return choice(@"eyeglasses",NSLocalizedString(@"viewer_fitted",nil),nil,row.chosen);
        case ViewerRow::Kind::CardboardOne:return choice(@"eyeglasses",NSLocalizedString(@"viewer_v_one",nil),nil,row.chosen);
        case ViewerRow::Kind::Saved:return choice(@"slider.horizontal.3",@(row.name.c_str()) ?: @"?",nil,row.chosen);
        case ViewerRow::Kind::Import:cell=choice(@"qrcode",NSLocalizedString(@"viewer_import",nil),row.chosen?NSLocalizedString(@"viewer_qr",nil):nil,row.chosen);break;
        case ViewerRow::Kind::New:cell=choice(@"plus.circle.fill",FHText(@"viewer_custom"),nil,NO);break;
        case ViewerRow::Kind::Pattern:cell=choice(@"checkerboard.rectangle",FHText(@"test_pattern"),nil,NO);break;
    }
    if(!row.chosen)cell.accessoryType=UITableViewCellAccessoryDisclosureIndicator;
    return cell;
}
- (void)tableView:(UITableView*)v didSelectRowAtIndexPath:(NSIndexPath*)p {
    [v deselectRowAtIndexPath:p animated:YES];const auto row=[self rows:p.section][static_cast<std::size_t>(p.row)];
    switch(row.kind) {
        case ViewerRow::Kind::Uncorrected:return [self use:LensMode::None];
        case ViewerRow::Kind::Fitted:return [self use:LensMode::ShineconFitD];
        case ViewerRow::Kind::CardboardOne:return [self use:LensMode::Cardboard];
        case ViewerRow::Kind::Saved:return [FHViewerSettings useCustom:@(row.name.c_str())];
        case ViewerRow::Kind::Import:{FHViewerLinkPage* page=[[FHViewerLinkPage alloc] initWithStyle:UITableViewStyleInsetGrouped];page.window=self.parent.view.window;[self.navigationController pushViewController:page animated:YES];return;}
        case ViewerRow::Kind::New:return [self leaveFor:[FHViewerSettings customPageFrom:_file in:self.parent.view.window saved:self.changed]];
        case ViewerRow::Kind::Pattern:return [self leaveFor:[FHPatternController new]];
    }
}
- (void)use:(LensMode)mode {if(![FHViewerSettings use:static_cast<NSInteger>(mode) link:@"" on:self.parent.view.window.screen])[FHViewerSettings showFailureFrom:self];}
// These pages take the whole screen, so they open where the sheet was opened from, once it is gone.
- (void)leaveFor:(UIViewController*)page {
    UINavigationController* pages=self.parent.navigationController;
    [self dismissViewControllerAnimated:YES completion:^{[pages pushViewController:page animated:YES];}];
}
@end
@interface FHCodecSheet : UITableViewController
@property(nonatomic,copy) void (^changed)(void);
@end
@implementation FHCodecSheet
static const HeadsetVideo::Codec Codecs[]={HeadsetVideo::Codec::Automatic,HeadsetVideo::Codec::Hevc,HeadsetVideo::Codec::H264};
- (void)done {[self dismissViewControllerAnimated:YES completion:nil];}
- (NSInteger)numberOfSectionsInTableView:(UITableView*)v {return 1;}
- (NSInteger)tableView:(UITableView*)v numberOfRowsInSection:(NSInteger)s {return 3;}
- (UIView*)tableView:(UITableView*)v viewForFooterInSection:(NSInteger)s {return FHHeading(FHText(@"codec_next"),YES);}
- (UITableViewCell*)tableView:(UITableView*)v cellForRowAtIndexPath:(NSIndexPath*)p {
    NSString* names[]={NSLocalizedString(@"codec_automatic",nil),NSLocalizedString(@"headset_hevc",nil),NSLocalizedString(@"headset_use_h264",nil)};
    return choice(@"film",names[p.row],nil,FHViewerSettings.codec==Codecs[p.row]);
}
- (void)tableView:(UITableView*)v didSelectRowAtIndexPath:(NSIndexPath*)p {
    [v deselectRowAtIndexPath:p animated:YES];[FHViewerSettings useCodec:Codecs[p.row]];[v reloadData];if(self.changed)self.changed();
}
@end
void FHOpenViewerSheet(UIViewController* parent,void (^changed)(void)) {
    FHViewerSheet* page=[[FHViewerSheet alloc] initWithStyle:UITableViewStyleInsetGrouped];page.parent=parent;page.changed=changed;
    openSheet(page,NSLocalizedString(@"viewer_title",nil),parent,@[UISheetPresentationControllerDetent.largeDetent]);
}
void FHOpenCodecSheet(UIViewController* parent,void (^changed)(void)) {
    FHCodecSheet* page=[[FHCodecSheet alloc] initWithStyle:UITableViewStyleInsetGrouped];page.changed=changed;
    openSheet(page,FHText(@"codec_title"),parent,@[UISheetPresentationControllerDetent.mediumDetent,UISheetPresentationControllerDetent.largeDetent]);
}
