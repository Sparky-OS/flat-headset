// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../Viewer/FitProfiles.hpp"
#include <optional>
#include <string>
namespace flatheadset {
// The hidden Catch settings (row 1079): values the main session changes between Catches without a new signed build,
// never a person's option yet. The file is ".catch-settings.json" in the app's Documents folder (hidden from the
// Files app by its leading dot; ios-deploy --upload writes it), read at every Catch:
//   {"fit":{"k1":0.13,"k2":0,"pictureWidth":1,"pictureHeight":1,"picturesApart":0},"testPicture":false,"recordMotion":false}
// Every member is optional and an absent one keeps the built-in value of the screen in use (FitProfiles.hpp). An unknown member, a wrong type, a number
// that is not finite, a picture size that is not above zero or a picturesApart outside -0.25 to 0.25 refuses the Catch with the reason: nothing in the file
// is ignored or replaced behind the main session's back. No file means the built-in values.
struct CatchSettings {
    FHFit fit=FHFitBuiltIn;
    bool testPicture=false;  // The fit's test picture in place of the desktop (Pattern.hpp makeTestPicture).
    bool recordMotion=false; // iStereoVR: Core Motion's readings written to Documents for step C (MotionSensor.h).
    bool fromFile=false;
};
inline constexpr const char* CatchSettingsName=".catch-settings.json";
// TEXT is the file's contents. Throws std::invalid_argument naming the member at fault.
// BUILTIN is the fit of the screen in use, which absent members keep.
CatchSettings parseCatchSettings(const std::string& text,FHFit builtIn=FHFitBuiltIn);
// The settings of one Catch. THERE: the hidden file exists; CONTENTS: what was read of it, or none when it could not be read, which
// refuses the Catch as a faulty file does.
CatchSettings settingsAtCatch(bool there,const std::optional<std::string>& contents,FHFit builtIn);
// The line written to the log at every Catch: the viewer in use, the fit and where it came from.
std::string describeCatch(const CatchSettings& settings,const std::string& viewerProfile,bool fitted);
}
