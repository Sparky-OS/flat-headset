// SPDX-License-Identifier: GPL-3.0-or-later
// Puts the rig's picture on the panel output KRdp creates and makes it full screen there. That output is the one that
// appears after the script started: its name is the panel's identity, which in the tracked row is the phone's own hash.
const before = workspace.screens.map(output => output.name);
function place() {
    for (const output of workspace.screens) {
        if (before.indexOf(output.name) >= 0) continue;
        for (const window of workspace.windowList()) {
            if (window.normalWindow) {
                workspace.sendClientToScreen(window, output);
                window.fullScreen = true;
            }
        }
    }
}
workspace.screensChanged.connect(place);
workspace.windowAdded.connect(place);
place();
