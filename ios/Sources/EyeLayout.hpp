// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
// What is drawn over the picture during a desktop session (row 1078, Daniel: "anything that uses the 3D mode and is
// 2D should be shown in both eyes at the exact same position if relevant to the person whearing it inside the viewer
// hardware, and the ones to close live outside it if accessed by the phone").
// Each element for the person in the viewer is placed once, in one eye's own coordinates, and drawn in both halves
// of the panel at that same place. Controls worked by hand (the decoder choice's buttons, Go back after the session
// ended) are not part of the eyes' picture and are laid out by the screen on their own. No Stop is drawn during a
// session: leaving the app (the Home button) stops it.
namespace flatheadset {
struct EyeRect { double x=0, y=0, width=0, height=0; };
enum class EyeElement {
    Status,          // "Waiting for the desktop picture…", "Software decoding…", every session status and failure.
    DecoderQuestion, // The hardware decoder failed: the question the person answers with the buttons.
    CodecNotice,     // HEVC not offered, or not usable on this phone: H.264 is shown.
    PoseBand,        // iStereoVR: the head tracking state, its source and rate, and the volume buttons line (round 8).
    Menu,            // iStereoVR's on-screen menu (OsdMenu.hpp): recenter and brightness, only while it is open.
    EndKeys,         // iStereoVR's end screen (continuation 12, settled point 2): "Press a volume button to go back."
};
inline constexpr std::array<EyeElement,6> EyeElements{EyeElement::Status,EyeElement::DecoderQuestion,EyeElement::CodecNotice,EyeElement::PoseBand,EyeElement::Menu,
    EyeElement::EndKeys};
// The element's place inside one eye, in fractions of that eye's width and the panel's height.
inline EyeRect eyePlace(EyeElement element) {
    switch(element) {
        // Room for the longest failure (its reason and where the log is), above the hand-worked Go back button.
        case EyeElement::Status:return {0.06,0.10,0.88,0.62};
        // Above the two hand-worked buttons of the decoder choice (from 0.60 of the height down).
        case EyeElement::DecoderQuestion:return {0.06,0.08,0.88,0.44};
        case EyeElement::CodecNotice:return {0.06,0.08,0.88,0.36};
        // As the Android arm's PoseStatusView: a band along the bottom, 12 points in from each eye's sides. Its sides are
        // these; its height is its text's (continuation 14, settled point 9: bandInBothEyes below), this share only the room
        // five lines of 12 points take on the iPhone 8 Plus.
        case EyeElement::PoseBand:return {0.03,0.825,0.94,0.175};
        // In the middle of each eye's picture, above the band. As wide as the look approved on 2026-12-22 draws it (280 of the iPhone 8
        // Plus's 368 points); its height leaves the menu and its notice room over a band of eleven lines (osd-menu-test).
        case EyeElement::Menu:return {0.12,0.21,0.76,0.445};
        // Under the end text (Status), above the hand-worked Go back button (handPlace below); one line at 15 points (our
        // placement; eye-layout-test judges it against both rectangles).
        case EyeElement::EndKeys:return {0.06,0.73,0.88,0.08};
    }
    return {};
}
// The two buttons worked by hand once the phone is out of the viewer, across the whole panel, on a view of WIDTH x HEIGHT
// points: the decoder choice's software button and Go back (the decoder choice, the end screen).
enum class HandControl { Software, GoBack };
inline EyeRect handPlace(HandControl control,double width,double height) {
    if(control==HandControl::Software)return {20,height*0.60,width-40,height*0.20};
    return {20,height*0.82,width-40,height*0.14};
}
// The element in both halves of a view of WIDTH x HEIGHT points: the left eye's rectangle, then the right eye's, the
// right one exactly half the width further, so both eyes see it at the same place.
inline std::array<EyeRect,2> inBothEyes(EyeElement element,double width,double height) {
    const auto place=eyePlace(element);const double eye=width/2;
    const EyeRect left{place.x*eye,place.y*height,place.width*eye,place.height*height};
    return {left,EyeRect{left.x+eye,left.y,left.width,left.height}};
}
// The band as high as its text (continuation 14, settled point 9; a fixed share held the English to the last point, and a
// longer language would have lost its last lines): TEXTHEIGHT is the text laid out at the band's width, and the band stands
// on the panel's bottom edge, BandPadding over and under the text, the same in both eyes; at most the whole panel.
inline constexpr double BandPadding=3; // Points (ours).
// The text inside an element's rounded card (continuation 19, the look; points, ours): BandRail is the coloured edge at the band's left.
inline constexpr double CardInset=10,BandRail=4;
// The cards of the desktop itself begin with a line of their own: the mode's badge at the left, a mark at the right.
inline constexpr double HeadTop=8,HeadHeight=26,BadgeWidth=150;
inline constexpr bool headed(EyeElement element){return element==EyeElement::Status || element==EyeElement::DecoderQuestion || element==EyeElement::CodecNotice;}
struct CardHead { EyeRect badge,sign,name,mark; }; // SIGN, NAME: the mode's, inside the badge.
inline CardHead cardHead(const EyeRect& card) {
    const EyeRect badge{card.x+CardInset,card.y+HeadTop,BadgeWidth,HeadHeight};
    return {badge,{badge.x+10,badge.y+4,HeadHeight-8,HeadHeight-8},{badge.x+HeadHeight+8,badge.y,badge.width-HeadHeight-18,badge.height},{card.x+card.width-CardInset-HeadHeight,badge.y,HeadHeight,HeadHeight}};
}
inline EyeRect cardText(EyeElement element,const EyeRect& card) {
    if(headed(element)){const double head=HeadTop+HeadHeight+4;return {card.x+CardInset,card.y+head,card.width-2*CardInset,card.height-head-CardInset};}
    if(element==EyeElement::PoseBand)return {card.x+BandRail+CardInset,card.y+BandPadding,card.width-BandRail-2*CardInset,card.height-2*BandPadding};
    return {card.x+CardInset,card.y,card.width-2*CardInset,card.height};
}
inline std::array<EyeRect,2> bandInBothEyes(double width,double height,double textHeight) {
    auto eyes=inBothEyes(EyeElement::PoseBand,width,height);
    const double h=textHeight+2*BandPadding<height?textHeight+2*BandPadding:height;
    for(auto& e:eyes){e.y=height-h;e.height=h;}
    return eyes;
}
}
