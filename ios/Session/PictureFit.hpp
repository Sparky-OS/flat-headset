// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace flatheadset {
// Where one eye of a side-by-side picture stands in one eye's half of the panel: one uniform factor, centred, the rest
// black, never stretched or squeezed (the stereo contract: "A program never stretches or squeezes an eye"). The same
// rule as the Android app's PanelFrameFit. False when the picture cannot be split into two eyes.
struct EyeFit {int x=0,y=0,width=0,height=0;double scale=1.0;};
inline bool fitEye(std::uint32_t pictureWidth,std::uint32_t pictureHeight,std::uint32_t panelWidth,std::uint32_t panelHeight,EyeFit& fit) {
    if(!pictureWidth || pictureWidth%2 || !pictureHeight || pictureWidth>16384 || pictureHeight>16384 || !panelWidth || panelWidth%2 || !panelHeight)return false;
    const double eyeWidth=pictureWidth/2.0,panelEye=panelWidth/2.0;
    fit.scale=std::min(panelEye/eyeWidth,static_cast<double>(panelHeight)/pictureHeight);
    fit.width=std::max(1,static_cast<int>(std::lround(eyeWidth*fit.scale)));
    fit.height=std::max(1,static_cast<int>(std::lround(pictureHeight*fit.scale)));
    fit.x=(static_cast<int>(panelWidth/2)-fit.width)/2;fit.y=(static_cast<int>(panelHeight)-fit.height)/2;
    return true;
}
}
