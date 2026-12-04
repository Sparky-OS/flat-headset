// SPDX-License-Identifier: GPL-3.0-or-later
// Puts the rig's picture on the panel output KRdp creates and makes it full screen there.
function place() {
    for (const output of workspace.screens) {
        if (output.name.indexOf('is762i-panel') < 0) continue;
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
