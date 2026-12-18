// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Sampling.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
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
// The curve's steps on the scene's page: lenscorrection's k1 (k2 0) in steps of 0.01. October's letters (A 0, B +0.12,
// C -0.12, D +0.13 chosen for the Shinecon, E +0.14) go to the log only (round 4: they mean nothing on the screen).
inline constexpr double CurveStep=0.01,CurveLeast=-0.20,CurveMost=0.30;
// The two buttons say what the person sees straight lines do, true at every value (round 4, finding 9): a larger k1 pulls
// a picture's edges in towards its centre, so lines bow outward; a smaller k1 bows them inward. +1 is "Bow lines outward".
double stepCurve(double k1,int steps);
// "+0.13", "0.00", "-0.12": the value as the page shows it.
std::string curveValue(double k1);
// The value with October's letter when it is one ("+0.13 (D)"), for the log.
std::string curveLabel(double k1);

// The landscape the phone sat in when a profile was made: UIKit's names (landscapeLeft: the Home button on the left).
// The view keeps the person's up and left in both, but where the screen sits in the viewer moves by the phone's own
// off-centre screen, which the app does not know; so a profile is used only the way round it was made (round 4).
enum class Orientation { LandscapeLeft, LandscapeRight };
const char* orientationName(Orientation o);

// Why a profiles file, one profile or a Catch is refused; each has its sentence in the app (ViewerSettings.mm, reason
// keys custom_reason_*), so a person reads what failed and what to do, never a bare path or an English token.
enum class Reason {
    None,
    // The whole file: it is never written over while one of these holds.
    FileTooLarge, FileNotText, FileNotJson, FileNotProfiles, FileNewer,
    // One profile: it is kept in the file as it is, named, and the others stay usable.
    Entries, Name, Phone, Panel, Room, Curve, OrientationUnknown, Twice, Beyond,
    // At a Catch, and at Save.
    Missing, OtherPanel, OtherOrientation, Full };
const char* reasonName(Reason r);
// The person's rules for a name, the same for "Save profile" and the reader (round 4, finding 1): 1 to 64 characters,
// UTF-8 text without control characters.
inline constexpr std::size_t MaxNameCharacters=64,MaxModelBytes=64,MaxProfiles=100,MaxFileBytes=1u<<20;
Reason nameReason(const std::string& name);
// Why a geometry cannot be shown (Panel, Room, Curve), or None; problem() gives the same in English words for logs.
Reason geometryReason(const Geometry& g);

// The saved profiles: Documents/viewer-profiles.json, kept per viewer and phone ("phone" is the model identifier,
// such as iPhone10,5, with the panel's size and the orientation it was made in). The file is the person's own data: it
// is written only by "Save profile", never written over when it cannot be read, and a profile this app cannot take is
// kept in it as it was. Its format is written down in ios/README.md.
inline constexpr const char* ProfilesName="viewer-profiles.json";
struct Profile { std::string viewer,phone; Geometry geometry; Orientation orientation=Orientation::LandscapeRight; };
// A profile the reader cannot take: its number in the file (from 1), its name when it has one, why, and its entry as
// it was, written back unchanged.
struct Skipped { std::size_t number=0; std::string viewer; Reason reason=Reason::None; std::string raw; };
struct ProfileFile { std::vector<Profile> profiles; std::vector<Skipped> skipped; };
// A fault of the whole file: its reason, and for FileNotJson the byte where reading stopped.
struct FileFault : std::runtime_error { Reason reason; long long at; FileFault(Reason r,long long position); };
// The file's profiles; a profile with a fault is skipped and named, the others are read (round 4, finding 1); throws
// FileFault for a fault of the whole file.
ProfileFile readProfiles(const std::string& text);
// The file's text: the profiles, then the skipped entries exactly as they were.
std::string profilesText(const ProfileFile& file);
// The profile for VIEWER on PHONE and this panel, or nullptr.
const Profile* find(const std::vector<Profile>& profiles,const std::string& viewer,const std::string& phone,int panelWidth,int panelHeight);
// FILE with P in place of the one of the same viewer, phone and panel, or added; REPLACED says which. Refused with the
// reason (and FILE unchanged) when P's name or geometry would not be read back, or a new profile would pass MaxProfiles.
Reason saved(ProfileFile& file,const Profile& p,bool& replaced);
// Whether a profile can be used at a Catch on this panel and orientation (None, OtherPanel, OtherOrientation, or its
// geometry's reason).
Reason useReason(const Profile& p,int panelWidth,int panelHeight,Orientation now);
// The line a Catch writes to the log (round 4, finding 10): the profile's name, phone, panel, orientation and numbers.
std::string describe(const Profile& p);

// Where the pages put their text and buttons, in panel pixels (round 4, findings 6 and 7): every one inside an eye's
// picture, at least an eighth of the picture's width and a tenth of its height from its edges, so nothing covers the
// middle line, a border or a picture's edge, which the person touches and judges. Text for the person in the viewer is
// drawn once in each eye at the same place in each picture (row 1078): the help on both pages, the curve on the scene
// page; on the scene page nothing covers the scene's three spheres either. The hand-worked buttons: on the place page "Go back" in the left picture and "Calibration scene" in the right;
// on the scene page "The picture's place" and "Save profile" in the left, the two curve buttons in the right.
struct PageRects { std::array<Rect,2> help{},curve{}; std::vector<Rect> buttons; };
PageRects pageRects(const Geometry& g,bool scene);
inline constexpr double EdgeMarginX=0.125,EdgeMarginY=0.10;
}
