// SPDX-License-Identifier: GPL-3.0-or-later
// iStereoVR's entry: the link flatheadset://vr and the Home Screen quick action route to the tracked mode on a cold
// start (held until the first screen appears, shown once) and on return (shown at once); the Catch link keeps the
// flat mode; anything else routes nowhere.
#include "../Sources/Launch.hpp"
#include <cstdio>
#include <string>
using namespace flatheadset;
int main() {
    int failures=0;
    auto check=[&](bool ok,const char* what){if(!ok){std::fprintf(stderr,"FAIL %s\n",what);++failures;}};
    check(linkTarget("flatheadset://vr")==LaunchTarget::IStereoVR,"the iStereoVR link");
    check(linkTarget("flatheadset://catch")==LaunchTarget::Computers,"the Catch link keeps the flat mode");
    for(const char* other:{"flatheadset://vr/","flatheadset://VR","flatheadset://vr?catch=1","https://example.org/vr","flatheadset://","",
                           "flatheadset://catch/x"})
        check(linkTarget(other)==LaunchTarget::None,(std::string("no route for ")+other).c_str());
    check(shortcutTarget("org.sparkyos.flatheadset.istereovr")==LaunchTarget::IStereoVR,"the quick action");
    check(shortcutTarget("org.sparkyos.flatheadset.catch")==LaunchTarget::None && shortcutTarget("")==LaunchTarget::None,"no other quick action");
    // The first page is the mode asked for (continuation 19): the quick action, else the link, else the icon's Flat Headset.
    check(startTarget("org.sparkyos.flatheadset.istereovr","")==LaunchTarget::IStereoVR && startTarget("","flatheadset://vr")==LaunchTarget::IStereoVR && startTarget("","flatheadset://catch")==LaunchTarget::Computers && startTarget("","")==LaunchTarget::None && startTarget("","flatheadset://viewer?p=x")==LaunchTarget::None,"what a cold start asks for");
    check(trackedAt(LaunchTarget::IStereoVR) && !trackedAt(LaunchTarget::Computers) && !trackedAt(LaunchTarget::None),"only iStereoVR's own entries open iStereoVR");
    {   // Cold start by the link: nothing is shown before the first screen, then iStereoVR once.
        LaunchRouter router;
        check(router.request(linkTarget("flatheadset://vr"))==LaunchTarget::None,"cold start: held");
        check(router.ready()==LaunchTarget::IStereoVR,"cold start: shown when the first screen appears");
        check(router.ready()==LaunchTarget::None,"cold start: shown once");
    }
    {   // Cold start by the quick action, with an unknown link after it: the quick action stays.
        LaunchRouter router;
        router.request(shortcutTarget("org.sparkyos.flatheadset.istereovr"));router.request(linkTarget("flatheadset://other"));
        check(router.ready()==LaunchTarget::IStereoVR,"cold start by quick action");
    }
    {   // The latest request wins before the first screen.
        LaunchRouter router;
        router.request(LaunchTarget::IStereoVR);router.request(linkTarget("flatheadset://catch"));
        check(router.ready()==LaunchTarget::Computers,"latest request wins");
    }
    {   // Return: the app runs, so each request is shown at once and nothing is held.
        LaunchRouter router;check(router.ready()==LaunchTarget::None,"plain start shows nothing");
        check(router.request(linkTarget("flatheadset://vr"))==LaunchTarget::IStereoVR,"return by link");
        check(router.request(shortcutTarget("org.sparkyos.flatheadset.istereovr"))==LaunchTarget::IStereoVR,"return by quick action");
        check(router.request(linkTarget("flatheadset://catch"))==LaunchTarget::Computers,"return by the Catch link");
        check(router.ready()==LaunchTarget::None,"nothing held on return");
    }
    if(failures){std::fprintf(stderr,"%d checks failed\n",failures);return 1;}
    std::puts("launch: iStereoVR link and quick action routed on cold start and on return");
    return 0;
}
