// SPDX-License-Identifier: GPL-3.0-or-later
#include "../Session/GdiFrames.hpp"
#include <freerdp/client.h>
#include <freerdp/gdi/region.h>
#include <cassert>
#include <iostream>
using namespace flatheadset;
int main() {
    RDP_CLIENT_ENTRY_POINTS entry{};entry.Size=sizeof(entry);entry.Version=RDP_CLIENT_INTERFACE_VERSION;
    entry.ContextSize=sizeof(rdpClientContext);
    auto* context=freerdp_client_context_new(&entry);assert(context);
    assert(freerdp_settings_set_uint32(context->settings,FreeRDP_DesktopWidth,8));
    assert(freerdp_settings_set_uint32(context->settings,FreeRDP_DesktopHeight,4));
    assert(gdi_init(context->instance,PIXEL_FORMAT_BGRA32));
    auto* g=context->gdi;Frames frames(8,4);
    assert(!beginGdiPaint(nullptr) && !endGdiPaint(nullptr,frames));
    assert(beginGdiPaint(g) && endGdiPaint(g,frames) && !frames.take());
    for(unsigned i=0;i<40;++i) {
        assert(beginGdiPaint(g));assert(g->primary->hdc->hwnd->ninvalid==0);
        for(unsigned y=0;y<4;++y)for(unsigned x=0;x<8;++x) {
            auto* pixel=g->primary_buffer+y*g->stride+x*4;
            pixel[0]=x<4?10:200;pixel[1]=y;pixel[2]=i;pixel[3]=255;
        }
        assert(gdi_InvalidateRegion(g->primary->hdc,0,0,8,4));assert(endGdiPaint(g,frames));
        auto frame=frames.take();assert(frame && frame->sequence==i+1);
        for(unsigned y=0;y<4;++y)for(unsigned x=0;x<8;++x) {
            const auto* pixel=frame->pixels.data()+(y*8+x)*4;
            assert(pixel[0]==(x<4?10:200) && pixel[1]==y && pixel[2]==i && pixel[3]==255);
        }
    }
    // Row 1034: a desktop of another size than the panel is fitted, each eye by one factor in its half, not refused.
    Frames other(4,8);assert(endGdiPaint(g,other));
    {
        auto fitted=other.take();assert(fitted && fitted->width==4 && fitted->height==8);
        for(unsigned y=0;y<8;++y)for(unsigned x=0;x<4;++x){const auto* pixel=fitted->pixels.data()+(y*4+x)*4;assert(pixel[0]==((y==3 || y==4)?(x<2?10:200):0) && pixel[3]==255);}
    }
    // Row 1034, continuation 8: with a fit given, a desktop of the panel's size is published as it is and the fit is not
    // called; one of another size is published as the fit returns it; a fit that cannot fit fails the paint.
    {
        int calls=0;std::vector<std::uint8_t> fittedPicture(4*8*4,77);
        auto fit=[&](const std::uint8_t*,std::size_t stride,std::uint32_t w,std::uint32_t h)->const std::vector<std::uint8_t>*{++calls;assert(stride==g->stride && w==8 && h==4);return &fittedPicture;};
        assert(gdi_InvalidateRegion(g->primary->hdc,0,0,8,4));assert(endGdiPaint(g,frames,8,4,fit) && calls==0);
        assert(frames.take());
        assert(gdi_InvalidateRegion(g->primary->hdc,0,0,8,4));assert(endGdiPaint(g,other,4,8,fit) && calls==1);
        auto f=other.take();assert(f && f->width==4 && f->height==8 && f->pixels==fittedPicture);
        assert(gdi_InvalidateRegion(g->primary->hdc,0,0,8,4));
        assert(!endGdiPaint(g,other,4,8,[](const std::uint8_t*,std::size_t,std::uint32_t,std::uint32_t)->const std::vector<std::uint8_t>*{return nullptr;}));
        assert(beginGdiPaint(g) && endGdiPaint(g,other,4,8,fit) && calls==1); // nothing painted, nothing fitted
        assert(gdi_InvalidateRegion(g->primary->hdc,0,0,8,4));
    }
    frames.close();assert(!endGdiPaint(g,frames) && !frames.take());
    gdi_free(context->instance);freerdp_client_context_free(context);
    std::cout<<"PASS: real FreeRDP GDI BGRA surface through production paint handoff, forty eye pairs, dirty-region reset, empty paint, wrong extent and closed receiver; no connection\n";
}
