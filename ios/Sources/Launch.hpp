// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string_view>
namespace flatheadset {
// A launch action only, never an authorization or a credential handoff: a link or a quick action opens the
// Computers screen in one of the program's two modes; pairing through KDE Connect and the person's Catch still decide.
enum class LaunchTarget { None, Computers, IStereoVR };
inline constexpr std::string_view CatchLink="flatheadset://catch";
inline constexpr std::string_view IStereoVRLink="flatheadset://vr";
// The Home Screen quick action's type (Info.plist UIApplicationShortcutItems), titled "iStereoVR".
inline constexpr std::string_view IStereoVRShortcut="org.sparkyos.flatheadset.istereovr";
inline bool isCatchLaunch(std::string_view url) { return url == CatchLink; }
inline LaunchTarget linkTarget(std::string_view url) {
    if(url==CatchLink)return LaunchTarget::Computers;
    if(url==IStereoVRLink)return LaunchTarget::IStereoVR;
    return LaunchTarget::None;
}
inline LaunchTarget shortcutTarget(std::string_view type) {
    return type==IStereoVRShortcut?LaunchTarget::IStereoVR:LaunchTarget::None;
}
// What a cold start asks for: the quick action it was started by, else the link; None: its icon.
inline LaunchTarget startTarget(std::string_view shortcut,std::string_view url) {
    const auto target=shortcutTarget(shortcut);return target!=LaunchTarget::None?target:linkTarget(url);
}
// The mode a target opens in; the app's icon and the Catch link are Flat Headset's.
inline bool trackedAt(LaunchTarget target){return target==LaunchTarget::IStereoVR;}
// Cold start and return. A request that arrives before the first screen has appeared (the app was started by the
// link or the quick action) waits and is shown once when it appears; a request while the app runs is shown at once.
// The latest request wins; an unknown one changes nothing.
class LaunchRouter {
public:
    LaunchTarget request(LaunchTarget target) {
        if(target==LaunchTarget::None)return LaunchTarget::None;
        if(!ready_){pending_=target;return LaunchTarget::None;}
        return target;
    }
    LaunchTarget ready() {
        ready_=true;const auto target=pending_;pending_=LaunchTarget::None;return target;
    }
private:
    bool ready_=false;
    LaunchTarget pending_=LaunchTarget::None;
};
}
