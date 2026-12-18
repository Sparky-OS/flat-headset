// SPDX-License-Identifier: GPL-3.0-or-later
// Row 1106, the Custom viewer: its geometry by touch, each eye's picture kept in shape, the calibration scene's curve,
// and the saved profile; row 1104, which screens are told to align the phone's corners with the viewer's.
#include "../Viewer/CustomViewer.hpp"
#include "../Viewer/FitProfiles.hpp"
#include "../Viewer/Viewer.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace flatheadset;
using namespace flatheadset::custom;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::cout<<(ok?"PASS: ":"FAIL: ")<<what<<"\n";if(!ok)++failures;}
bool near(double a,double b,double e=1e-6){return std::fabs(a-b)<=e;}
bool outerKept(const Geometry& a,const Geometry& b){return a.left==b.left && a.right==b.right && a.top==b.top && a.bottom==b.bottom;}
std::string refused(const std::string& text){try{parseProfiles(text);}catch(const std::invalid_argument& e){return e.what();}return {};}
// TEXT with the first FROM made TO; a FROM that is not there is a failure of its own, never an abort.
std::string with(std::string text,const std::string& from,const std::string& to) {
    const auto at=text.find(from);
    if(at==std::string::npos){check(false,"the saved profile holds "+from);return text;}
    return text.replace(at,from.size(),to);
}
constexpr int W=1920,H=1080;constexpr double Line=57; // 22 points on an iPhone 8 Plus (2.608 pixels a point).
}
int main() {
    // 1. A new viewer is the whole panel: each eye's picture is its half, and the sampling takes every pixel as it is.
    {
        const auto g=starting(W,H);const auto l=layout(g);
        check(problem(g).empty() && l.scale==1 && l.eyes[0].x==0 && l.eyes[1].x==960 && l.eyes[0].width==960 && l.eyes[0].height==1080,"a new viewer: each eye's picture is its half of the panel");
        const auto c=fit(g);double worst=0;
        for(int y=0;y<H;y+=37)for(int x=0;x<W;x+=29){const auto s=customSample(x,y,W,H,c);worst=std::max({worst,std::fabs(double(s.x)-x),std::fabs(double(s.y)-y),s.visible?0.0:9.0});}
        check(worst<1e-3,"a new viewer shows what Uncorrected shows: every pixel taken as it is (largest difference "+std::to_string(worst)+")");
    }
    // 2. Widening the middle (a slide beside the line, on the picture): only the spacing changes; the outer borders
    // stay; each eye's picture is centred again in what is left of its side.
    {
        Editor e(starting(W,H),Line);
        check(e.begin(1060,540)==Target::Spacing,"a touch beside the middle line, on the picture: the spacing");
        e.move(1120,540);e.end();
        const auto& g=e.geometry();const auto l=layout(g);
        check(g.gap==120 && g.middle==960,"a 60-pixel slide away from the middle widens the spacing by 120, even about the middle");
        check(outerKept(g,starting(W,H)),"widening the middle leaves the outer borders where they were");
        check(near(l.eyes[0].x,0) && near(l.eyes[1].x+l.eyes[1].width,1920),"each picture keeps the outer border of its side (0 and 1920)");
        check(near(l.eyes[0].width,900) && near(l.eyes[0].x+l.eyes[0].width,900) && near(l.eyes[1].x,1020),"each picture fills what is left of its side: 900 wide, ending 60 from the middle");
        check(near(l.eyes[0].y,(1080-l.eyes[0].height)/2),"and is centred again from top to bottom ("+std::to_string(l.eyes[0].y)+" above and below)");
        Editor narrow(g,Line);
        check(narrow.begin(900,540)==Target::Spacing,"the left side's picture works the spacing too");
        narrow.move(930,540);
        check(narrow.geometry().gap==60 && outerKept(narrow.geometry(),g),"a slide towards the middle narrows it, the outer borders kept");
        narrow.move(1100,540);
        check(narrow.geometry().gap==0,"the spacing stops at zero");
    }
    // 3. The middle's place (a touch on the line and a slide): the middle moves alone, the outer borders stay.
    {
        Editor e(starting(W,H),Line);
        check(e.begin(965,300)==Target::Middle,"a touch on the middle line: its place");
        e.move(1165,300);
        const auto& g=e.geometry();const auto l=layout(g);
        check(g.middle==1160 && outerKept(g,starting(W,H)) && g.gap==0,"the middle moves 200 pixels, the outer borders kept");
        check(near(l.eyes[0].width,760) && near(l.eyes[1].width,760) && near(l.eyes[0].x,200) && near(l.eyes[1].x,1160),"both pictures take the narrower side's size, each centred in its own side");
        e.move(4000,300);
        check(problem(e.geometry()).empty() && near(e.geometry().middle,1920-192),"the middle stops where the right eye keeps a tenth of the panel's width");
    }
    // 4. The four outer borders, one by one: each moves alone.
    {
        Editor e(starting(W,H),Line);
        check(e.begin(10,540)==Target::Left,"a touch on the left border");e.move(110,540);e.end();
        check(e.geometry().left==100 && e.geometry().right==1920 && e.geometry().top==0 && e.geometry().bottom==1080 && e.geometry().middle==960,"the left border alone moves");
        check(e.begin(1915,540)==Target::Right,"a touch on the right border");e.move(1835,540);e.end();
        check(e.geometry().right==1840 && e.geometry().left==100,"the right border alone moves");
        check(e.begin(500,20)==Target::Top,"a touch on the top border");e.move(500,80);e.end();
        check(e.geometry().top==60,"the top border alone moves");
        check(e.begin(500,1070)==Target::Bottom,"a touch on the bottom border");e.move(500,1000);e.end();
        check(e.geometry().bottom==1010 && e.geometry().middle==960 && e.geometry().gap==0,"the bottom border alone moves");
        check(e.begin(300,540)==Target::None,"a touch far from the middle and from the borders moves nothing");
    }
    // 5. Each eye keeps its shape: one factor for both eyes and both directions, in every geometry the editor allows.
    {
        unsigned bad=0,cases=0;
        for(double m:{760.0,960.0,1200.0})for(double gap:{0.0,90.0,250.0})for(double left:{0.0,80.0})for(double top:{0.0,120.0}) {
            Geometry g=starting(W,H);g.middle=m;g.gap=gap;g.left=left;g.right=W-left/2;g.top=top;g.bottom=H-top/3;
            if(!problem(g).empty())continue;
            ++cases;
            const auto l=layout(g);
            if(!near(l.eyes[0].width/l.eyes[0].height,960.0/1080.0,1e-9) || l.eyes[0].width!=l.eyes[1].width || l.eyes[0].height!=l.eyes[1].height)++bad;
            // Through the sampling: 100 pixels to the side and 100 pixels down from a picture's centre reach the source
            // the same distance away (no curve).
            const auto c=fit(g);
            for(unsigned eye=0;eye<2;++eye) {
                const double cx=l.eyes[eye].x+l.eyes[eye].width/2,cy=l.eyes[eye].y+l.eyes[eye].height/2;
                const auto o=customSample(cx,cy,W,H,c),r=customSample(cx+100,cy,W,H,c),d=customSample(cx,cy+100,W,H,c);
                if(!near(r.x-o.x,d.y-o.y,1e-3) || !near(r.y,o.y,1e-3) || !near(d.x,o.x,1e-3))++bad;
            }
        }
        check(cases>=30 && bad==0,"each eye keeps its shape in "+std::to_string(cases)+" geometries ("+std::to_string(bad)+" stretched or squeezed)");
    }
    // 6. The curve means what it meant in October and in the fitted viewer: at the whole panel with k1 0.13, every
    // pixel samples within a pixel of the fitted viewer's built-in curve (FFmpeg's half-pixel convention there).
    {
        auto g=starting(W,H);g.k1=0.13;const auto c=fit(g);double worst=0;
        for(int y=0;y<H;y+=23)for(int x=0;x<W;x+=31) {
            const auto a=customSample(x,y,W,H,c),b=fittedSample(x,y,W,H);
            if(a.visible && b.visible)worst=std::max({worst,std::fabs(double(a.x)-b.x),std::fabs(double(a.y)-b.y)});
            else if(a.visible!=b.visible && (x%960>2 && x%960<957))worst=std::max(worst,2.0);
        }
        check(worst<=1.0,"k1 0.13 here is the fitted viewer's 0.13 (largest difference "+std::to_string(worst)+" pixels)");
        check(curveLabel(0.13)=="+0.13 · D" && curveLabel(0)=="0.00 · A" && curveLabel(-0.12)=="-0.12 · C" && curveLabel(0.05)=="+0.05"
              && curveLabel(0.14)=="+0.14 · E" && curveLabel(0.12)=="+0.12 · B","October's letters on their steps");
        check(near(stepCurve(0.13,1),0.14) && near(stepCurve(0.30,1),0.30) && near(stepCurve(-0.20,-1),-0.20) && near(stepCurve(0.0,-12),-0.12),"steps of 0.01 from -0.20 to +0.30");
    }
    // 7. The calibration scene: the grid, and the three spheres in October's depth order (blue behind the screen, amber
    // at it, green in front), read from each eye's own pixels.
    {
        std::vector<std::uint8_t> p(static_cast<std::size_t>(W)*H*4);
        check(drawCalibrationScene(W,H,p.data(),W*4,p.size()),"the scene is drawn");
        auto centre=[&](unsigned eye,int r,int g,int b){double sum=0;double n=0;for(int y=0;y<H;++y)for(int x=0;x<960;++x){const auto* q=&p[(static_cast<std::size_t>(y)*W+eye*960+x)*4];if(q[0]==r && q[1]==g && q[2]==b){sum+=x;++n;}}return n?sum/n:-1;};
        // The green sphere in front hides part of the amber one, differently in each eye: the amber one is read by its
        // right edge on its centre row (470), which nothing covers.
        auto rightmost=[&](unsigned eye,int row,int r,int g,int b){int last=-1;for(int x=0;x<960;++x){const auto* q=&p[(static_cast<std::size_t>(row)*W+eye*960+x)*4];if(q[0]==r && q[1]==g && q[2]==b)last=x;}return last;};
        const double blue=centre(0,80,160,240)-centre(1,80,160,240),amber=rightmost(0,470,245,180,75)-rightmost(1,470,245,180,75),green=centre(0,160,220,155)-centre(1,160,220,155);
        check(blue<-1 && std::fabs(amber)<0.5 && green>5,"blue behind (left eye "+std::to_string(blue)+" px to the left), amber at the screen ("+std::to_string(amber)+"), green in front ("+std::to_string(green)+")");
        const auto* grid=&p[(static_cast<std::size_t>(540)*W+90)*4];
        check(grid[0]==45 && grid[1]==52 && grid[2]==63,"a grid line at 90 pixels");
        check(!drawCalibrationScene(W+1,H,p.data(),W*4,p.size()),"an odd width is refused");
    }
    // 8. The saved profile: written, read back, loaded as the viewer; every fault refused with its reason.
    {
        Editor e(starting(W,H),Line);e.begin(1060,540);e.move(1120,540);e.end();e.begin(10,540);e.move(40,540);e.end();
        Geometry g=e.geometry();g.k1=0.13;
        const Profile shinecon{"VR Shinecon","iPhone10,5",g};
        bool replaced=true;auto list=saved({},shinecon,replaced);
        check(!replaced && list.size()==1,"a new profile is added");
        const auto text=profilesText(list);
        const auto back=parseProfiles(text);
        check(back.size()==1 && back[0].viewer=="VR Shinecon" && back[0].phone=="iPhone10,5" && back[0].geometry.gap==120 && back[0].geometry.left==30 && back[0].geometry.k1==0.13,"the profile reads back as it was saved");
        check(profilesText(back)==text,"and writes back the same bytes");
        const auto* found=find(back,"VR Shinecon","iPhone10,5",W,H);
        check(found && !find(back,"VR Shinecon","iPhone10,1",W,H) && !find(back,"VR Shinecon","iPhone10,5",1334,750),"kept per viewer and phone");
        const auto viewer=makeCustomViewer(*found,W,H);
        const auto c=fit(g);
        check(viewer->mode==LensMode::Custom && viewer->custom.leftX==c.leftX && viewer->custom.rightX==c.rightX && viewer->custom.width==c.width && viewer->custom.k1==c.k1 && viewer->customName=="VR Shinecon","the saved profile loads as the viewer");
        bool threw=false;try{makeCustomViewer(*found,1334,750);}catch(const std::runtime_error&){threw=true;}
        check(threw,"a profile of another panel is refused, never stretched to this one");
        Profile again=shinecon;again.geometry.gap=60;list=saved(back,again,replaced);
        check(replaced && list.size()==1 && list[0].geometry.gap==60,"saving the same viewer on the same phone replaces it");
        Profile other=shinecon;other.viewer="Cardboard v2";list=saved(list,other,replaced);
        check(!replaced && list.size()==2,"another viewer is kept beside it");
        const std::string base=text.substr(0,text.find("\"profiles\""));
        check(refused("{")!="","not JSON: refused");
        check(refused(R"({"format":"flatheadset-viewer-profiles","version":2,"profiles":[]})").find("version")!=std::string::npos,"another version: refused");
        const std::string unknown=with(text,"\"curve\"","\"curve\": {\"k3\": 1}, \"extra\"");
        check(refused(unknown)!="","an unknown member: refused ("+refused(unknown)+")");
        const std::string squeezed=with(text,"\"spacing\": 120.0","\"spacing\": 1700.0");
        check(refused(squeezed).find("narrower")!=std::string::npos,"a spacing that leaves an eye no room: refused ("+refused(squeezed)+")");
        std::string twice=profilesText({shinecon,shinecon});
        check(refused(twice).find("twice")!=std::string::npos,"the same viewer twice for one phone: refused");
        const std::string empty=with(text,"\"VR Shinecon\"","\"\"");
        check(refused(empty).find("name")!=std::string::npos,"a profile without a name: refused");
        check(parseProfiles(R"({"format":"flatheadset-viewer-profiles","version":1,"profiles":[]})").empty(),"an empty list reads");
    }
    // 9. Row 1104: the phones told to align the phone's corners with the viewer's are those whose screen has a fit of
    // its own (Apple's 5.5 inch panel); no other phone is told, and nothing else changes for them.
    {
        check(fillsFittedViewerTray(1920,1080,401),"Apple's 5.5 inch panel (iPhone 6 Plus to 8 Plus) fills the fitted viewer's tray");
        check(!fillsFittedViewerTray(1334,750,326) && !fillsFittedViewerTray(2340,1080,409) && !fillsFittedViewerTray(1920,1080,0),"other screens are not told (no recorded design for them)");
        check(builtInFit(1920,1080,401).picturesApart==FHFitApplePlus.picturesApart && builtInFit(1334,750,326).k1==FHFitBuiltIn.k1,"the built-in fits are unchanged");
    }
    std::cout<<(failures?"custom viewer: "+std::to_string(failures)+" checks failed":"custom viewer: all checks passed")<<"\n";
    return failures?1:0;
}
