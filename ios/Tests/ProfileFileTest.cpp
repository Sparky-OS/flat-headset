// SPDX-License-Identifier: GPL-3.0-or-later
// The profiles file against what a person can make in the Files app, and the pages at the editor's limits (round 5,
// the second reading's N1, N2, N4, N5, N7, N8). Each case runs in a child process: a case that crashes the reader is a
// failed check with its signal, and the cases after it still run. Only functions the branch has had since round 4 are
// used, so the same file shows each fault on the earlier build by what it does.
#include "../Viewer/CustomViewer.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
using namespace flatheadset::custom;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());if(!ok)++failures;}
// CASE in a child; its own checks print there, a crash or an escaped exception is one failure here.
void isolated(const char* name,const std::function<void()>& run) {
    std::fflush(stdout);
    const pid_t child=fork();
    if(child==0) {
        try{run();}catch(const std::exception& e){std::printf("FAIL: %s: an exception escaped the reader: %s\n",name,e.what());std::fflush(stdout);_exit(1);}
        std::fflush(stdout);_exit(failures?1:0);
    }
    int status=0;waitpid(child,&status,0);
    if(WIFSIGNALED(status)){std::printf("FAIL: %s: the reader crashed (signal %d)\n",name,WTERMSIG(status));++failures;}
    else if(!WIFEXITED(status) || WEXITSTATUS(status)!=0)++failures;
}
std::string profile(const std::string& name,const char* side="landscapeRight",const std::string& k2="0") {
    return "{\"viewer\":\""+name+"\",\"phone\":{\"model\":\"iPhone10,5\",\"panelWidth\":1920,\"panelHeight\":1080},\"orientation\":\""+side+
           "\",\"outer\":{\"left\":0,\"right\":1920,\"top\":0,\"bottom\":1080},\"middle\":{\"place\":960,\"spacing\":0},\"curve\":{\"k1\":0.13,\"k2\":"+k2+"}}";
}
std::string file(const std::string& entries){return "{\"format\":\"flatheadset-viewer-profiles\",\"version\":1,\"profiles\":["+entries+"]}";}
Profile made(const std::string& name,Orientation side=Orientation::LandscapeRight) {
    Profile p;p.viewer=name;p.phone="iPhone10,5";p.geometry=starting(1920,1080);p.geometry.k1=0.13;p.orientation=side;return p;
}
bool has(const ProfileFile& f,const std::string& name){for(const auto& p:f.profiles)if(p.viewer==name)return true;return false;}
// The file after Save adds NAME, read back by the reader; false (with a FAIL) when the reader refuses it whole.
bool saveAndRead(ProfileFile& f,const std::string& name,std::string& text,ProfileFile& back) {
    bool replaced=false;
    if(saved(f,made(name),replaced)!=Reason::None){check(false,"Save takes "+name);return false;}
    text=profilesText(f);
    try{back=readProfiles(text);return true;}
    catch(const FileFault& fault){check(false,std::string("after the save the whole file is refused: ")+fault.what());return false;}
}
}
int main() {
    // N1: a number too large for a double in one profile.
    isolated("1e999",[]{
        try {
            const auto f=readProfiles(file(profile("Shinecon")+","+profile("Odd","landscapeRight","1e999")));
            check(has(f,"Shinecon") && f.skipped.size()==1,"a number too large in one profile skips that profile; the other is read");
        } catch(const FileFault& fault){check(false,std::string("a number too large in one profile refuses the whole file: ")+fault.what());}
    });
    // N4a: an escaped DEL in one name, then a Save: the file must still be read, the entry kept as it was written.
    isolated("escaped DEL through a save",[]{
        auto f=readProfiles(file(profile("Shinecon")+","+profile("VR\\u007fX")));
        check(f.skipped.size()==1,"a name holding an escaped DEL is skipped");
        std::string text;ProfileFile back;
        if(saveAndRead(f,"Cardboard",text,back)) {
            check(has(back,"Shinecon") && has(back,"Cardboard"),"after a save the other profiles are still read");
            check(text.find("VR\\u007fX")!=std::string::npos,"the skipped entry is written back with its escape as it was");
        }
    });
    // N4b: a large entry is skipped, and a save keeps the file inside the reader's bound.
    isolated("large skipped entry through a save",[]{
        std::string pad="0";for(int k=1;k<300000;++k)pad+=",0";
        auto f=readProfiles(file(profile("Shinecon")+",{\"viewer\":\"Big\",\"pad\":["+pad+"]}"));
        check(f.skipped.size()==1,"an entry of 600 KB is skipped");
        std::string text;ProfileFile back;
        if(saveAndRead(f,"Cardboard",text,back))check(text.size()<=MaxFileBytes && has(back,"Cardboard"),"after a save the file is "+std::to_string(text.size())+" bytes and read");
    });
    // N5: an entry nested 400,000 deep (800 KB) is skipped without walking it.
    isolated("deeply nested entry",[]{
        const std::string deep=std::string(400000,'[')+std::string(400000,']');
        auto f=readProfiles(file(profile("Shinecon")+","+deep));
        check(has(f,"Shinecon") && f.skipped.size()==1,"an entry nested 400,000 deep is skipped and the other read");
        std::string text;ProfileFile back;
        if(saveAndRead(f,"Cardboard",text,back))check(has(back,"Shinecon") && has(back,"Cardboard"),"and a save keeps the file readable");
    });
    // N4: a skipped profile is kept as the bytes it was read from, in its place in the list.
    isolated("bytes and place",[]{
        const std::string odd="{ \"zeta\" : 1,  \"viewer\" : \"Odd\" }";
        auto f=readProfiles(file(profile("First")+","+odd+","+profile("Third")));
        std::string text;ProfileFile back;
        if(saveAndRead(f,"Fourth",text,back)) {
            const auto first=text.find("\"First\""),o=text.find(odd),third=text.find("\"Third\""),fourth=text.find("\"Fourth\"");
            check(o!=std::string::npos,"the skipped entry is written back byte for byte");
            check(o!=std::string::npos && first<o && o<third && third<fourth,"and in its place: after the first profile, before the third");
        }
    });
    // N8: a profile made for the other side does not replace this side's.
    isolated("one name per side",[]{
        ProfileFile f;bool replaced=false;
        saved(f,made("Shinecon",Orientation::LandscapeLeft),replaced);
        const auto why=saved(f,made("Shinecon",Orientation::LandscapeRight),replaced);
        check(why==Reason::None && !replaced && f.profiles.size()==2,"the same name made for the other side is a second profile, not a replacement");
    });
    // N2: the page's whole set of buttons in each eye, at the same place in each picture.
    isolated("buttons in both eyes",[]{
        const auto g=starting(1920,1080);const auto l=layout(g);
        for(bool scene:{false,true}) {
            const auto page=pageRects(g,scene);const std::size_t each=scene?4:2;
            check(page.buttons.size()==2*each,std::string(scene?"scene":"place")+" page: "+std::to_string(page.buttons.size())+" buttons, "+std::to_string(each)+" in each eye");
            bool same=page.buttons.size()==2*each;
            for(std::size_t k=0;same && k<each;++k)
                same=std::abs((page.buttons[k].x-l.eyes[0].x)-(page.buttons[each+k].x-l.eyes[1].x))<1e-6 && std::abs(page.buttons[k].y-page.buttons[each+k].y)<1e-6;
            check(same,std::string(scene?"scene":"place")+" page: each button at the same place in both pictures");
        }
    });
    // N7: at the smallest geometry the editor allows, no button lies in a line's touch zone, and each is 44 points high.
    isolated("smallest geometry",[]{
        const double line=57,point=line/22;  // 22 points on an iPhone 8 Plus (2.608 pixels a point)
        Editor e(starting(1920,1080),line);
        e.begin(5,540);e.move(5000,540);e.end();      // the left border as far in as it goes
        e.begin(1915,540);e.move(-5000,540);e.end();  // the right border
        e.begin(e.geometry().middle+line+5,540);e.move(5000,540);e.end();  // the spacing as wide as it goes
        e.begin(e.geometry().left+(e.geometry().middle-e.geometry().left)/2,5);e.move(e.geometry().left+(e.geometry().middle-e.geometry().left)/2,5000);e.end();
        e.begin(e.geometry().left+(e.geometry().middle-e.geometry().left)/2,1075);e.move(e.geometry().left+(e.geometry().middle-e.geometry().left)/2,-5000);e.end();
        const auto& g=e.geometry();const auto l=layout(g);
        std::printf("smallest: left %.1f right %.1f top %.1f bottom %.1f middle %.1f spacing %.1f; pictures %.1f x %.1f px (%.1f x %.1f points)\n",
            g.left,g.right,g.top,g.bottom,g.middle,g.gap,l.eyes[0].width,l.eyes[0].height,l.eyes[0].width/point,l.eyes[0].height/point);
        const auto page=pageRects(g,false);
        int inZone=0,low=0;
        for(const auto& b:page.buttons) {
            for(double x:{g.middle,g.left,g.right})if(b.x<x+line && b.x+b.width>x-line)++inZone;
            for(double y:{g.top,g.bottom})if(b.y<y+line && b.y+b.height>y-line)++inZone;
        }
        for(bool scene:{false,true})for(const auto& b:pageRects(g,scene).buttons)if(b.height<44*point-1e-6)++low;
        check(inZone==0,"no button of the place page in a line's touch zone ("+std::to_string(inZone)+" overlaps)");
        check(low==0,"every button at least 44 points high ("+std::to_string(low)+" lower)");
    });
    std::printf(failures?"profile file: %d checks failed\n":"profile file: all checks passed\n",failures);
    return failures?1:0;
}
