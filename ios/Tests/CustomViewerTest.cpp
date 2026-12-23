// SPDX-License-Identifier: GPL-3.0-or-later
// Row 1106, the Custom viewer: its geometry by touch, each eye's picture kept in shape, the calibration scene's curve,
// the saved profile and its rules, the pages' text and buttons; row 1104, which screens are told to align the phone's
// corners with the viewer's. Round 4 added sections 10 to 13 and rewrote 8.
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
// The profiles in TEXT; a file refused whole is a failure of its own, never an abort.
ProfileFile readOrFail(const std::string& text) {
    try {return readProfiles(text);}
    catch(const FileFault& fault){check(false,std::string("the whole file was refused (")+reasonName(fault.reason)+")");return {};}
}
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
        // The pages need a picture of at least PagePicturePoints (round 5, N7): the right eye keeps that picture's width.
        check(problem(e.geometry()).empty() && near(e.geometry().middle,1920-Line*PagePicturePoints/PageLinePoints*(W/2.0)/H),"the middle stops where the right eye keeps the picture the pages need");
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
        check(curveValue(0.13)=="+0.13" && curveValue(0)=="0.00" && curveValue(-0.12)=="-0.12" && curveLabel(0.13)=="+0.13 (D)" && curveLabel(0)=="0.00 (A)"
              && curveLabel(-0.12)=="-0.12 (C)" && curveLabel(0.14)=="+0.14 (E)" && curveLabel(0.12)=="+0.12 (B)" && curveLabel(0.05)=="+0.05","the screen shows the value; the log keeps October's letters");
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
    // 8. The saved profile: written, read back and loaded as the viewer, kept per viewer, phone and side; a fault of the
    // whole file refused with its reason; a profile the reader cannot take skipped, named, kept, the others usable.
    {
        Editor e(starting(W,H),Line);e.begin(1060,540);e.move(1120,540);e.end();e.begin(10,540);e.move(40,540);e.end();
        Geometry g=e.geometry();g.k1=0.13;
        const Profile shinecon{"VR Shinecon","iPhone10,5",g,Orientation::LandscapeRight};
        ProfileFile file;bool replaced=true;
        check(saved(file,shinecon,replaced)==Reason::None && !replaced && file.profiles.size()==1,"a new profile is added");
        const auto text=profilesText(file);
        const auto back=readOrFail(text);
        check(back.profiles.size()==1 && back.skipped.empty() && back.profiles[0].viewer=="VR Shinecon" && back.profiles[0].phone=="iPhone10,5"
              && back.profiles[0].orientation==Orientation::LandscapeRight && back.profiles[0].geometry.gap==120 && back.profiles[0].geometry.left==30
              && back.profiles[0].geometry.k1==0.13,"the profile reads back as it was saved, its side included");
        check(profilesText(back)==text,"and writes back the same bytes");
        const auto* found=find(back.profiles,"VR Shinecon","iPhone10,5",W,H);
        check(found && !find(back.profiles,"VR Shinecon","iPhone10,1",W,H) && !find(back.profiles,"VR Shinecon","iPhone10,5",1334,750),"kept per viewer and phone");
        const auto begins=startingFrom(back.profiles,"VR Shinecon","iPhone10,5",W,H,Orientation::LandscapeRight),plain=starting(W,H);const auto same=[](const Geometry& a,const Geometry& b){return a.gap==b.gap && a.left==b.left && a.k1==b.k1;};
        check(same(begins,shinecon.geometry) && !same(plain,shinecon.geometry) && same(startingFrom(back.profiles,"VR Shinecon","iPhone10,5",W,H,Orientation::LandscapeLeft),plain) && same(startingFrom(back.profiles,"VR Shinecon","iPhone10,1",W,H,Orientation::LandscapeRight),plain)
              && same(startingFrom(back.profiles,"VR Shinecon","iPhone10,5",1334,750,Orientation::LandscapeRight),starting(1334,750)) && same(startingFrom(back.profiles,"","iPhone10,5",W,H,Orientation::LandscapeRight),plain),"a new profile starts from the one in use, on the side, the phone and the panel it was made for; else from a new viewer");
        const Profile fallbackOnlyForTheChecks{};if(!found)found=&fallbackOnlyForTheChecks;
        const auto viewer=found->viewer.empty()?std::make_shared<Viewer>():makeCustomViewer(*found,W,H);
        const auto c=fit(g);
        check(viewer->mode==LensMode::Custom && viewer->custom.leftX==c.leftX && viewer->custom.rightX==c.rightX && viewer->custom.width==c.width && viewer->custom.k1==c.k1
              && viewer->customName=="VR Shinecon" && viewer->customOrientation==Orientation::LandscapeRight,"the saved profile loads as the viewer");
        check(viewer->customDescription.find("\"VR Shinecon\" for iPhone10,5 1920x1080 landscapeRight")!=std::string::npos && viewer->customDescription.find("left 30.0")!=std::string::npos
              && viewer->customDescription.find("spacing 120.0")!=std::string::npos && viewer->customDescription.find("k1 +0.13 (D)")!=std::string::npos,
              "a Catch's log names the profile and its numbers ("+viewer->customDescription+")");
        check(useReason(*found,W,H,Orientation::LandscapeRight)==Reason::None && useReason(*found,W,H,Orientation::LandscapeLeft)==Reason::OtherOrientation
              && useReason(*found,1334,750,Orientation::LandscapeRight)==Reason::OtherPanel,"used only on its panel and its side; the other side is refused with its reason");
        Profile again=shinecon;again.geometry.gap=60;auto list=back;
        check(saved(list,again,replaced)==Reason::None && replaced && list.profiles.size()==1 && list.profiles[0].geometry.gap==60,"saving the same viewer on the same phone replaces it");
        Profile other=shinecon;other.viewer="Cardboard v2";
        check(saved(list,other,replaced)==Reason::None && !replaced && list.profiles.size()==2,"another viewer is kept beside it");
        auto fault=[](const std::string& text)->std::pair<Reason,long long>{try{readProfiles(text);}catch(const FileFault& f){return {f.reason,f.at};}return {Reason::None,-2};};
        const auto json=fault("{\"format\": ");
        check(json.first==Reason::FileNotJson && json.second>=0,"not JSON: the whole file refused, with the byte where reading stopped ("+std::to_string(json.second)+")");
        check(fault(R"({"format":"flatheadset-viewer-profiles","version":2,"profiles":[]})").first==Reason::FileNewer,"a newer version's file: refused as newer");
        check(fault(R"({"format":"another","version":1,"profiles":[]})").first==Reason::FileNotProfiles && fault("[]").first==Reason::FileNotProfiles,"not a viewer profiles file: refused");
        check(fault(std::string(MaxFileBytes+1,' ')).first==Reason::FileTooLarge,"larger than 1 MiB: refused before it is parsed");
        check(fault("{\"format\":\"\xff\xfe\"}").first==Reason::FileNotText,"bytes that are not UTF-8: refused as not text, so no raw byte reaches a sentence");
        auto skippedFor=[&](const std::string& from,const std::string& to)->Reason{
            const auto two=readOrFail(with(profilesText(list),from,to));
            if(two.profiles.size()!=1 || two.skipped.size()!=1){check(false,"one of two profiles skipped for "+to);return Reason::None;}
            return two.skipped[0].reason;
        };
        check(skippedFor("\"curve\": {","\"extra\": 1, \"curve\": {")==Reason::Entries,"an unknown member: that profile skipped, the other read");
        check(skippedFor("\"spacing\": 60.0","\"spacing\": 1700.0")==Reason::Room,"a spacing that leaves an eye no room: skipped as Room");
        check(skippedFor("\"viewer\": \"VR Shinecon\"","\"viewer\": \"\"")==Reason::Name,"an empty name: skipped as Name");
        check(skippedFor("\"orientation\": \"landscapeRight\"","\"orientation\": \"upsideDown\"")==Reason::OrientationUnknown,"an orientation it does not know: skipped");
        check(skippedFor("\"viewer\": \"Cardboard v2\"","\"viewer\": \"VR Shinecon\"")==Reason::Twice,"the same viewer twice for one phone: the second skipped");
        check(readOrFail(R"({"format":"flatheadset-viewer-profiles","version":1,"profiles":[]})").profiles.empty(),"an empty list reads");
    }
    // 10. A name the app saves is a name it reads (round 4, finding 1): 1 to 64 characters of text, by one rule.
    {
        std::string sixtyFour,seventy;for(int i=0;i<64;++i)sixtyFour+="あ";seventy=sixtyFour;for(int i=0;i<6;++i)seventy+="あ";
        check(nameReason("VR Shinecon")==Reason::None && nameReason(sixtyFour)==Reason::None && nameReason(seventy)==Reason::Name && nameReason("")==Reason::Name
              && nameReason("a\nb")==Reason::Name && nameReason("\xc3")==Reason::Name,"the name rule: 64 characters of text in, 70, empty, a control character or broken UTF-8 out");
        ProfileFile file;bool replaced=false;const auto g=starting(W,H);
        saved(file,Profile{"VR Shinecon","iPhone10,5",g,Orientation::LandscapeRight},replaced);
        check(saved(file,Profile{seventy,"iPhone10,5",g,Orientation::LandscapeRight},replaced)==Reason::Name && file.profiles.size()==1,
              "Save refuses the 70-character name the reader would refuse, before anything is written");
        check(saved(file,Profile{sixtyFour,"iPhone10,5",g,Orientation::LandscapeRight},replaced)==Reason::None,"a 64-character name is saved");
        const auto text=profilesText(file);
        check(readOrFail(text).profiles.size()==2,"and both profiles read back");
        // A longer name written by another hand: that profile is skipped and named; the other stays usable.
        const auto edited=readOrFail(with(text,sixtyFour,seventy));
        check(edited.profiles.size()==1 && edited.profiles[0].viewer=="VR Shinecon" && edited.skipped.size()==1 && edited.skipped[0].reason==Reason::Name
              && edited.skipped[0].viewer==seventy && edited.skipped[0].number==2,"a profile the reader cannot take never locks out the others");
        auto keep=edited;check(saved(keep,Profile{"Cardboard v2","iPhone10,5",g,Orientation::LandscapeLeft},replaced)==Reason::None,"a save beside it works");
        const auto after=readOrFail(profilesText(keep));
        check(after.profiles.size()==2 && after.skipped.size()==1 && after.skipped[0].raw==edited.skipped[0].raw,"and the skipped profile is written back exactly as it was");
    }
    // 11. Bounds (round 4, finding 19): at most 100 profiles; a phone model of at most 64 bytes.
    {
        ProfileFile file;bool replaced=false;const auto g=starting(W,H);unsigned fine=0;
        for(int i=0;i<100;++i)fine+=saved(file,Profile{"Viewer "+std::to_string(i),"iPhone10,5",g,Orientation::LandscapeRight},replaced)==Reason::None;
        check(fine==100 && saved(file,Profile{"Viewer 100","iPhone10,5",g,Orientation::LandscapeRight},replaced)==Reason::Full && file.profiles.size()==100,
              "100 profiles are saved; the 101st is refused with its reason");
        check(saved(file,Profile{"Viewer 7","iPhone10,5",g,Orientation::LandscapeRight},replaced)==Reason::None && replaced,"one of the 100 can still be replaced");
        check(saved(file,Profile{"Viewer 7","iPhone10,5",g,Orientation::LandscapeLeft},replaced)==Reason::Full,"the same name for the other side is another profile, so the 101st, and refused");
        auto big=file;big.profiles.push_back(Profile{"Viewer 100","iPhone10,5",g,Orientation::LandscapeRight});
        const auto read=readOrFail(profilesText(big));
        check(read.profiles.size()==100 && read.skipped.size()==1 && read.skipped[0].reason==Reason::Beyond && read.skipped[0].number==101,
              "a file of 101 profiles: the 101st is skipped, named and kept; the first 100 are read");
        check(saved(file,Profile{"Long phone",std::string(65,'x'),g,Orientation::LandscapeRight},replaced)==Reason::PhoneLong,"a phone model over 64 bytes is refused as too long");
        check(saved(file,Profile{"No phone","",g,Orientation::LandscapeRight},replaced)==Reason::Phone,"a missing phone model is refused as missing");
    }
    // 12. The pages (round 4, findings 6 and 7): every text and button inside a picture, off its edges, the middle line and
    // the borders; the help and the curve once in each eye, at the same place in each picture.
    {
        unsigned bad=0,rects=0,cases=0;
        for(double m:{760.0,960.0,1200.0})for(double gap:{0.0,90.0,250.0})for(double left:{0.0,80.0})for(double top:{0.0,120.0})for(bool scene:{false,true}) {
            Geometry g=starting(W,H);g.middle=m;g.gap=gap;g.left=left;g.right=W-left/2;g.top=top;g.bottom=H-top/3;
            if(!problem(g).empty())continue;
            ++cases;const auto l=layout(g);const auto page=pageRects(g,scene);
            std::vector<Rect> all(page.help.begin(),page.help.end());
            if(scene)all.insert(all.end(),page.curve.begin(),page.curve.end());
            all.insert(all.end(),page.buttons.begin(),page.buttons.end());
            // The page's whole set in each eye, at the same place in each picture (round 5, N2).
            const auto each=buttonsPerEye(scene);
            if(page.buttons.size()!=2*each)++bad;
            else for(std::size_t k=0;k<each;++k)if(!near(page.buttons[k].x-l.eyes[0].x,page.buttons[each+k].x-l.eyes[1].x) || !near(page.buttons[k].y,page.buttons[each+k].y))++bad;
            for(const auto& r:all) {
                ++rects;bool inside=false;
                for(const auto& pic:l.eyes)inside=inside || (r.x>=pic.x+EdgeMarginX*pic.width-1e-6 && r.x+r.width<=pic.x+pic.width-EdgeMarginX*pic.width+1e-6
                                                         && r.y>=pic.y+EdgeMarginY*pic.height-1e-6 && r.y+r.height<=pic.y+pic.height-EdgeMarginY*pic.height+1e-6);
                const bool crosses=(r.x<g.middle && r.x+r.width>g.middle) || (r.x<g.left && r.x+r.width>g.left) || (r.x<g.right && r.x+r.width>g.right)
                                   || (r.y<g.top && r.y+r.height>g.top) || (r.y<g.bottom && r.y+r.height>g.bottom);
                // On the scene page nothing covers the three spheres, at 0.377 to 0.579 of the scene's height.
                bool spheres=false;
                for(const auto& pic:l.eyes)spheres=spheres || (scene && r.x<pic.x+pic.width && r.x+r.width>pic.x
                                                            && r.y<pic.y+0.59*pic.height && r.y+r.height>pic.y+0.37*pic.height);
                if(!inside || crosses || spheres)++bad;
            }
            for(const auto* pair:{&page.help,&page.curve}) {
                if(!scene && pair==&page.curve)continue;
                const auto& a=(*pair)[0];const auto& b=(*pair)[1];
                if(!near(a.x-l.eyes[0].x,b.x-l.eyes[1].x) || !near(a.y-l.eyes[0].y,b.y-l.eyes[1].y) || !near(a.width,b.width) || !near(a.height,b.height))++bad;
            }
        }
        check(cases>=60 && bad==0,"in "+std::to_string(cases)+" pages, "+std::to_string(rects)+" texts and buttons: each inside a picture off its edges, none over the middle line, a border or the scene's spheres, the help and curve at the same place in both eyes ("+std::to_string(bad)+" wrong)");
    }
    // 12b. Round 5: the curve's ends are said, Save writes only what the reader reads, a profile is found for its side.
    {
        check(curveAtLimit(CurveLeast,-1) && curveAtLimit(CurveMost,1) && !curveAtLimit(CurveLeast,1) && !curveAtLimit(0.13,1) && !curveAtLimit(0.13,-1),
              "a press at either end of the curve is told as the end; every other press moves it");
        ProfileFile file;bool replaced=false;const auto g=starting(W,H);
        saved(file,Profile{"Left","iPhone10,5",g,Orientation::LandscapeLeft},replaced);
        saved(file,Profile{"Left","iPhone10,5",g,Orientation::LandscapeRight},replaced);
        const auto left=Orientation::LandscapeLeft,right=Orientation::LandscapeRight;
        const auto* a=find(file.profiles,"Left","iPhone10,5",W,H,&left);const auto* b=find(file.profiles,"Left","iPhone10,5",W,H,&right);
        check(a && b && a!=b && a->orientation==left && b->orientation==right,"one name kept once per side, each found for its own side");
        std::string text;
        check(writable(file,text)==Reason::None && readOrFail(text).profiles.size()==2,"a file Save would write is read back whole");
        Skipped big;big.number=3;big.reason=Reason::EntryLarge;big.raw="{\"pad\":\""+std::string(MaxFileBytes,'x')+"\"}";
        file.skipped.push_back(big);Slot slot;slot.skipped=true;slot.index=file.skipped.size()-1;file.order.push_back(slot);
        check(writable(file,text)==Reason::SaveTooLarge,"a save that would make the file larger than the reader takes is refused before writing");
    }
    // 13. The curve buttons (round 4, finding 9): "Bow lines outward" (+1) bows a straight line of the picture further
    // outward and "Bow lines inward" (-1) further inward, at every value on both sides of zero. Read through the app's own
    // mapping on a panel ten times larger, so a whole pixel is a tenth of the bow.
    {
        const int BW=19200,BH=10800;
        auto shown=[&](double k1,int row)->int{ // The panel column where the left eye shows the source column 3000 right of its centre.
            Geometry g=starting(BW,BH);g.k1=k1;const auto c=fit(g);
            int lo=BW/4,hi=BW/2-1;const double target=BW/4+3000;
            while(lo<hi){const int mid=(lo+hi)/2;if(customSample(mid,BH/2+row,BW,BH,c).x<target)lo=mid+1;else hi=mid;}
            return lo;
        };
        auto bow=[&](double k1){return shown(k1,0)-shown(k1,-4000);}; // Its middle against its upper part: above zero bows outward.
        unsigned outward=0,inward=0,values=0;
        for(int i=-20;i<=30;++i) {
            const double k=i/100.0;++values;
            const double up=stepCurve(k,1),down=stepCurve(k,-1);
            if(up==k || bow(up)>bow(k))++outward;
            if(down==k || bow(down)<bow(k))++inward;
        }
        check(outward==values && inward==values,"\"Bow lines outward\" bows them outward and \"Bow lines inward\" inward at all "+std::to_string(values)+" values from -0.20 to +0.30 ("
              +std::to_string(outward)+" and "+std::to_string(inward)+")");
        check(bow(0.13)>0 && bow(-0.12)<0 && bow(0)==0,"a positive curve bows the picture's lines outward, a negative one inward, zero leaves them straight");
    }
    // 14. Row 1104: the phones told to align the phone's corners with the viewer's are those whose screen has a fit of
    // its own (Apple's 5.5 inch panel); no other phone is told, and nothing else changes for them.
    {
        check(fillsFittedViewerTray(1920,1080,401),"Apple's 5.5 inch panel (iPhone 6 Plus to 8 Plus) fills the fitted viewer's tray");
        check(!fillsFittedViewerTray(1334,750,326) && !fillsFittedViewerTray(2340,1080,409) && !fillsFittedViewerTray(1920,1080,0),"other screens are not told (no recorded design for them)");
        check(builtInFit(1920,1080,401).picturesApart==FHFitApplePlus.picturesApart && builtInFit(1334,750,326).k1==FHFitBuiltIn.k1,"the built-in fits are unchanged");
    }
    std::cout<<(failures?"custom viewer: "+std::to_string(failures)+" checks failed":"custom viewer: all checks passed")<<"\n";
    return failures?1:0;
}
