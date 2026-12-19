// SPDX-License-Identifier: GPL-3.0-or-later
// The profiles file against what a person can make in the Files app, and the pages at the editor's limits (round 5,
// the second reading's N1, N2, N4, N5, N7, N8). Each case runs in a child process: a case that crashes the reader is a
// failed check with its signal, and the cases after it still run. Only functions the branch has had since round 4 are
// used, so the same file shows each fault on the earlier build by what it does.
#include "../Viewer/CustomViewer.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <sys/resource.h>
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
        // The case counts only its own failures (round 6: a child had inherited the parent's count, so a case that passed
        // after one that failed was counted failed; its own lines were right).
        failures=0;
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
    // Round 6, the reading's finding 1: the pass that finds the list's end and the pass that splits its entries take the
    // same bytes for structure, so a stray bracket or quote after a plain value refuses the whole file (read as not JSON,
    // never written over) instead of hiding the profiles after it. The reader's three byte cases.
    isolated("the two passes agree",[]{
        const std::string head="{\"format\":\"flatheadset-viewer-profiles\",\"version\":1,\"profiles\":";
        const struct {const char* name;std::string list;long long at;} cases[]={
            {"x[] before a profile","[x[],"+profile("Kept")+"]",65},
            {"a\"]\" before a profile","[a\"]\","+profile("Kept")+"]",65},
            {"a non-breaking space before an array entry","[\xc2\xa0[],"+profile("Kept")+"]",66}};
        for(const auto& c:cases) {
            try {
                const auto f=readProfiles(head+c.list+"}");
                check(false,std::string(c.name)+": the file was read with "+std::to_string(f.profiles.size())+" profile(s) and "+std::to_string(f.skipped.size())+
                      " skipped, so the profile after the stray byte "+(has(f,"Kept")?"is read":"is hidden")+"; the whole file must be refused");
            } catch(const FileFault& fault) {
                check(fault.reason==Reason::FileNotJson && fault.at==c.at,std::string(c.name)+": the whole file is refused as not JSON at byte "+std::to_string(fault.at)+
                      " (expected "+std::to_string(c.at)+")");
            }
        }
    });
    // Round 6, finding 6: a byte-order mark before the file's text is skipped (RFC 8259, 8.1: parsers may ignore it), and a
    // save does not write one.
    isolated("byte-order mark",[]{
        try {
            auto f=readProfiles("\xef\xbb\xbf"+file(profile("Shinecon")));
            check(has(f,"Shinecon"),"a file that starts with a byte-order mark is read");
            std::string text;ProfileFile back;
            if(saveAndRead(f,"Cardboard",text,back))check(text.compare(0,3,"\xef\xbb\xbf")!=0 && has(back,"Shinecon") && has(back,"Cardboard"),"a save writes it without the mark, both profiles read back");
        } catch(const FileFault& fault){check(false,std::string("a file that starts with a byte-order mark is refused whole: ")+fault.what());}
    });
    // Round 6, finding 9: the 16-level bound itself, with an entry far under 64 KiB: 17 levels are skipped unwalked as too
    // deep, 16 are walked (and skipped here only for their unknown member).
    isolated("the 16-level bound",[]{
        auto nested=[](std::size_t levels){return "{\"viewer\":\"Deep\",\"x\":"+std::string(levels-1,'[')+std::string(levels-1,']')+"}";};
        const auto deep=readProfiles(file(profile("Shinecon")+","+nested(MaxEntryDepth+1)));
        check(has(deep,"Shinecon") && deep.skipped.size()==1 && deep.skipped[0].reason==Reason::EntryDeep && deep.skipped[0].raw.size()<100,
              "an entry of "+std::to_string(MaxEntryDepth+1)+" levels and "+std::to_string(nested(MaxEntryDepth+1).size())+" bytes is skipped as too deep, the other read");
        const auto fine=readProfiles(file(profile("Shinecon")+","+nested(MaxEntryDepth)));
        check(fine.skipped.size()==1 && fine.skipped[0].reason==Reason::Entries,"an entry of "+std::to_string(MaxEntryDepth)+" levels is walked (skipped only for its unknown member)");
    });
    // Round 6, finding 11: a save keeps the bytes between the entries it did not change, so a compact file does not grow.
    // 199,999 entries of one byte each: replacing its one profile must keep it near its 400 KB, under the 1 MiB bound.
    isolated("a save keeps the spacing",[]{
        std::string list=profile("Shinecon");list.reserve(list.size()+400000);
        for(int k=0;k<199999;++k)list+=",1";
        const std::string original=file(list);
        auto f=readProfiles(original);
        bool replaced=false;Profile wider=made("Shinecon");wider.geometry.gap=60;
        check(saved(f,wider,replaced)==Reason::None && replaced,"the profile is replaced in place");
        std::string text;const auto why=writable(f,text);
        check(why==Reason::None && text.size()<=original.size()+1024,"after the save the file is "+std::to_string(text.size())+" bytes for "+std::to_string(original.size())+
              " read, and Save takes it ("+reasonName(why)+")");
        check(text.find("1,1,1,1")!=std::string::npos,"the one-byte entries keep their spacing");
        // A hand-made spacing between two profiles is kept too.
        auto two=readProfiles(file(profile("First")+" ,\n\n\t "+profile("Second")));
        check(saved(two,made("Third"),replaced)==Reason::None,"a third profile is added");
        check(profilesText(two).find("}"" ,\n\n\t ""{")!=std::string::npos,"the person's own spacing between two profiles is kept after a save");
    });
    // Round 8, R6-4 of the second reading: a save keeps the file's own bytes before the list and after it (the members'
    // order, their spacing, line ends), as read; only the byte-order mark is not written (RFC 8259, 8.1).
    isolated("a save keeps the file's own top level",[]{
        const std::string head="\xef\xbb\xbf{ \"profiles\"\t:\r\n  [",after="\r\n ,\"version\" : 1 ,\r\n\"format\":\"flatheadset-viewer-profiles\"\r\n}\r\n";
        const std::string text=head+"1 ,\t\n\r 2\r\n]"+after;
        try {
            auto f=readProfiles(text);
            std::string written;ProfileFile back;
            if(saveAndRead(f,"Added",written,back)) {
                const std::string kept=head.substr(3);
                check(written.compare(0,kept.size(),kept)==0,"the bytes before the list are the file's own, the mark left out (got \""+written.substr(0,kept.size())+"\")");
                check(written.size()>=after.size() && written.compare(written.size()-after.size(),after.size(),after)==0,
                      "the bytes after the list are the file's own (got \""+written.substr(written.size()>after.size()+8?written.size()-after.size()-8:0)+"\")");
                check(written.find("1 ,\t\n\r 2")!=std::string::npos && has(back,"Added") && back.skipped.size()==2,"the entries keep their spacing, and the added profile is read back");
            }
            auto unchanged=readProfiles(text);
            check(profilesText(unchanged)==text.substr(3),"a file saved without a change is its own bytes, the mark left out");
            auto empty=readProfiles("{\"format\":\"flatheadset-viewer-profiles\",\n \"version\":1,\n \"profiles\":[ ]\n}");
            check(profilesText(empty)=="{\"format\":\"flatheadset-viewer-profiles\",\n \"version\":1,\n \"profiles\":[ ]\n}","an empty list keeps its own bytes too");
        } catch(const FileFault& fault){check(false,std::string("the file is refused whole: ")+fault.what());}
    });
    // Round 6, finding 8: a curve set by hand outside the buttons' range (-0.20 to +0.30) moves only toward the range, so
    // "Bow lines inward" never bows them less inward (and the reverse); a press away from it changes nothing and is said.
    isolated("a hand-made curve outside the buttons' range",[]{
        check(std::abs(stepCurve(-0.50,-1)+0.50)<1e-9,"at -0.50, Bow lines inward leaves the curve at -0.50 (got "+std::to_string(stepCurve(-0.50,-1))+")");
        check(std::abs(stepCurve(-0.50,1)+0.49)<1e-9,"at -0.50, Bow lines outward steps it to -0.49 (got "+std::to_string(stepCurve(-0.50,1))+")");
        check(std::abs(stepCurve(0.60,1)-0.60)<1e-9 && std::abs(stepCurve(0.60,-1)-0.59)<1e-9,"at +0.60, outward leaves it and inward steps it to +0.59 (got "+
              std::to_string(stepCurve(0.60,1))+" and "+std::to_string(stepCurve(0.60,-1))+")");
        check(curveAtLimit(-0.50,-1) && !curveAtLimit(-0.50,1) && curveAtLimit(0.60,1) && !curveAtLimit(0.60,-1),"a press away from the range is told as the curve's end, a press toward it is not");
        check(std::abs(stepCurve(0.13,1)-0.14)<1e-9 && std::abs(stepCurve(-0.20,-1)+0.20)<1e-9 && std::abs(stepCurve(0.30,1)-0.30)<1e-9,"inside the range nothing changed");
    });
    // Round 6, finding 4: a file of about half a million one-byte entries (1 MiB) is read in bounded work; the menu
    // names only the first three skipped (page-touch-test). The time and the memory are printed, not judged.
    isolated("half a million entries",[]{
        std::string list="1";while(list.size()+2<MaxFileBytes-80)list+=",1";
        const auto text=file(list);
        const auto start=std::chrono::steady_clock::now();
        const auto f=readProfiles(text);
        const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        rusage use{};getrusage(RUSAGE_SELF,&use);
        std::printf("half a million entries: %zu bytes, %zu skipped, read in %.0f ms, the process's largest resident size %ld KiB\n",text.size(),f.skipped.size(),ms,use.ru_maxrss);
        check(f.profiles.empty() && f.skipped.size()==(list.size()+1)/2,"every one of the "+std::to_string(f.skipped.size())+" entries is skipped and kept");
    });
    std::printf(failures?"profile file: %d checks failed\n":"profile file: all checks passed\n",failures);
    return failures?1:0;
}
