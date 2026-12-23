// SPDX-License-Identifier: GPL-3.0-or-later
#import "Look.h"
#import <QuartzCore/QuartzCore.h>
// The ground of a mode's card.
@interface FHModeGround : UIView
- (instancetype)initTracked:(BOOL)tracked;
@end
@implementation FHModeGround {BOOL _tracked;UIView* _stripe;CAGradientLayer* _hero;}
- (instancetype)initTracked:(BOOL)tracked {
    self=[super initWithFrame:CGRectZero];if(!self)return nil;
    _tracked=tracked;self.clipsToBounds=YES;self.layer.cornerRadius=12;
    if(tracked){_hero=[CAGradientLayer layer];_hero.startPoint=CGPointMake(0,0);_hero.endPoint=CGPointMake(1,1);[self.layer insertSublayer:_hero atIndex:0];self.layer.borderWidth=1.5;}
    else {self.backgroundColor=UIColor.secondarySystemGroupedBackgroundColor;_stripe=[[UIView alloc] initWithFrame:CGRectZero];_stripe.backgroundColor=FHColor(@"AccentColor");[self addSubview:_stripe];}
    return self;
}
// A layer's colours do not follow light and dark by themselves: they are read again whenever the view is laid out.
- (void)traitCollectionDidChange:(UITraitCollection*)before {[super traitCollectionDidChange:before];[self setNeedsLayout];}
- (void)layoutSubviews {
    [super layoutSubviews];_stripe.frame=CGRectMake(0,0,4,self.bounds.size.height);_hero.frame=self.bounds;
    const auto now=[&](NSString* name){return (__bridge id)[FHColor(name) resolvedColorWithTraitCollection:self.traitCollection].CGColor;};
    _hero.colors=@[now(@"VRHeroTop"),now(@"VRHeroBottom")];if(_tracked)self.layer.borderColor=(__bridge CGColorRef)now(@"VRHeroBorder");
}
@end
static UITableViewCell* cellOf(UIListContentConfiguration* content,UIImage* image,UIColor* tint,NSString* title,NSString* text) {
    UITableViewCell* cell=[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:nil];
    content.image=image;content.imageProperties.tintColor=tint;
    content.text=title;content.secondaryText=text;
    content.textProperties.font=[UIFont preferredFontForTextStyle:UIFontTextStyleHeadline];
    content.secondaryTextProperties.font=[UIFont preferredFontForTextStyle:UIFontTextStyleSubheadline];
    cell.contentConfiguration=content;return cell;
}
UITableViewCell* FHCell(UIImage* image,UIColor* tint,NSString* title,NSString* text) {
    UIListContentConfiguration* content=[UIListContentConfiguration subtitleCellConfiguration];
    content.secondaryTextProperties.color=FHColor(@"SecondaryText");return cellOf(content,image,tint,title,text);
}
UITableViewCell* FHCard(UIImage* image,UIColor* tint,NSString* title,NSString* text,BOOL failure) {
    UITableViewCell* cell=FHCell(image,tint,title,text);cell.selectionStyle=UITableViewCellSelectionStyleNone;
    if(!failure)return cell;
    UIBackgroundConfiguration* ground=[UIBackgroundConfiguration listGroupedCellConfiguration];
    UIListContentConfiguration* content=(UIListContentConfiguration*)cell.contentConfiguration;content.textProperties.color=FHColor(@"ErrorText");cell.contentConfiguration=content;
    ground.backgroundColor=FHColor(@"ErrorSurface");ground.strokeColor=FHColor(@"ErrorText");ground.strokeWidth=1;ground.cornerRadius=12;
    cell.backgroundConfiguration=ground;return cell;
}
UITableViewCell* FHModeCell(BOOL tracked,NSString* title,NSString* text) {
    UIColor* over=tracked?UIColor.whiteColor:nil;UIImage* mark=[UIImage imageNamed:tracked?@"OrbitMark":@"FlatMark"];
    UIListContentConfiguration* content=[UIListContentConfiguration subtitleCellConfiguration];
    content.secondaryTextProperties.color=over ?: FHColor(@"SecondaryText");if(over)content.textProperties.color=over;
    UITableViewCell* cell=cellOf(content,mark,over ?: FHColor(@"AccentColor"),title,text);cell.selectionStyle=UITableViewCellSelectionStyleNone;
    UIBackgroundConfiguration* ground=[UIBackgroundConfiguration listGroupedCellConfiguration];
    ground.customView=[[FHModeGround alloc] initTracked:tracked];cell.backgroundConfiguration=ground;return cell;
}
UIView* FHHeading(NSString* text,BOOL footer) {
    UITableViewHeaderFooterView* view=[[UITableViewHeaderFooterView alloc] initWithReuseIdentifier:nil];
    UIListContentConfiguration* content=footer?[UIListContentConfiguration groupedFooterConfiguration]:[UIListContentConfiguration groupedHeaderConfiguration];
    content.text=text;content.textProperties.color=FHColor(@"SecondaryText");content.textProperties.transform=UIListContentTextTransformNone;
    view.contentConfiguration=content;return view;
}
void FHBar(UITableViewCell* cell,double done) {
    UIView* ground=[[UIView alloc] initWithFrame:CGRectMake(0,0,100,44)];ground.backgroundColor=UIColor.secondarySystemGroupedBackgroundColor;
    UIProgressView* bar=[[UIProgressView alloc] initWithFrame:CGRectMake(16,38,68,4)];
    bar.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleTopMargin;bar.progress=static_cast<float>(done);[ground addSubview:bar];
    UIBackgroundConfiguration* all=[UIBackgroundConfiguration listGroupedCellConfiguration];all.customView=ground;cell.backgroundConfiguration=all;
}
void FHBusy(UITableViewCell* cell) {
    UIActivityIndicatorView* turning=[[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleMedium];[turning startAnimating];cell.accessoryView=turning;
}
UIButtonConfiguration* FHFootButton(NSString* title,UIImage* image,BOOL stop) {
    UIButtonConfiguration* look=stop?[UIButtonConfiguration grayButtonConfiguration]:[UIButtonConfiguration filledButtonConfiguration];
    look.title=title;look.image=image;look.imagePadding=10;look.cornerStyle=UIButtonConfigurationCornerStyleLarge;
    look.baseBackgroundColor=FHColor(stop?@"ErrorSurface":@"AccentColor");look.baseForegroundColor=FHColor(stop?@"ErrorText":@"OnAccent");
    return look;
}
UIButtonConfiguration* FHViewerButton(NSString* title,BOOL main) {
    UIButtonConfiguration* look=main?[UIButtonConfiguration filledButtonConfiguration]:[UIButtonConfiguration grayButtonConfiguration];
    look.title=title;look.cornerStyle=UIButtonConfigurationCornerStyleLarge;
    look.baseBackgroundColor=FHViewerColor(main?flatheadset::look::Accent:flatheadset::look::Row);look.baseForegroundColor=FHViewerColor(main?flatheadset::look::OnAccent:flatheadset::look::Text);
    return look;
}
