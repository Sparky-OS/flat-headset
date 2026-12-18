// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Sampling.h"
namespace flatheadset {
// The fitted viewer's values for the screen in use. A fit is found with a person looking through the viewer and holds
// for that viewer on a screen of that size; a screen without an entry keeps the first fit (FHFitBuiltIn, found in
// October 2026 on a 2340x1080 Android phone).
//
// Apple's 5.5 inch panel, 1920x1080 at 401 ppi (iPhone7,1 to iPhone10,5, the Plus models), in the VR Shinecon: found
// on 2026-12-06 on an iPhone 8 Plus (row 1079). The curve of the first fit holds; the picture is 0.952 of each eye in
// both directions and stands 0.05225 of the eye's width outward: no black at each eye's own outer side, 55 px above
// and below, 176 px between the two pictures.
inline constexpr FHFit FHFitApplePlus{0.13f,0.0f,0.952f,0.952f,0.05225f};
// The fit found for this screen, or nullptr when it has none of its own.
inline const FHFit* ownFit(int panelLongSide,int panelShortSide,float dpi) {
    if(panelLongSide==1920 && panelShortSide==1080 && dpi==401.0f)return &FHFitApplePlus;
    return nullptr;
}
inline FHFit builtInFit(int panelLongSide,int panelShortSide,float dpi) {
    const FHFit* own=ownFit(panelLongSide,panelShortSide,dpi);
    return own?*own:FHFitBuiltIn;
}
// Row 1104, Daniel, 2026-12-06: "align all corners of the phone with the viewer corner - it's centered", told to this
// iPhone's person where an arrow would be: the phone fills the fitted viewer's tray, so it has no arrow and needs none.
// Which phones fill the tray has no recorded design beyond this iPhone: only a screen with a fit of its own is told.
inline bool fillsFittedViewerTray(int panelLongSide,int panelShortSide,float dpi) {return ownFit(panelLongSide,panelShortSide,dpi)!=nullptr;}
}
