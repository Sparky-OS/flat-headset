// SPDX-License-Identifier: GPL-3.0-or-later
// Row 1079: the hidden Catch settings change the fit's curve and the picture's size in each eye without a new build;
// the built-in values are today's mapping exactly; a faulty file refuses the Catch with its reason; the test picture
// is the same in both eyes; the log line names the viewer and the fit.
#include <tuple>
#include "../Sources/CatchSettings.hpp"
#include "../Sources/Pattern.hpp"
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>
using namespace flatheadset;
int main() {
    int failures=0;
    auto check=[&](bool ok,const std::string& what){if(!ok){std::fprintf(stderr,"FAIL %s\n",what.c_str());++failures;}};
    // Built in: the same samples as before the fit became a value (1 + 0.13 r², whole picture).
    {
        const auto defaults=parseCatchSettings("{}");
        check(defaults.fromFile && defaults.fit.k1==0.13f && defaults.fit.k2==0 && defaults.fit.pictureWidth==1 && defaults.fit.pictureHeight==1 && defaults.fit.picturesApart==0,"absent members keep the built-in fit");
        for(float y:{0.5f,100.5f,540.5f,1079.5f})for(float x:{0.5f,300.5f,959.5f,960.5f,1919.5f}) {
            const float ew=960,cx=480,cy=540,dx=std::floor(x)-(x>=ew?ew:0)-cx,dy=std::floor(y)-cy;
            const float r2=4*(dx*dx+dy*dy)/(ew*ew+1080.0f*1080.0f),scale=1+0.13f*r2;
            const auto s=fittedSample(x,y,1920,1080,defaults.fit);
            const float ex=cx+dx*scale+0.5f,ey=cy+dy*scale+0.5f;
            const bool visible=ex>=0 && ey>=0 && ex<ew && ey<1080;
            check(s.visible==visible && (!visible || (std::fabs(s.x-(ex+(x>=ew?ew:0)))<1e-3f && std::fabs(s.y-ey)<1e-3f)),"built-in sample at "+std::to_string(x)+","+std::to_string(y));
        }
    }
    // Changed: a taller picture shows more of the eye's height; the curve's terms move the corners; both eyes alike.
    {
        // pictureHeight 0.8: the whole picture's height fits in a shorter part of the eye, so its top row is drawn
        // about a tenth of the eye's height lower than with the built-in fit, and it is still drawn.
        const auto shorter=parseCatchSettings(R"({"fit":{"pictureHeight":0.8}})");
        auto firstRow=[](FHFit fit){for(int y=0;y<1080;++y)if(fittedSample(480.5f,y+0.5f,1920,1080,fit).visible)return y;return -1;};
        const int builtInTop=firstRow(FHFitBuiltIn),shorterTop=firstRow(shorter.fit);
        const auto topSample=fittedSample(480.5f,shorterTop+0.5f,1920,1080,shorter.fit);
        check(builtInTop>=0 && shorterTop>builtInTop+80 && topSample.y<2.5f,"pictureHeight 0.8 draws the picture's top row lower ("+std::to_string(builtInTop)+" to "+std::to_string(shorterTop)+")");
        const auto curved=parseCatchSettings(R"({"fit":{"k1":0.05,"k2":0.02,"pictureWidth":0.9}})");
        check(curved.fit.k1==0.05f && curved.fit.k2==0.02f && curved.fit.pictureWidth==0.9f && curved.fit.pictureHeight==1,"members read");
        for(float y:{10.5f,540.5f,1070.5f})for(float x:{10.5f,480.5f,950.5f}) {
            const auto left=fittedSample(x,y,1920,1080,curved.fit),right=fittedSample(x+960,y,1920,1080,curved.fit);
            check(left.visible==right.visible && std::fabs(right.x-left.x-960)<1e-3f && right.y==left.y,"the same fit in both eyes");
        }
    }
    // picturesApart: each eye's picture stands outward of its eye's centre by that part of the eye's width (48 px for
    // 0.05 on a 960 px eye), the left one to the left and the right one to the right, at the same size, and the
    // curve stays where the lens is: the panel point that showed a picture point now shows the one 48 px inward.
    {
        const auto apart=parseCatchSettings(R"({"fit":{"k1":0,"picturesApart":0.05}})");
        const auto centred=parseCatchSettings(R"({"fit":{"k1":0}})");
        check(apart.fit.picturesApart==0.05f,"picturesApart read");
        for(float y:{100.5f,540.5f,1000.5f})for(float x:{200.5f,480.5f,700.5f}) {
            const auto l0=fittedSample(x,y,1920,1080,centred.fit),l1=fittedSample(x,y,1920,1080,apart.fit);
            const auto r0=fittedSample(x+960,y,1920,1080,centred.fit),r1=fittedSample(x+960,y,1920,1080,apart.fit);
            check(std::fabs(l1.x-l0.x-48)<1e-3f && l1.y==l0.y && std::fabs(r1.x-r0.x+48)<1e-3f && r1.y==r0.y,"picturesApart 0.05 moves each picture 48 px outward at "+std::to_string(x)+","+std::to_string(y));
        }
        // The black between the pictures grows by twice that, the black at the panel's outer edges shrinks by it.
        auto firstColumn=[](FHFit fit,bool rightEye){for(int x=0;x<960;++x)if(fittedSample(x+0.5f+(rightEye?960:0),540.5f,1920,1080,fit).visible)return x;return -1;};
        auto lastColumn=[](FHFit fit,bool rightEye){for(int x=959;x>=0;--x)if(fittedSample(x+0.5f+(rightEye?960:0),540.5f,1920,1080,fit).visible)return x;return -1;};
        const auto small=parseCatchSettings(R"({"fit":{"k1":0,"pictureWidth":0.8}})"),smallApart=parseCatchSettings(R"({"fit":{"k1":0,"pictureWidth":0.8,"picturesApart":0.05}})");
        const int gap0=(959-lastColumn(small.fit,false))+firstColumn(small.fit,true),gap1=(959-lastColumn(smallApart.fit,false))+firstColumn(smallApart.fit,true);
        check(gap1-gap0>=95 && gap1-gap0<=97 && firstColumn(small.fit,false)-firstColumn(smallApart.fit,false)==48,"the middle grows by 96 px and the outer border shrinks by 48 ("+std::to_string(gap0)+" to "+std::to_string(gap1)+")");
        // With the curve the same panel point keeps its curve factor: the lens has not moved.
        const auto curvedApart=parseCatchSettings(R"({"fit":{"picturesApart":0.05}})");
        const auto a=fittedSample(100.5f,540.5f,1920,1080,FHFitBuiltIn),b=fittedSample(100.5f,540.5f,1920,1080,curvedApart.fit);
        check(std::fabs(b.x-a.x-48)<1e-3f,"the curve is centred on the eye's half, not on the moved picture");
    }
    // The screen's own fit: Apple's 5.5 inch panel has its entry, any other screen keeps the first fit; the hidden
    // settings change members of the screen's fit, never of another screen's.
    {
        const FHFit plus=builtInFit(1920,1080,401.0f);
        check(plus.k1==0.13f && plus.k2==0 && plus.pictureWidth==0.952f && plus.pictureHeight==0.952f && plus.picturesApart==0.05225f,"the 5.5 inch Apple panel's fit");
        for(auto [w,h,dpi]:{std::tuple<int,int,float>{2340,1080,409.0f},{1920,1080,326.0f},{1334,750,326.0f},{2436,1125,458.0f},{1920,1080,0.0f}}) {
            const FHFit other=builtInFit(w,h,dpi);
            check(other.k1==FHFitBuiltIn.k1 && other.pictureWidth==1 && other.pictureHeight==1 && other.picturesApart==0,"another screen keeps the first fit");
        }
        // What the person at the viewer confirmed, measured on the 1920x1080 panel's centre row and centre column.
        auto visible=[&](int x,int y){return fittedSample(x+0.5f,y+0.5f,1920,1080,plus).visible;};
        int outer=0;while(outer<960 && !visible(outer,540))++outer;
        int inner=0;while(inner<960 && !visible(959-inner,540))++inner;
        int rightInner=0;while(rightInner<960 && !visible(960+rightInner,540))++rightInner;
        int rightOuter=0;while(rightOuter<960 && !visible(1919-rightOuter,540))++rightOuter;
        const int column=480-static_cast<int>(plus.picturesApart*960);
        int above=0;while(above<1080 && !visible(column,above))++above;
        int below=0;while(below<1080 && !visible(column,1079-below))++below;
        check(outer==0 && rightOuter==0 && inner+rightInner==176 && above==55 && below==55,"the confirmed fit: outer "+std::to_string(outer)+" and "+std::to_string(rightOuter)+
            ", middle "+std::to_string(inner+rightInner)+", above "+std::to_string(above)+", below "+std::to_string(below));
        const auto onPlus=parseCatchSettings(R"({"testPicture":true})",plus);
        check(onPlus.fit.pictureWidth==0.952f && onPlus.fit.picturesApart==0.05225f && onPlus.testPicture,"absent members keep the screen's fit");
        const auto changed=parseCatchSettings(R"({"fit":{"picturesApart":0.04}})",plus);
        check(changed.fit.picturesApart==0.04f && changed.fit.pictureHeight==0.952f,"a member of the file replaces that member only");
        const auto none=settingsAtCatch(false,{},plus);check(none.fit.pictureWidth==0.952f && !none.fromFile && !none.testPicture,"no hidden file: the screen's own fit");
        check(settingsAtCatch(true,std::string(R"({"testPicture":true})"),plus).testPicture,"   a file: what it says");
        std::string unread;try{settingsAtCatch(true,{},plus);}catch(const std::invalid_argument& error){unread=error.what();}
        check(unread=="the file cannot be read","   a file that cannot be read refuses the Catch (got \""+unread+"\")");
    }
    // Refused, each with its reason.
    for(const auto& [text,reason]:std::vector<std::pair<std::string,std::string>>{
            {"","not JSON"},{"[]","not a JSON object"},{R"({"fit":{"k3":1}})","fit.k3"},{R"({"lens":{}})","unknown member lens"},
            {R"({"fit":{"k1":"0.1"}})","fit.k1 is not a number"},{R"({"fit":{"pictureWidth":0}})","pictureWidth must be above zero"},
            {R"({"fit":{"pictureHeight":-1}})","pictureHeight must be above zero"},{R"({"fit":{"k2":1e300}})","fit.k2 is not a finite number"},
            {R"({"fit":{"picturesApart":0.3}})","fit.picturesApart must be from -0.25 to 0.25"},{R"({"fit":{"picturesApart":"0.1"}})","fit.picturesApart is not a number"},
            {R"({"testPicture":1})","testPicture is not true or false"},{R"({"fit":[]})","fit is not a JSON object"}}) {
        std::string got;try{parseCatchSettings(text);}catch(const std::invalid_argument& error){got=error.what();}
        check(got.find(reason)!=std::string::npos,"refused "+text+": "+got);
    }
    // The log line at every Catch.
    {
        CatchSettings builtIn;const auto line=describeCatch(builtIn,"shinecon-fit-d",true);
        check(line=="Catch: viewer shinecon-fit-d; fit k1 0.13, k2 0, picture 1 by 1 of each eye, 0 of its width outward (built in); test picture off","log line: "+line);
        auto file=parseCatchSettings(R"({"fit":{"pictureHeight":0.8,"picturesApart":0.02},"testPicture":true,"recordMotion":true})");
        const auto other=describeCatch(file,"cardboard-default",false);
        check(other.find("picture 1 by 0.8 of each eye, 0.02 of its width outward")!=std::string::npos && other.find("(hidden Catch settings)")!=std::string::npos &&
              other.find("not applied")!=std::string::npos && other.find("test picture on")!=std::string::npos && other.find("motion recorded")!=std::string::npos,"log line: "+other);
    }
    // The test picture: grid, circles and edges at the same place in both eyes (only the L and R marks and the tint differ).
    for(const auto [width,height]:{std::pair{1920u,1080u},std::pair{2208u,1242u}}) {
        const std::size_t stride=width*4;std::vector<std::uint8_t> picture(stride*height);
        check(makeTestPicture(width,height,picture.data(),stride,picture.size()),"test picture made");
        const unsigned eye=width/2,glyph=std::max(1u,std::min(eye,height)/40);std::size_t white=0,differ=0;
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<eye;++x) {
            if(x<9*glyph && y<11*glyph)continue;
            const bool l=picture[y*stride+x*4]==255 && picture[y*stride+x*4+1]==255,r=picture[y*stride+(x+eye)*4]==255 && picture[y*stride+(x+eye)*4+1]==255;
            white+=l;differ+=l!=r;
        }
        check(differ==0 && white>std::size_t(eye)*height/50,"test picture alike in both eyes at "+std::to_string(width));
        std::vector<std::uint8_t> startup(stride*height);makePattern(width,height,startup.data(),stride,startup.size());
        check(startup!=picture,"the startup pattern is unchanged and different from the test picture");
    }
    if(failures){std::fprintf(stderr,"%d checks failed\n",failures);return 1;}
    std::puts("catch settings: fit and picture size from the hidden file, built-in values unchanged, faults refused, test picture in both eyes");
    return 0;
}
