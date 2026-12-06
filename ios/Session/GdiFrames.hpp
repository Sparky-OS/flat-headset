// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Frames.hpp"
#include <freerdp/gdi/gdi.h>
#include <cstdint>
#include <vector>
namespace flatheadset {
inline bool beginGdiPaint(rdpGdi* g) {
    if(!g || !g->primary || !g->primary->hdc || !g->primary->hdc->hwnd || !g->primary->hdc->hwnd->invalid)return false;
    auto* window=g->primary->hdc->hwnd;
    window->invalid->null=TRUE;window->ninvalid=0;return true;
}
inline bool endGdiPaint(rdpGdi* g,Frames& frames) {
    if(!g || !g->primary || !g->primary->hdc || !g->primary->hdc->hwnd || !g->primary->hdc->hwnd->invalid)return false;
    if(g->primary->hdc->hwnd->invalid->null)return true;
    return frames.publish(g->primary_buffer,static_cast<size_t>(g->stride)*g->height,g->stride,g->width,g->height);
}
// The same, with a desktop of another size than PANEL_WIDTH x PANEL_HEIGHT (a server whose stream follows a mode change,
// row 1034) given to FIT first: FIT(pixels, stride, width, height) returns the fitted panel-sized picture, or null when it
// cannot be fitted (the paint then fails and the session says why).
template<class Fit>
inline bool endGdiPaint(rdpGdi* g,Frames& frames,std::uint32_t panelWidth,std::uint32_t panelHeight,Fit&& fit) {
    if(!g || !g->primary || !g->primary->hdc || !g->primary->hdc->hwnd || !g->primary->hdc->hwnd->invalid)return false;
    if(g->primary->hdc->hwnd->invalid->null)return true;
    if(g->width<1 || g->height<1)return false;
    const auto width=static_cast<std::uint32_t>(g->width),height=static_cast<std::uint32_t>(g->height);
    if(width==panelWidth && height==panelHeight)return endGdiPaint(g,frames);
    const std::vector<std::uint8_t>* picture=fit(g->primary_buffer,static_cast<size_t>(g->stride),width,height);
    return picture && frames.publish(picture->data(),picture->size(),static_cast<size_t>(panelWidth)*4,panelWidth,panelHeight);
}
}
