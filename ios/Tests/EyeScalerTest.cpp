// SPDX-License-Identifier: GPL-3.0-or-later
// The H.264 path's fit (row 1034): a desktop of another size, each eye scaled into its half by one factor (area for a shrink, linear for an enlargement), centred,
// black around it, with nothing of one eye in the other's half.
#include "../Session/EyeScaler.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using namespace flatheadset;
namespace {
int failures=0;
void check(bool condition,const char* what){if(!condition){std::fprintf(stderr,"FAIL %s\n",what);++failures;}}
const std::uint8_t* at(const std::vector<std::uint8_t>& p,std::uint32_t w,std::uint32_t x,std::uint32_t y){return p.data()+(static_cast<std::size_t>(y)*w+x)*4;}
bool is(const std::uint8_t* px,int b,int g,int r,int tolerance=2){return std::abs(px[0]-b)<=tolerance && std::abs(px[1]-g)<=tolerance && std::abs(px[2]-r)<=tolerance && px[3]==255;}
}
int main() {
    // A 3840x1080 desktop whose two eyes differ at their inner edges: the left eye blue, its last 8 columns green; the right
    // eye red, its first 8 columns white. A bleed across the seam would bring the other eye's colour into an eye's edge.
    const std::uint32_t W=3840,H=1080,PW=1920,PH=1080;
    std::vector<std::uint8_t> desktop(static_cast<std::size_t>(W)*H*4);
    for(std::uint32_t y=0;y<H;++y)for(std::uint32_t x=0;x<W;++x) {
        auto* px=desktop.data()+(static_cast<std::size_t>(y)*W+x)*4;px[3]=255;
        if(x<W/2){px[0]=200;px[1]=x>=W/2-8?200:0;px[2]=0;}else{px[0]=x<W/2+8?255:0;px[1]=x<W/2+8?255:0;px[2]=x<W/2+8?255:200;}
    }
    EyeScaler scaler;std::vector<std::uint8_t> picture;
    check(scaler.fit(desktop.data(),W*4,W,H,PW,PH,picture) && picture.size()==static_cast<std::size_t>(PW)*PH*4,"a 3840x1080 desktop is fitted to the 1920x1080 panel");
    // Each eye 960x540 at 0,270 of its half (PictureFit.hpp): black above and below, the eye inside.
    check(is(at(picture,PW,10,10),0,0,0,0) && is(at(picture,PW,970,1070),0,0,0,0),"the margins are black");
    check(is(at(picture,PW,10,400),200,0,0) && is(at(picture,PW,1500,400),0,0,200),"each eye has its own colour");
    // The seam: the left eye's last fitted column is its own green edge (four source columns), the right eye's first fitted
    // column its own white edge; neither carries the other eye's colour.
    check(is(at(picture,PW,959,540),200,200,0,8) && is(at(picture,PW,960,540),255,255,255,8),"each eye's inner edge is its own, nothing bleeds over the seam");
    check(is(at(picture,PW,958,540),200,200,0,8) && is(at(picture,PW,961,540),255,255,255,8),"the second fitted column of each inner edge is its own too");
    check(is(at(picture,PW,950,540),200,0,0,8) && is(at(picture,PW,970,540),0,0,200,8),"inside each eye, its own body colour");
    check(!scaler.fit(desktop.data(),W*4,W-1,H,PW,PH,picture),"a desktop that does not split into two eyes is refused");
    check(!scaler.fit(nullptr,W*4,W,H,PW,PH,picture),"no picture is refused");
    // A desktop narrower than the panel's shape is enlarged by one factor (1.125 for 1280x960), centred, black at the sides;
    // a flat colour stays exactly that colour.
    std::vector<std::uint8_t> small(static_cast<std::size_t>(1280)*960*4,0);for(std::size_t i=0;i<small.size();i+=4){small[i]=90;small[i+1]=7;small[i+3]=255;}
    check(scaler.fit(small.data(),1280*4,1280,960,PW,PH,picture) && is(at(picture,PW,480,540),90,7,0,0) && is(at(picture,PW,60,540),0,0,0,0) &&
          is(at(picture,PW,900,540),0,0,0,0) && is(at(picture,PW,121,0),90,7,0,0) && is(at(picture,PW,1440,1079),90,7,0,0),"a 1280x960 desktop is fitted into each half, black at the sides");
    // Exact averages: a 2:1 shrink of a pattern of two greys gives their mean.
    std::vector<std::uint8_t> stripes(static_cast<std::size_t>(W)*H*4,255);for(std::uint32_t y=0;y<H;++y)for(std::uint32_t x=0;x<W;++x){auto* p=stripes.data()+(static_cast<std::size_t>(y)*W+x)*4;p[0]=p[1]=p[2]=((x+y)%2)?100:200;}
    check(scaler.fit(stripes.data(),W*4,W,H,PW,PH,picture) && is(at(picture,PW,300,500),150,150,150,1) && is(at(picture,PW,1300,700),150,150,150,1),"a shrink averages what each pixel covers");
    // The half-size fast path gives the general area path's picture, byte for byte (a photograph-like pattern, both eyes).
    {
        std::vector<std::uint8_t> noise(static_cast<std::size_t>(W)*H*4);std::uint32_t v=12345;for(auto& b:noise){v=v*1664525u+1013904223u;b=static_cast<std::uint8_t>(v>>24);}
        EyeScaler general(false);std::vector<std::uint8_t> a,b;
        check(scaler.fit(noise.data(),W*4,W,H,PW,PH,a) && general.fit(noise.data(),W*4,W,H,PW,PH,b) && a==b,"the half-size path equals the general area path to the byte");
        EyeScaler copy,general2(false);std::vector<std::uint8_t> c,d;
        check(copy.fit(noise.data(),W*4,W/2,H,W,H,c) && general2.fit(noise.data(),W*4,W/2,H,W,H,d) && c==d && !std::memcmp(c.data()+480*4,noise.data(),960*4),
              "an eye of the fitted size is copied, as the general path gives it");
        const auto t=std::chrono::steady_clock::now();for(int i=0;i<10;++i)general.fit(desktop.data(),W*4,W,H,PW,PH,b);
        std::printf("EyeScaler, general area path: %.2f ms a 3840x1080 desktop into 1920x1080\n",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count()/10);
    }
    const int n=30;const auto t=std::chrono::steady_clock::now();
    for(int i=0;i<n;++i)scaler.fit(desktop.data(),W*4,W,H,PW,PH,picture);
    std::printf("EyeScaler: %.2f ms a 3840x1080 desktop into 1920x1080\n",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count()/n);
    if(failures)return 1;
    std::printf("PASS: eye scaler\n");
}
