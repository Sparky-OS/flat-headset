// SPDX-License-Identifier: GPL-3.0-or-later
// Puts the rig's picture on the panel output KRdp creates and makes it full screen there. That output is the one that
// appears after the script started: its name is the panel's identity, which in the tracked row is the phone's own hash.
// Only the rig's picture is moved: any other window a row opens (Display Settings, a viewer) stays where KWin placed it,
// as on a person's desktop (row 1034, continuation 11: moving every normal window here, at every screens change, sent
// Display Settings and its Keep prompt to the phone's screen at each Apply).
// The classes moved are the rig's picture and those a row names in FH_RIG_PLACE_CLASSES (row.sh writes them below).
const classes = ["rig-picture"];
// Classes sent to the panel output and left as they are, not full screen (FH_RIG_PLACE_WINDOWED, row.sh writes them below).
const windowed = [];
const before = workspace.screens.map(output => output.name);
function place() {
    for (const output of workspace.screens) {
        if (before.indexOf(output.name) >= 0) continue;
        for (const window of workspace.windowList()) {
            if (window.normalWindow && classes.indexOf(String(window.resourceClass)) >= 0) {
                workspace.sendClientToScreen(window, output);
                window.fullScreen = true;
            } else if (window.normalWindow && windowed.indexOf(String(window.resourceClass)) >= 0) {
                workspace.sendClientToScreen(window, output);
            }
        }
    }
}
workspace.screensChanged.connect(place);
workspace.windowAdded.connect(place);
place();
