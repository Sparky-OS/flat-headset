// SPDX-License-Identifier: GPL-3.0-or-later
// The Custom viewer's pages under a finger, its Viewer menu and a Catch (round 6, the second reading's findings 3, 4, 5
// and 7): a touch that begins on a button is a slide once it travels more than TapTravelPoints, and the button does
// nothing; work not saved is known to the page; the menu names at most three skipped profiles; a Catch tells this side's
// skipped profile before the other side's usable one. These functions are new in round 6, so the earlier branch cannot
// build this test; its red is shown by cutting each rule out of the new code.
#include "../Viewer/CustomViewer.hpp"
#include <cmath>
#include <cstdio>
#include <string>
using namespace flatheadset::custom;
namespace {
int failures=0;
void check(bool ok,const std::string& what){std::printf("%s: %s\n",ok?"PASS":"FAIL",what.c_str());if(!ok)++failures;}
constexpr int W=1920,H=1080;
// The iPhone 8 Plus in landscape: 736 points across in Standard, 667 under Display Zoom (the reader's recall, round 5).
constexpr double Standard=1920.0/736,Zoomed=1920.0/667;
std::string profile(const std::string& name,const char* side,double spacing=0,const std::string& model="iPhone10,5",int panelWidth=W) {
    return "{\"viewer\":\""+name+"\",\"phone\":{\"model\":\""+model+"\",\"panelWidth\":"+std::to_string(panelWidth)+",\"panelHeight\":1080},\"orientation\":\""+side+
           "\",\"outer\":{\"left\":0,\"right\":"+std::to_string(panelWidth)+",\"top\":0,\"bottom\":1080},\"middle\":{\"place\":"+std::to_string(panelWidth/2)+
           ",\"spacing\":"+std::to_string(spacing)+"},\"curve\":{\"k1\":0.13,\"k2\":0}}";
}
std::string file(const std::string& entries){return "{\"format\":\"flatheadset-viewer-profiles\",\"version\":1,\"profiles\":["+entries+"]}";}
const char* name(Reason r){return reasonName(r);}
}
int main() {
    const double line=PageLinePoints*Standard,travel=TapTravelPoints*Standard;
    // 1. The place page of a new viewer: the left eye's "Go back" spans x 120 to 840, y 605 to 767; the spacing's zone
    // is everything within a quarter of the panel's width of the middle line, x 480 to 1440.
    {
        Editor e(starting(W,H),line);
        const auto buttons=pageRects(e.geometry(),false).buttons;
        const Rect back=buttons[0];
        check(back.x<700 && back.x+back.width>700 && back.y<680 && back.y+back.height>680,"the left eye's Go back covers (700, 680), inside the spacing's zone");
        Touch t(&e,buttons,travel);
        t.begin(700,680);t.move(650,680);t.move(600,680);
        const int pressed=t.end(600,680);
        check(pressed==-1,"a slide that begins on Go back presses nothing (pressed "+std::to_string(pressed)+")");
        check(e.geometry().gap==200 && e.geometry().middle==960,"and it is a slide for the editor: 100 pixels away from the middle widen the spacing by 200 (spacing "+
              std::to_string(e.geometry().gap)+")");
        Touch tap(&e,buttons,travel);
        tap.begin(700,680);
        check(tap.pressed()==0,"a finger resting on Go back shows it pressed");
        tap.move(700+0.5*travel,680);
        const auto before=e.geometry();
        check(tap.end(700+0.5*travel,680)==0,"a tap that travels half the tap distance presses Go back");
        check(!unsaved(before,e.geometry()),"and moves nothing");
        Touch away(&e,buttons,travel);
        away.begin(700,680);away.move(700+2*travel,680);away.move(700,680);
        check(away.end(700,680)==-1,"a touch that travels past the tap distance and comes back is a slide, never a press");
        Editor f(starting(W,H),line);
        Touch picture(&f,buttons,travel);
        picture.begin(700,300);picture.move(690,300);
        check(f.geometry().gap==20,"a slide that begins on the picture moves at once, as before (spacing "+std::to_string(f.geometry().gap)+" after 10 pixels)");
        Touch outside(&f,buttons,travel);
        outside.begin(200,680);outside.move(300,680);
        check(outside.end(300,680)==-1 && f.geometry().gap==20,"a slide that begins on a button outside every zone presses nothing and moves nothing");
        Touch right(&f,buttons,travel);
        right.begin(buttons[3].x+10,buttons[3].y+10);
        check(right.end(buttons[3].x+12,buttons[3].y+10)==3,"a tap on the right eye's Calibration scene presses that button");
    }
    // 2. The scene page has no slide: a tap presses, a slide presses nothing.
    {
        const auto buttons=pageRects(starting(W,H),true).buttons;
        const Rect save=buttons[3];
        Touch tap(nullptr,buttons,travel);
        tap.begin(save.x+20,save.y+20);
        check(tap.end(save.x+21,save.y+20)==3,"the scene page: a tap on Save profile presses it");
        Touch slide(nullptr,buttons,travel);
        slide.begin(save.x+20,save.y+20);slide.move(save.x+20+3*travel,save.y+20);slide.move(save.x+20,save.y+20);
        check(slide.end(save.x+20,save.y+20)==-1,"the scene page: a slide over Save profile presses nothing");
    }
    // 3. Work not saved: any number the page sets, against what the page opened with.
    {
        const auto opened=starting(W,H);auto now=opened;
        check(!unsaved(opened,now),"nothing changed: Go back leaves without a question");
        now.gap=2;check(unsaved(opened,now),"the spacing changed: Go back asks first");
        now=opened;now.k1=0.01;check(unsaved(opened,now),"the curve changed: Go back asks first");
        now=opened;now.top=1;check(unsaved(opened,now),"a border changed: Go back asks first");
    }
    // 4. A profile the person made at the page's smallest pictures under Standard is smaller than the page needs under
    // Display Zoom: the page starts from the whole panel there, and says so (the same sentence as for one made by hand).
    {
        Editor e(starting(W,H),line);
        e.begin(5,540);e.move(5000,540);e.end();e.begin(1915,540);e.move(-5000,540);e.end();
        const double x=e.geometry().left+(e.geometry().middle-e.geometry().left)/2;
        e.begin(x,5);e.move(x,5000);e.end();
        check(pageFits(e.geometry(),line) && !pageFits(e.geometry(),PageLinePoints*Zoomed),"a profile at Standard's smallest pictures ("+
              std::to_string(layout(e.geometry()).eyes[0].height)+" pixels high) does not fit the page under Display Zoom ("+std::to_string(PagePicturePoints*Zoomed)+" needed)");
    }
    // 5. The Viewer menu names at most three skipped profiles, then says how many more there are.
    {
        auto entries=[](int n){std::string s=profile("Usable","landscapeRight");for(int k=0;k<n;++k)s+=",1";return s;};
        const auto two=readProfiles(file(entries(2))),five=readProfiles(file(entries(5)));
        check(menuSkippedShown(two)==2 && menuSkippedShown(five)==3,"two skipped are both named; of five, three are named and two counted");
        std::string list="1";while(list.size()+2<MaxFileBytes-80)list+=",1";
        const auto many=readProfiles(file(list));
        check(menuSkippedShown(many)==3 && many.skipped.size()>500000,"of "+std::to_string(many.skipped.size())+" skipped, three are named");
    }
    // 6. A Catch tells what holds for this side first (the reading's finding 7).
    {
        const Orientation right=Orientation::LandscapeRight,left=Orientation::LandscapeLeft;
        // This side's profile has no room for an eye (skipped); the other side's is usable.
        const auto both=readProfiles(file(profile("Shinecon","landscapeRight",1700)+","+profile("Shinecon","landscapeLeft")));
        check(both.skipped.size()==1 && both.skipped[0].sideKnown && both.skipped[0].side==right,"the reader keeps the side of a skipped profile when it is written");
        auto found=findForCatch(both,"Shinecon","iPhone10,5",W,H,&right);
        check(found.reason==Reason::Room && found.skipped,std::string("phone turned right: this side's skipped profile is told (")+name(found.reason)+"), not the other side's");
        found=findForCatch(both,"Shinecon","iPhone10,5",W,H,&left);
        check(found.reason==Reason::None && found.profile && found.profile->orientation==left,"phone turned left: that side's profile is used");
        found=findForCatch(both,"Shinecon","iPhone10,5",W,H,nullptr);
        check(found.reason==Reason::None && found.profile,"in the menu, with no side: the usable profile counts");
        // A skipped profile whose side is not written is told before the other side's usable one.
        std::string noSide=profile("Shinecon","landscapeRight");noSide.replace(noSide.find("\"orientation\":\"landscapeRight\","),31,"");
        const auto unknown=readProfiles(file(noSide+","+profile("Shinecon","landscapeLeft")));
        found=findForCatch(unknown,"Shinecon","iPhone10,5",W,H,&right);
        check(unknown.skipped.size()==1 && !unknown.skipped[0].sideKnown && found.reason==Reason::Entries,std::string("a skipped profile of unknown side is told first (")+name(found.reason)+")");
        const auto otherOnly=readProfiles(file(profile("Shinecon","landscapeLeft")));
        found=findForCatch(otherOnly,"Shinecon","iPhone10,5",W,H,&right);
        check(found.reason==Reason::OtherOrientation,std::string("only the other side's profile: told as made the other way round (")+name(found.reason)+")");
        const auto otherSkipped=readProfiles(file(profile("Shinecon","landscapeLeft",1700)));
        found=findForCatch(otherSkipped,"Shinecon","iPhone10,5",W,H,&right);
        check(found.reason==Reason::Room,std::string("only the other side's profile, skipped: its reason is told (")+name(found.reason)+")");
        found=findForCatch(readProfiles(file(profile("Shinecon","landscapeRight",0,"iPhone9,2"))),"Shinecon","iPhone10,5",W,H,&right);
        check(found.reason==Reason::OtherPhone,std::string("made on another model with this screen (")+name(found.reason)+")");
        found=findForCatch(readProfiles(file(profile("Shinecon","landscapeRight",0,"iPhone10,5",2340))),"Shinecon","iPhone10,5",W,H,&right);
        check(found.reason==Reason::OtherPanel,std::string("made on a screen of another size (")+name(found.reason)+")");
        found=findForCatch(readProfiles(file(profile("Other","landscapeRight"))),"Shinecon","iPhone10,5",W,H,&right);
        check(found.reason==Reason::Missing,std::string("no profile of that name (")+name(found.reason)+")");
    }
    std::printf(failures?"page touch: %d checks failed\n":"page touch: all checks passed\n",failures);
    return failures?1:0;
}
