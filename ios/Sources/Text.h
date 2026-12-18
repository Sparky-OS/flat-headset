// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#import <UIKit/UIKit.h>
// A sentence written in English first: row 762i's continuation 3 adds its sentences in English only, and the other nine
// catalogs come from the translation lane. Until the person's catalog has the key, the English sentence is shown, never
// the key's name; Tools/check_localizations.py lists these keys as waiting for their translations.
static inline NSString* FHText(NSString* key) {
    NSString* const missing=@"\x1f";
    NSString* text=[NSBundle.mainBundle localizedStringForKey:key value:missing table:nil];
    if(![text isEqualToString:missing])return text;
    NSString* path=[NSBundle.mainBundle pathForResource:@"en" ofType:@"lproj"];
    NSBundle* english=path?[NSBundle bundleWithPath:path]:nil;
    return english?[english localizedStringForKey:key value:key table:nil]:key;
}
