// SPDX-License-Identifier: GPL-3.0-or-later
// Every 2D element drawn for the person in the viewer is in both eyes at the same place (row 1078), on the iPhone
// 8 Plus's panel in points and in pixels: the right eye's copy is the left eye's moved by exactly half the width,
// each copy stays inside its own eye's half, and the copies never cross the middle.
#include "../Sources/EyeLayout.hpp"
#include <cmath>
#include <cstdio>
#include <string>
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
    // Continuation 12, settled point 2: the end screen's line lies under the end text and above the hand-worked Go back
    // button (Desktop.mm lays it out from 0.82 of the height down), in each eye.
    {
        const auto end=eyePlace(EyeElement::EndKeys),status=eyePlace(EyeElement::Status);
        check(end.y>=status.y+status.height && end.y+end.height<=0.82,"end keys: under the end text, above Go back");
    }
    if(failures){std::fprintf(stderr,"%d checks failed\n",failures);return 1;}
    std::puts("eye layout: every element in both eyes at the same place");
    return 0;
}
