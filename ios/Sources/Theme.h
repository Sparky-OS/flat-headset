// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#import <UIKit/UIKit.h>
#include "../Session/SessionLog.hpp"
// The look approved on 2026-12-22 (row 1307): its colours, marks and the few shapes every screen shares; no screen names a colour
// or a radius of its own. The colours are the asset catalog's (light and dark; ToolingTest.py holds each text at 4.5:1 on what it
// stands on). In the viewer everything is dark, in both appearances.
static inline UIColor* FHColor(NSString* name) {return [UIColor colorNamed:name] ?: UIColor.labelColor;}
static inline UIColor* FHViewerColor(unsigned rgb,CGFloat alpha=1) {
    return [UIColor colorWithRed:((rgb>>16)&0xFF)/255.0 green:((rgb>>8)&0xFF)/255.0 blue:(rgb&0xFF)/255.0 alpha:alpha];
}
namespace flatheadset::look {
// In the viewer: the card, its hairline, Breeze Blue, the marked row's text, a row, text, second lines, a failure, a warning.
inline constexpr unsigned Card=0x141A21,Line=0x3A4654,Accent=0x3DAEE9,OnAccent=0x000000,Row=0x1F2A36,Text=0xFFFFFF,Second=0xB8C4D0,Error=0xFF6961,ErrorCard=0x2E191A,Warning=0xFFB340,WarningCard=0x2C2214,Empty=0x23303E;
inline constexpr CGFloat Radius=14;
}
// A system symbol. One that this iOS does not have leaves its place empty, and the log says which.
static inline UIImage* FHSymbol(NSString* name) {
    UIImage* image=[UIImage systemImageNamed:name];
    if(!image)flatheadset::SessionLog::shared().write(std::string("look: this iOS has no symbol ")+(name.UTF8String ?: ""));
    return image;
}
static inline void FHRound(UIView* view,UIColor* fill,UIColor* border,CGFloat width) {
    view.backgroundColor=fill;view.layer.cornerRadius=flatheadset::look::Radius;view.layer.borderWidth=width;view.layer.borderColor=border.CGColor;view.clipsToBounds=YES;
}
