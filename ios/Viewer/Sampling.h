// SPDX-License-Identifier: GPL-3.0-or-later
// Same pixel mapping in the portable proof and Metal; Android headset_fitted.frag.
#pragma once
#ifdef __METAL_VERSION__
#define FH_FLOOR floor
#else
#include <cmath>
#define FH_FLOOR std::floor
#endif
struct FHSample { float x,y; unsigned eye; bool visible; };
// The fitted viewer's curve and the picture's size in each eye (row 1079). The curve scales a panel point's distance
// from the eye's centre by 1 + k1 r² + k2 r⁴, r being that distance over half the eye's diagonal; the eye's whole
// picture covers pictureWidth by pictureHeight of the eye's half of the panel, and its centre stands picturesApart of
// the eye's width outward from the eye's centre (left eye to the left, right eye to the right), so that the black
// between the two pictures grows without the pictures changing size; the curve stays centred on the eye's half, where
// the lens is. The built-in values are the existing
// shinecon-fit-d (not a QR coefficient); the main session may change them between Catches in the hidden Catch
// settings, never a person's option yet.
struct FHFit { float k1,k2,pictureWidth,pictureHeight,picturesApart; };
inline FHSample fittedSample(float x,float y,float width,float height,FHFit fit) {
    const float ew=width*0.5f;
    const unsigned eye=x>=ew?1u:0u;
    const float px=FH_FLOOR(x)-eye*ew,py=FH_FLOOR(y);
    const float cx=FH_FLOOR(ew*0.5f),cy=FH_FLOOR(height*0.5f);
    const float dx=px-cx,dy=py-cy;
    const float radius2=4.0f*(dx*dx+dy*dy)/(ew*ew+height*height);
    const float scale=1.0f+fit.k1*radius2+fit.k2*radius2*radius2;
    const float outward=fit.picturesApart*ew*(eye?1.0f:-1.0f);
    float sx=cx+(dx*scale-outward)/fit.pictureWidth+0.5f,sy=cy+dy*scale/fit.pictureHeight+0.5f;
    const bool visible=sx>=0 && sy>=0 && sx<ew && sy<height;
    if(sx>ew-1)sx=ew-1;
    if(sy>height-1)sy=height-1;
    return {sx+eye*ew,sy,eye,visible};
}
// The Custom viewer (row 1106, CustomViewer.hpp): each eye's whole picture stands at LEFTX or RIGHTX and TOP, WIDTH by
// HEIGHT panel pixels, the same in both eyes and one factor of the eye's half of the panel (never stretched or
// squeezed); the lens curve is FFmpeg lenscorrection's, centred on each picture, its radius in units of half the
// diagonal of the eye's half of the panel (NORM = 4 / (eye width² + panel height²)), as the October scene's clips were
// warped and as the fitted viewer's curve is, so a k1 means the same on both. Outside the two pictures: black.
struct FHCustom { float leftX,rightX,top,width,height,k1,k2,norm; };
inline FHSample customSample(float x,float y,float width,float height,FHCustom c) {
    const float px=FH_FLOOR(x)+0.5f,py=FH_FLOOR(y)+0.5f;
    const unsigned eye=px>=c.rightX?1u:0u;
    const float origin=eye?c.rightX:c.leftX;
    const float ew=width*0.5f;
    if(px<origin || px>=origin+c.width || py<c.top || py>=c.top+c.height)return {0,0,eye,false};
    const float dx=px-(origin+c.width*0.5f),dy=py-(c.top+c.height*0.5f);
    const float radius2=(dx*dx+dy*dy)*c.norm;
    const float bend=1.0f+c.k1*radius2+c.k2*radius2*radius2;
    const float scale=c.width/ew;
    const float sx=ew*0.5f+dx*bend/scale,sy=height*0.5f+dy*bend/scale;
    const bool visible=sx>=0 && sy>=0 && sx<ew && sy<height;
    return {sx-0.5f+eye*ew,sy-0.5f,eye,visible};
}
#ifndef __METAL_VERSION__
inline constexpr FHFit FHFitBuiltIn{0.13f,0.0f,1.0f,1.0f,0.0f};
inline FHSample fittedSample(float x,float y,float width,float height) {return fittedSample(x,y,width,height,FHFitBuiltIn);}
#endif
#undef FH_FLOOR
