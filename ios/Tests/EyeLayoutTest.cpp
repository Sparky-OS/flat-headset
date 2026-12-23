// SPDX-License-Identifier: GPL-3.0-or-later
// Every 2D element drawn for the person in the viewer is in both eyes at the same place (row 1078), on the iPhone
// 8 Plus's panel in points and in pixels: the right eye's copy is the left eye's moved by exactly half the width,
// each copy stays inside its own eye's half, and the copies never cross the middle.
#include "../Sources/EyeCard.hpp"
#include "../Sources/EyeLayout.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <tuple>
#include <utility>
using namespace flatheadset;
int main() {
    int failures=0;
    auto check=[&](bool ok,const std::string& what){if(!ok){std::fprintf(stderr,"FAIL %s\n",what.c_str());++failures;}};
    const char* names[]={"status","decoder question","codec notice","pose band","menu","end keys"};
    for(const auto [width,height]:{std::pair{736.0,414.0},std::pair{1920.0,1080.0}}) {
        for(const auto element:EyeElements) {
            const auto [left,right]=inBothEyes(element,width,height);
            const std::string name=std::string(names[static_cast<int>(element)])+" at "+std::to_string(static_cast<int>(width));
            check(std::fabs(right.x-left.x-width/2)<1e-9 && right.y==left.y && right.width==left.width && right.height==left.height,name+": same place in both eyes");
            check(left.x>=0 && left.x+left.width<=width/2 && right.x>=width/2 && right.x+right.width<=width,name+": each copy inside its own eye");
            check(left.y>=0 && left.y+left.height<=height && left.width>0 && left.height>0,name+": inside the panel");
        }
    }
    // The end screen's line lies under the end text and above the hand-worked Go back button, in each eye, judged against the
    // rectangles Desktop.mm lays both out by (continuation 13, settled point 7), and 12 points fit in it; the decoder's
    // question lies above its two buttons, which do not cross.
    for(const auto [width,height]:{std::pair{736.0,414.0},std::pair{1920.0,1080.0}})for(int eye=0;eye<2;++eye) {
        const auto end=inBothEyes(EyeElement::EndKeys,width,height)[eye],status=inBothEyes(EyeElement::Status,width,height)[eye],question=inBothEyes(EyeElement::DecoderQuestion,width,height)[eye];
        const auto back=handPlace(HandControl::GoBack,width,height),software=handPlace(HandControl::Software,width,height);
        check(end.y>=status.y+status.height-1e-9,"end keys: under the end text");
        check(end.y+end.height<=back.y+1e-9,"end keys: above Go back");
        check(end.height>=14.4,"end keys: a line of 12 points fits");
        check(question.y+question.height<=software.y+1e-9 && software.y+software.height<=back.y+1e-9,"the decoder's question above its buttons, one under the other");
        check(back.x>=0 && back.x+back.width<=width && back.y+back.height<=height,"Go back: inside the panel");
    }
    // Continuation 14, settled point 9: the band is as high as its text, on the panel's bottom edge, the same in both eyes: from
    // one line of 12 points (14.4 high) to eleven, more than any state's text stretched to 1.4 times its length takes.
    for(const auto [width,height,line]:{std::tuple{736.0,414.0,14.4},std::tuple{1920.0,1080.0,14.4*1920/736}})for(int n=1;n<=11;++n) {
        const auto [left,right]=bandInBothEyes(width,height,n*line);
        const std::string name="the band with "+std::to_string(n)+" lines at "+std::to_string(static_cast<int>(width));
        check(left.height>=n*line-1e-9,name+": no line is cut");
        check(std::fabs(left.y+left.height-height)<1e-9 && left.y>=0,name+": on the bottom edge, inside the panel");
        check(std::fabs(right.x-left.x-width/2)<1e-9 && right.y==left.y && right.width==left.width && right.height==left.height && left.x>=0 && left.x+left.width<=width/2,name+": the same place in both eyes");
    }
    // Continuation 19, the look: the text stands inside its card, whatever the element; the band's beside its rail.
    for(const auto element:EyeElements)for(const auto& card:inBothEyes(element,736,414)) {
        const auto in=cardText(element,card);
        check(in.x>=card.x+CardInset && in.x+in.width<=card.x+card.width-CardInset+1e-9 && in.y>=card.y && in.y+in.height<=card.y+card.height && (element!=EyeElement::PoseBand || in.x>card.x+BandRail),std::string(names[static_cast<int>(element)])+": its text inside its card");
    }
    // The head of the desktop's own cards: badge, mark and text apart from each other, inside the card.
    for(const auto element:EyeElements)if(headed(element))for(const auto& card:inBothEyes(element,736,414)) {
        const auto head=cardHead(card);const auto in=cardText(element,card);const std::string name=names[static_cast<int>(element)];
        check(head.badge.x>card.x && head.badge.y>card.y && head.badge.x+head.badge.width<head.mark.x && head.mark.x+head.mark.width<card.x+card.width && head.badge.y+head.badge.height<=in.y,name+": the badge, the mark, the text under them");
        check(head.sign.x>head.badge.x && head.sign.x+head.sign.width<head.name.x && head.name.x+head.name.width<head.badge.x+head.badge.width && head.sign.y>=head.badge.y && head.sign.y+head.sign.height<=head.badge.y+head.badge.height,name+": the mode's sign and name inside the badge");
        check(in.height>=5*14.4,name+": five lines of 12 points or more");
    }
    // What a card says decides how it looks: a stop asked for is not a failure, and a state that lost the head tracking is one.
    const auto looks=[](Desk what,EyeTone tone,EyeMark mark){const auto c=cardOf(what);return c.tone==tone && c.mark==mark;};
    check(looks(Desk::Waiting,EyeTone::Plain,EyeMark::Busy),"waiting: plain, something goes on");
    check(looks(Desk::Stopped,EyeTone::Plain,EyeMark::Stopped),"stopped: plain, the stop mark");
    check(looks(Desk::Failed,EyeTone::Failure,EyeMark::Failure),"failed: the failure's");
    check(looks(Desk::Question,EyeTone::Failure,EyeMark::Failure),"the hardware decoder failed: the failure's");
    check(looks(Desk::Notice,EyeTone::Warning,EyeMark::Warning),"H.264 instead of HEVC: a warning");
    using T=pose::StatusText;
    for(const auto s:{T::Pending,T::Active,T::Paused,T::Recenter})check(toneOf(s)==EyeTone::Plain,"the head tracking on its way or paused: plain");
    check(toneOf(T::Stale)==EyeTone::Warning,"no fresh pose: a warning");
    for(const auto s:{T::Unavailable,T::Stopped,T::NoSensor,T::Version,T::Denied,T::PcMissing,T::Timing,T::Lost,T::Invalid,T::Disconnected})check(toneOf(s)==EyeTone::Failure,"no head tracking: a failure");
    if(failures){std::fprintf(stderr,"%d checks failed\n",failures);return 1;}
    std::puts("eye layout: every element in both eyes at the same place");
    return 0;
}
