// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Sampling.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
// The Custom viewer (row 1106), for a viewer with no QR code or lens profile. Daniel, 2026-12-06: "a "Custom" mode,
// where taping define the geometry of the screen, one can separate more equaly from the center and set outside
// boundries indiviually, top, bottom, left most corner (left of left eye) right most corner (right of right eye)";
// "after setting this, we serve in device calibration, that 3D scene we used to calibrate this one"; "then a button
// "save profile""; "it is paramount that the center spacing can be set in two ways - size and placement, so, swipe in
// the middle but on the picture side and it increase decrease the spacing, tap and swipe the line in the middle to set
// the middle of the screen"; and on widening the middle: "only this size is changed, the picture is recentered on the
// remaining space, the outside borders don't change".
// Everything here is in pixels of the landscape panel (WIDTH x HEIGHT, the left eye's half first, y down), the same on
// the phone and in the host's tests; the screens (Sources/CustomViewerPage.mm) only turn touches into these numbers.
namespace flatheadset::custom {
struct Geometry {
    int panelWidth=0,panelHeight=0;
    double left=0,right=0,top=0,bottom=0;  // The outer boundaries: left of the left eye, right of the right eye, top, bottom.
    double middle=0,gap=0;                // The middle line's place, and the spacing's size, half on each side of it.
    double k1=0,k2=0;                     // The lens curve, FFmpeg lenscorrection's (Sampling.h), from the calibration scene.
};
// A new viewer: the whole panel, the middle at the panel's centre, no spacing, no curve; it shows what "Uncorrected" shows.
Geometry starting(int panelWidth,int panelHeight);
// Each eye's whole picture on the panel. Both eyes are the same size: one factor for both eyes and both directions
// (the stereo contract: an eye is never stretched or squeezed), the largest that fits both eyes' spaces, each picture
// centred in its own space: [left, middle - gap/2] and [middle + gap/2, right] by [top, bottom].
struct Rect { double x=0,y=0,width=0,height=0; };
struct Layout { std::array<Rect,2> eyes{}; double scale=0; };
Layout layout(const Geometry& g);
// What the sampling (Sampling.h customSample) and Metal take for this geometry.
FHCustom fit(const Geometry& g);
// "" when the geometry can be shown, otherwise why not (a profile file that says so is refused with that reason).
// Each eye's space keeps at least MinimumEyeWidth of the panel's width and MinimumHeight of its height.
inline constexpr double MinimumEyeWidth=0.10,MinimumHeight=0.20;
std::string problem(const Geometry& g);

// Touch (row 1106): what a touch that begins at X, Y moves, and how a slide moves it. Zones in panel pixels:
//   the middle line: within LINE of it (a touch and a slide places the middle);
//   an outer boundary: within LINE of it (a slide moves that boundary alone);
//   the spacing: the picture beside the middle, up to a quarter of the panel's width from the line (a slide away from
//   the middle widens it, towards the middle narrows it: the inner edge on the finger's side follows the finger, the
//   other side moves the same, so the spacing stays even about the middle).
// The middle line wins over a boundary, a boundary over the spacing. Every move keeps problem() empty: a slide that
// would break it stops at the last geometry that holds.
enum class Target { None, Middle, Spacing, Left, Right, Top, Bottom };
const char* targetName(Target t);
class Editor {
public:
    // LINE: the zone's half width in panel pixels (the page uses 22 points: Apple's 44-point touch target, halved).
    Editor(Geometry g,double line);
    Target begin(double x,double y);
    void move(double x,double y);
    void end();
    Target target() const {return target_;}
    const Geometry& geometry() const {return g_;}
    void setGeometry(const Geometry& g){g_=g;target_=Target::None;}
private:
    Geometry g_,start_;
    double line_,x0_=0,y0_=0;
    int side_=1;
    Target target_=Target::None;
};

// The calibration scene: the October scene Daniel judged the Shinecon's curve on (the Android arm's test window,
// make-stereo-movie.py: a grid at the screen's depth, a blue sphere behind it, an amber one at it, a green one in front),
// drawn for any panel at its 3-second frame, each eye from its own camera, RGBA, left eye first. The grid's lines are what
// the curve is judged by: straightest is right.
bool drawCalibrationScene(std::uint32_t width,std::uint32_t height,std::uint8_t* rgba,std::size_t stride,std::size_t capacity);
// The curve's steps on the scene's page, and October's letters where a step is one Daniel saw (lenscorrection's k1, k2 0,
// about each eye's centre): C -0.12 (opposite), A 0 (original), B +0.12 (trial), D +0.13 (chosen for the Shinecon on a
// 2340x1080 phone), E +0.14 ("starts to look odd").
inline constexpr double CurveStep=0.01,CurveLeast=-0.20,CurveMost=0.30;
double stepCurve(double k1,int steps);
// "+0.13 · D", "0.00 · A", "+0.05": the value as the page shows it, with October's letter when it is one.
std::string curveLabel(double k1);

// The saved profiles: Documents/viewer-profiles.json, kept per viewer and phone ("phone" is the model identifier,
// such as iPhone10,5, with the panel's size). The file is the person's own data: it is written only by "Save profile",
// never replaced when it cannot be read, and a build never changes it. Its format is written down in ios/README.md.
inline constexpr const char* ProfilesName="viewer-profiles.json";
struct Profile { std::string viewer,phone; Geometry geometry; };
// Throws std::invalid_argument naming the profile and member at fault: not JSON, another format or version, an unknown
// member, a wrong type, a number not finite, an empty name, a geometry problem(), the same viewer twice for one phone.
std::vector<Profile> parseProfiles(const std::string& text);
std::string profilesText(const std::vector<Profile>& profiles);
// The profile for VIEWER on PHONE and this panel, or nullptr.
const Profile* find(const std::vector<Profile>& profiles,const std::string& viewer,const std::string& phone,int panelWidth,int panelHeight);
// PROFILES with P in place of the one of the same viewer and phone, or added; REPLACED says which.
std::vector<Profile> saved(std::vector<Profile> profiles,const Profile& p,bool& replaced);
// The hand-worked controls of the scene page, a bar along the bottom of the phone's own screen (not part of the eyes'
// pictures, row 1078): its height in parts of the screen's height. It is low and lets the scene show through, as the
// grid's lines near the edges are what the curve is judged by ("the edges are worst", October).
inline constexpr double BarHeight=0.125;
}
