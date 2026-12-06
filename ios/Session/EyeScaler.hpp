// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "PictureFit.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>
namespace flatheadset {
// The H.264 path's fit (row 1034): a desktop of another size than the panel, BGRA as FreeRDP's GDI holds it, each eye
// scaled into its half by one factor, centred, black around it (PictureFit.hpp), as the HEVC path fits its pictures.
// A shrink averages the source pixels each panel pixel covers (area, as KWin shrinks); an enlargement interpolates
// linearly. Each eye is read only within its own half of the desktop, so nothing of one eye reaches the other.
// Separable and in fixed point (12-bit weights), so it costs a few milliseconds a picture on a phone's processor without
// a SIMD library (swscale's packed-RGB path took 18 to 39 ms for a 3840x1080 desktop in the rig). It runs on FreeRDP's
// thread before the picture is handed to Frames, so the presentation never waits on it. The margins are filled once
// per size; only the eyes are written for each picture.
class EyeScaler {
public:
    // EXACT_HALF false: the half-size shrink and the copy of an eye already of the fitted size take the general path too (the
    // tests compare them, byte for byte).
    explicit EyeScaler(bool exactHalf=true):exactHalf_(exactHalf) {}
    // SOURCE (WIDTH x HEIGHT, STRIDE bytes a row) into PICTURE, PANEL_WIDTH x PANEL_HEIGHT; false when the desktop does not
    // split into two eyes.
    bool fit(const std::uint8_t* source,std::size_t stride,std::uint32_t width,std::uint32_t height,
             std::uint32_t panelWidth,std::uint32_t panelHeight,std::vector<std::uint8_t>& picture) {
        EyeFit eye;
        if(!source || !fitEye(width,height,panelWidth,panelHeight,eye) || stride<static_cast<std::size_t>(width)*4)return false;
        const std::size_t row=static_cast<std::size_t>(panelWidth)*4;
        const std::uint32_t eyeWidth=width/2;
        if(picture.size()!=row*panelHeight || width!=width_ || height!=height_ || panelWidth!=panelWidth_ || panelHeight!=panelHeight_) {
            picture.assign(row*panelHeight,0);
            for(std::size_t i=3;i<picture.size();i+=4)picture[i]=255;
            width_=width;height_=height;panelWidth_=panelWidth;panelHeight_=panelHeight;
            columns_=taps(eyeWidth,static_cast<std::uint32_t>(eye.width));rows_=taps(height,static_cast<std::uint32_t>(eye.height));
            across_=0;for(std::size_t x=0;x+1<columns_.first.size();++x)across_=std::max(across_,columns_.first[x+1]-columns_.first[x]);
            wide_.assign(static_cast<std::size_t>(eye.width)*across_,Tap{0,0});
            for(std::size_t x=0;x+1<columns_.first.size();++x)for(std::uint32_t k=columns_.first[x];k<columns_.first[x+1];++k)wide_[x*across_+k-columns_.first[x]]=columns_.taps[k];
            line_.assign(static_cast<std::size_t>(eyeWidth)*4,0);
        }
        const bool half=exactHalf_ && static_cast<std::uint32_t>(eye.width)*2==eyeWidth && static_cast<std::uint32_t>(eye.height)*2==height;
        for(std::uint32_t e=0;e<2;++e) {
            const std::uint8_t* from=source+static_cast<std::size_t>(e)*eyeWidth*4;
            std::uint8_t* to=picture.data()+static_cast<std::size_t>(eye.y)*row+(static_cast<std::size_t>(e)*(panelWidth/2)+static_cast<std::size_t>(eye.x))*4;
            if(exactHalf_ && static_cast<std::uint32_t>(eye.width)==eyeWidth && static_cast<std::uint32_t>(eye.height)==height) {
                // An eye of the fitted size already (a desktop narrower than the panel's shape at the panel's height): copied.
                for(int y=0;y<eye.height;++y,to+=row)std::memcpy(to,from+static_cast<std::size_t>(y)*stride,static_cast<std::size_t>(eyeWidth)*4);
                continue;
            }
            if(half) {
                // A desktop of exactly twice the fitted eye (a plain mode beside its split-eye mode): each panel pixel is the
                // mean of the 2x2 it covers, which is what the general path gives for this factor, to the byte.
                for(int y=0;y<eye.height;++y,to+=row) {
                    const std::uint8_t* a0=from+static_cast<std::size_t>(2*y)*stride;const std::uint8_t* b0=a0+stride;
                    for(int x=0;x<eye.width;++x)for(int k=0;k<4;++k)
                        to[x*4+k]=static_cast<std::uint8_t>((a0[x*8+k]+a0[x*8+4+k]+b0[x*8+k]+b0[x*8+4+k]+2)>>2);
                }
                continue;
            }
            for(int y=0;y<eye.height;++y,to+=row) {
                // Down the eye's columns first: one line of the eye's width, weighted over the rows this row covers.
                const Tap* t=rows_.taps.data()+rows_.first[y];const Tap* end=rows_.taps.data()+rows_.first[y+1];
                std::uint32_t* line=line_.data();const std::size_t n=line_.size();
                {const std::uint8_t* s=from+t->index*stride;const std::uint32_t w=t->weight;for(std::size_t i=0;i<n;++i)line[i]=s[i]*w;}
                for(++t;t<end;++t){const std::uint8_t* s=from+t->index*stride;const std::uint32_t w=t->weight;for(std::size_t i=0;i<n;++i)line[i]+=s[i]*w;}
                for(std::size_t i=0;i<n;++i)line[i]=(line[i]+8)>>4; // 16 bits a channel kept, so the next sum fits in 32
                // Then across: each panel pixel from the line's pixels it covers (the same number of taps for every pixel,
                // the unused ones of weight 0, so the four channels go together).
                const std::uint32_t m=across_;const Tap* c=wide_.data();
                for(int x=0;x<eye.width;++x,c+=m) {
                    std::uint32_t sum[4]={1u<<19,1u<<19,1u<<19,1u<<19};
                    for(std::uint32_t k=0;k<m;++k) {
                        const std::uint32_t* q=line+static_cast<std::size_t>(c[k].index)*4;const std::uint32_t w=c[k].weight;
                        for(int ch=0;ch<4;++ch)sum[ch]+=q[ch]*w;
                    }
                    std::uint8_t* d=to+static_cast<std::size_t>(x)*4;
                    for(int ch=0;ch<4;++ch)d[ch]=static_cast<std::uint8_t>(sum[ch]>>20);
                }
            }
        }
        return true;
    }
private:
    struct Tap{std::uint32_t index,weight;};
    struct Taps{std::vector<std::uint32_t> first;std::vector<Tap> taps;};
    // For each of TARGET pixels along one axis, the SOURCE pixels it takes and their weights, which sum to exactly 4096.
    static Taps taps(std::uint32_t source,std::uint32_t target) {
        Taps result;result.first.reserve(target+1);
        const double scale=static_cast<double>(target)/source;
        std::vector<std::pair<std::uint32_t,double>> parts;
        for(std::uint32_t i=0;i<target;++i) {
            result.first.push_back(static_cast<std::uint32_t>(result.taps.size()));
            parts.clear();
            if(scale<1) { // area: the source interval this pixel covers, each source pixel by its overlap
                const double from=i/scale,to=std::min<double>(source,(i+1)/scale);
                for(auto s=static_cast<std::uint32_t>(std::floor(from));s<source && s<to;++s)
                    parts.push_back({s,std::min<double>(s+1,to)-std::max<double>(s,from)});
            } else { // linear, between the two source pixels around this pixel's centre
                const double centre=std::clamp((i+0.5)/scale-0.5,0.0,static_cast<double>(source-1));
                const auto s=static_cast<std::uint32_t>(centre);const double f=centre-s;
                parts.push_back({s,1-f});if(f>0 && s+1<source)parts.push_back({s+1,f});
            }
            double total=0;for(const auto& p:parts)total+=p.second;
            const std::size_t at=result.taps.size();std::uint32_t sum=0;
            for(const auto& p:parts){const auto w=static_cast<std::uint32_t>(std::lround(p.second/total*4096));if(w){result.taps.push_back({p.first,w});sum+=w;}}
            if(result.taps.size()==at)result.taps.push_back({parts.front().first,0});
            std::size_t largest=at;for(std::size_t k=at;k<result.taps.size();++k)if(result.taps[k].weight>result.taps[largest].weight)largest=k;
            result.taps[largest].weight=result.taps[largest].weight+4096-sum; // a flat colour stays exactly that colour
        }
        result.first.push_back(static_cast<std::uint32_t>(result.taps.size()));
        return result;
    }
    bool exactHalf_=true;
    std::uint32_t width_=0,height_=0,panelWidth_=0,panelHeight_=0;
    Taps columns_,rows_;
    std::uint32_t across_=0;std::vector<Tap> wide_;
    std::vector<std::uint32_t> line_;
};
}
