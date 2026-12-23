// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../Viewer/CustomViewer.hpp"
#include "../Viewer/Viewer.hpp"
#include <algorithm>
#include <string>
#include <vector>
// What the Viewer sheet lists (row 762i, continuation 19; the look approved on 2026-12-22), apart from UIKit. The rules:
//   One row at most is chosen, the viewer in use. A profile kept for another phone or screen is not listed, but the one in use always is:
//   what a Catch will use, or refuse with its reason, is on the page.
//   One name is one row, however many sides it was made for.
//   What the fitted viewer's fit is stands under the list while that viewer is in use.
namespace flatheadset {
struct ViewerRow { enum class Kind { Uncorrected, Fitted, CardboardOne, Import, Saved, New, Pattern } kind;std::string name{};bool chosen=false; };
struct ViewerMenu { std::vector<ViewerRow> builtIn,saved,more;bool fitNote=false; };
// MODE, TEXT: the stored choice, and the link or the name that goes with it. PHONE, WIDTH x HEIGHT: this phone and its panel, landscape.
inline ViewerMenu viewerMenu(int mode,const std::string& text,const std::vector<custom::Profile>& kept,const std::string& phone,int width,int height) {
    using K=ViewerRow::Kind;const auto is=[&](LensMode m){return mode==static_cast<int>(m);};
    ViewerMenu menu;const bool link=is(LensMode::Cardboard) && !text.empty();
    menu.builtIn={{K::Uncorrected,{},is(LensMode::None)},{K::Fitted,{},is(LensMode::ShineconFitD)},{K::CardboardOne,{},is(LensMode::Cardboard) && !link},{K::Import,{},link}};
    menu.fitNote=is(LensMode::ShineconFitD);
    const std::string inUse=is(LensMode::Custom)?text:std::string();
    const auto listed=[&](const std::string& name){return std::any_of(menu.saved.begin(),menu.saved.end(),[&](const ViewerRow& r){return r.name==name;});};
    for(const auto& p:kept)if(p.phone==phone && p.geometry.panelWidth==width && p.geometry.panelHeight==height && !listed(p.viewer))menu.saved.push_back({K::Saved,p.viewer,p.viewer==inUse});
    if(!inUse.empty() && !listed(inUse))menu.saved.push_back({K::Saved,inUse,true});
    menu.saved.push_back({K::New});menu.more={{K::Pattern}};return menu;
}
}
