# Flat Headset on iPhone

This development target displays a generated left/right picture through Metal and provides a foreground Computers screen for KDE Connect pairing and a paired RDP session with a decoded-frame Metal view.
The received-desktop view is under development; viewer correction now follows the Android fitted shader and pinned Cardboard geometry, pending its hosted compile and optical check.
The generated image is a separate test picture, not evidence of a received desktop.
The left image has a cool background and an L mark; the right has a warm background and an R mark.
Both show their complete outer edges, a grid and a circle measured in pixels, with no texture rescaling.

The unsigned workflow uses the standard hosted macOS image's installed Xcode and prints its image/compiler/SDK versions before checking out the source.
It builds for arm64 iPhone with deployment target iOS 16.0, no signing team and `CODE_SIGNING_ALLOWED=NO`.
No Apple account, certificate, secret or separately downloaded SDK is used by the workflow.
The native shell uses UIKit, Foundation, Security, MetalKit and Metal; the transport links the eight pinned OpenSSL, FreeRDP/WinPR and FFmpeg static libraries.
The app target is `ios/FlatHeadset.xcodeproj`, shared scheme `FlatHeadset`.
Its display name remains **Flat Headset** in every language; its bundle ID is `org.sparkyos.flatheadset`.

To run the portable checks on Linux or macOS:

```sh
python3 ios/Tools/check_localizations.py
cmake -S ios -B build/ios-pattern -DCMAKE_BUILD_TYPE=Debug
cmake --build build/ios-pattern --parallel 4
ctest --test-dir build/ios-pattern --output-on-failure
```

The home-screen icon is the Android launcher drawing (`android/src/main/res/drawable/flat_headset_*.xml`), so both phones show one picture. After changing that drawing, draw the iPhone's picture again (needs `rsvg-convert` and Pillow); `--check` fails when the two differ:

```sh
python3 ios/Tools/make_app_icon.py
python3 ios/Tools/make_app_icon.py --check
```

Xcode compiles `Pattern.metal` into the application’s default Metal library.
The Objective-C++/Metal/UIKit portion requires Apple's SDK and is compiled only on the hosted Mac.
A passing host test does not prove the Metal render or a native phone launch.
The workflow's literal `xcodebuild` and packaging commands are in [ios-apps.yml](../.github/workflows/ios-apps.yml), which [ios-unsigned.yml](../.github/workflows/ios-unsigned.yml) calls for the Intel host and [ios-unsigned-arm64.yml](../.github/workflows/ios-unsigned-arm64.yml) for the Apple-silicon host.

The artifact `FlatHeadset-unsigned-COMMIT` contains `FlatHeadset-unsigned.ipa`, `SHA256SUMS` and `flat-headset-artifact.json`.
Verify the downloaded IPA with `sha256sum -c SHA256SUMS` before creating the private installation manifest.
The JSON contains the receiver entry (`role`, `path`, `sha256`, `bundle_id`) for the three-program renewal helper.
When all three programs exist, combine their reviewed entries and add the intended phone's `udid` privately; this single-app artifact is not yet a complete renewal manifest.
No UDID, credentials or signing material belongs in the repository or CI artifacts.
Signing and installation occur separately on Linux with the person's free account; unsigned does not mean directly installable.

Native catalogs use `en`, `pl`, `pt-BR`, `fr`, `de`, `es`, `ja`, `ko`, `zh-Hans` and `zh-Hant`.
The checker fails on missing/extra/duplicate/empty keys, a missing language, or any changed product name.
The Computers screen, local-network permission explanation and Metal failure text are localized.
The generated L/R marks identify the test eyes; they are not localized menu words.

The forthcoming receiver retains the Android design: KDE Connect pairing controls a KRdp virtual monitor, FreeRDP receives its desktop, and the actual Cardboard viewer parameters supply lens correction.
The build proof is a step toward that receiver, not a substitute for it.

## Foreground pairing

The Computers screen discovers the desktop's `_kdeconnect._udp` Bonjour service and initiates its TCP connection.
The service's SRV port is the desktop's TCP port despite the service type's UDP suffix.
Only protocol 8 is accepted in this target.
Discovery names and addresses are candidates, never evidence of trust.
The TCP initiator acts as the TLS server, as KDE Connect's LAN protocol requires.
The certificate's device ID, signature, validity, key strength and saved SHA-256 pin are checked before accepting the encrypted identity.
Pair once in our KDE Connect app; it owns the P-256 identity and the paired computers' certificates.
Flat Headset reads those same canonical Keychain records through a provisioned keychain-access group and does not create an identity, pair, forget or save trust itself.
Signing must use the reviewed shared-pairing xtool change: it keeps the receiver's own group first, adds KDE Connect's default group, and refuses if Apple's returned profile does not permit it.
An unsigned build alone cannot prove that entitlement on a phone.
The receiver checks shared trust before opening a socket, after TLS, on every control-loop iteration (normally 200 ms), and before starting a granted RDP session.
A missing, replaced or revoked identity/certificate stops reception with a localized instruction to pair in KDE Connect; no second pairing is offered.
The receiver uses the canonical key only in memory for its foreground TLS endpoint; no secret goes through a launch URL or a second persistent store.
Connections stop when the app leaves the foreground or the Computers screen closes.
**The app opens on the Computers page**: the switch at its top chooses Flat Headset or iStereoVR, and the icon's quick action and the two links choose it too. The other mode opens in the page's place, and the link ends with the page.
The page may be held upright; the desktop, the Custom viewer and the test pattern (under Viewer) are landscape.
Viewer and Codec open as sheets: a choice is in use the moment its row is tapped, and the sheet stays until Done.
What it draws in each state is `Sources/ComputersPage.hpp` (`computers-page-test`): the computers, what goes on, one button at the foot (Catch, or Stop while a desktop is asked for or shown), Disconnect at the top while a link lives or the last computer is looked for, and Viewer and Codec under Setup. While a link lives the Viewer row is grey and the page says to disconnect first. A failure is a card with its sentence, the error's name and where the log is. Pulling the list down searches again.

**The computer last linked is linked again without a tap** (`Sources/LastComputer.hpp`): it is looked for each time the Computers screen comes into view. That is when the screen opens, by the icon's iStereoVR entry or by a plain start, also after iOS ended the app; when a page over it closes (the Custom viewer, the desktop); and when the person comes back to the app with this screen on top. With another page on top at that moment, it is looked for when that page closes. The app keeps, in its own settings, the identity of that computer and the name each linked computer gave once it had proved itself, and never a password, a pin or a certificate; trust stays KDE Connect's and is read at every link.
  - **KDE Connect's identity is read each time this screen comes into view**, each time the person comes back to the app, and at a Catch pressed while the phone has none. So a person who is told to pair in KDE Connect does that, comes back, and the search begins and the last computer is looked for; the screen need not be closed.
  - **A link by itself begins only while this screen is in view.** A computer found while another page is on top stays in the list and is linked when that page closes. A tap links as before.
  - **While it is looked for** the status says "Looking for" and its name; a Catch pressed meanwhile waits for the link. After 10 s (`Relink::LookSeconds`, ours, not measured on a network) it says that the computer was not found, also when another page is on top, with the list as before; one found later is still linked, without a Catch.
  - **Catch with no link looks again** and waits: after "was not found", after a link that failed and after Disconnect. "Pair with this computer before catching its desktop." is said only when there is no last computer.
  - **A link that failed says what happened, in the person's language** and the computer stays remembered: the computer did not answer; a device at its address took the connection and did not complete the link; a computer answered under that name with another identity than the one KDE Connect holds (the app cannot tell which of the two is the person's, and says so by naming neither); the pairing changed during the link; the keychain does not let the app read yet ("interaction not allowed", the one answer a new Catch may change); it refused in another way, or holds more than one KDE Connect identity (both without a cure, since the app knows none); the link ended, or, when a desktop had been asked for, the desktop connection failed; the viewer cannot be used. A search that did not start names the local network access only for Bonjour's number of a policy that denied it (-65570, Apple's TN3179). The reason in the program's words is in the log alone. The computer is forgotten only when its pairing is gone: the phone holds no pin for it, or the computer says that it is not paired or asks to pair. The screen then says to pair in KDE Connect.
  - **That sentence stays until the person acts** on this screen or a link begins; another computer that is found joins the list under it. The reason of a refused Catch stays the same way: "Paired. Tap Catch" does not take its place. After a failed link the Viewer menu opens.
  - **A computer that announces itself again is told.** After a link to the last computer failed, its next announcement links it again, without a tap. A link tries the addresses of every announcement under that identity seen in this search, and the pin decides which of them is the computer, so a second device that announces the same identity cannot keep the paired one from being linked. An address that answered with another identity is not tried again by itself in that search. **A computer is called by the name it gave after it proved itself**; the name on the network is shown only for a computer never linked.
  - **After Disconnect** nothing is linked by itself until the screen comes into view again or Catch is pressed. The list is empty until then, as before.
  - Every one of these decisions is `ComputersScreen`'s, which `last-computer-test` runs; `Computers.mm` reports what happened and does what it is told. `bash ios/Tools/run_glue_test.sh BUILD-FOLDER` runs `Computers.mm` itself on x86-64 Linux with Clang, against computers that answer with real certificates (`Tests/ComputersGlueTest.mm`; `Tests/ObjCStubs/README.md` says what that does not show).
Catch requests a native-panel virtual monitor over that authenticated connection.
The peer must advertise protocol 2 virtual-monitor support and native-panel version 1.
"This computer cannot provide a headset desktop" is said only for an answer that says so. A Catch made before the computer has answered what it offers is kept: the screen says the app is asking, the question goes again every 2 s (`SessionControl::AskSeconds`), the request goes by itself when the answer says yes, and with no answer within 45 s the screen says the computer did not answer (an answer 20 s after the link has been measured).
Only the matching session ID, exact panel, NLA credentials and SHA-256 RDP certificate fingerprint authorize a connection.
The RDP address is the authenticated socket peer, never an address supplied in a reply.
External certificate management enforces that fingerprint even for a certificate trusted by a system CA.
RDP redirection, automatic reconnect, interactive credential prompts and weaker security negotiation are disabled.
Stop releases the session; revoking pairing in KDE Connect, closing the screen, losing the control connection or backgrounding aborts RDP.
A new Catch uses a fresh request and fresh credentials.
Refusals and timeouts are shown in the native language; remote error strings and credentials are not displayed.
Completed GDI paints publish owned BGRA frames to the desktop Metal view.
A connected-session status proves neither a displayed desktop nor lens correction.
The desktop view reports a localized failure if its first picture does not arrive within 45 seconds; the generated picture is never substituted for missing desktop frames.

The workflow now builds the app after its static dependencies in the `iphone-core` job on macos-26.
The `iphone` job retains the portable picture/catalog checks on macos-15.
For a manual native build, pass `FH_CORE_PREFIX` pointing at `build_core.sh`'s `install` directory.
The core is configured with OpenSSL `no-shared no-module no-legacy`; FreeRDP keeps its internal MD4, MD5 and RC4 implementations.
The Linux core build runs known-answer crypto checks, upstream's in-memory NTLM exchange test and mutual-TLS/pinning tests over AF_UNIX socketpairs.
The paired-session test checks grants, rejection paths, certificate pins and context teardown without a network connection.
These checks do not establish Bonjour discovery, Keychain behavior or interoperability with a live desktop on an iPhone.
Those require the native build and a later authorized device session.

Pairing behavior follows the KDE Connect Android `PairingHandler.kt`, `SslHelper.kt` and `LanLinkProvider.java` in this repository, and the desktop's `core/backends/pairinghandler.cpp` and `core/backends/lan/avahidiscovery.cpp`.
Credits: Albert Vaca Cintora, Vineet Garg, the KDE Connect contributors, The OpenSSL Project Authors, and Niels Lohmann.
The vendored JSON parser's version, source and hashes are recorded in `ThirdParty/nlohmann/PROVENANCE.json`; its MIT license is retained.

## Session adapter development

`Session/SessionControl` implements the desktop virtualmonitor protocol and owns revocable grants.
`Session/RdpSession` owns the FreeRDP context, worker, callbacks, event loop and GDI lifetime.
`Sources/Computers.mm` binds them to the Keychain-approved identity and foreground lifecycle.
The native-panel request uses physical landscape pixels, refresh rate and unknown physical dimensions (zero millimetres); `lensProfile` records the selected Android profile ID (`none`, `shinecon-fit-d` or `cardboard-default`).
It does not invent optics or change the transmitted eye layout.
Build the portable session adapter against the same pinned source versions with:

```sh
python3 ios/Tools/fetch_core_sources.py build/core-sources
bash ios/Tools/build_core.sh host build/core-sources build/core-host
```

Run those commands in the isolated Linux build environment with the prerequisites in the build script and four build jobs.
The session adapter and its installed-library/framework closure passed hosted run 44702615908.
The decoded-frame view and first strict VideoToolbox patch passed hosted run 44770385750.
The explicit software-choice callback and UI passed hosted run 44783586937; viewer correction is the next hosted compile.
No device runtime result is claimed here.

### When a connection fails

A failed desktop connection is told with its reason, never as a bare "failed".
`RdpSession::classify` turns FreeRDP's last error into one of five reasons, each with its own sentence in the ten catalogues: the desktop service was not reached, the secure connection was not set up, the desktop did not start in time, the desktop offered has another size than the panel, the computer closed the connection.
The message ends with FreeRDP's own name of the error in square brackets (for example `[ERRCONNECT_CONNECT_FAILED]`), which is what to quote in a report, and with where the log is.
A failure of the KDE Connect link has a sentence for its kind and no brackets; its reason is in the log.

The log is `flat-headset.log` in the app's Documents folder, shown in the Files app under On My iPhone, Flat Headset (`UIFileSharingEnabled` and `LSSupportsOpeningDocumentsInPlace` in `Info.plist`; the packaging check refuses a build without them).
It holds the app's start line with its version and build, each status of a session, why a desktop connection ended, and FreeRDP's own warnings and errors.
It is kept out of backups and bounded: at 256 KiB the file becomes `flat-headset.previous.log` and a new one starts, so two files at most.
To renew the three apps, on the Mac with the phone on its cable: `bash ios/Tools/Mac/renew.sh --work DIR --team ID --fresh-profiles`.
Xcode signs with a profile it already has for as long as that one is valid, so without the switch the apps keep the old end.
The switch moves the cached profiles of our three apps, and no other, into a new `profiles-moved-DATE` folder of DIR (nothing is deleted), and the run prints until when each app works now.
When the new build does not finish, its last lines say in which folder the profiles are and give the one command that puts them back; a profile Xcode fetched meanwhile stays (run against a stand-in of the Mac's tools only).

Over the cable, on the Mac, `bash ios/Tools/Mac/phone-logs.sh --work DIR` copies both files into a new `logs-` folder of DIR and prints their size, their first and last times and the log's last 20 lines, with addresses, identifiers and the phone's name masked and the phone's identifier never shown.
DIR is the `--work` folder of an earlier session: the copy uses the pinned `ios-deploy` that session built there, and fetches, compiles and installs nothing; without one it stops and says to run the session once with that `--work` (an `--unsigned` run builds the tool and installs nothing).
It asks the phone for each file by its own path (`--download=/Documents/flat-headset.log`, then the previous log), refuses and keeps nothing if anything else arrives, and removes its staging folder also when it stops or is interrupted; the tool's own output is kept masked in `phone-logs-copy.log`.
It needs only that tool, the phone on its cable and 4 MiB free, not Xcode's checks; it is meant to work with the phone locked or in a headset session, where the session's own checks of the phone would stop, and was never run on a Mac (its test is `Tests/MacSessionTest.py`, over a stand-in of the tool).
A phone with no previous log is said, not failed: the pinned tool copies nothing for a path the phone lacks and still exits 0, so the copy says "flat-headset.previous.log: none on the phone" and goes on with the log it has.
The app writes no password and no pairing key to it (the test reads the file back for the session password); FreeRDP's own lines can name the computer's local address and port.
A debugging run started with `WLOG_LEVEL` set puts every FreeRDP line of that level in the log.
`Tests/SessionTest.cpp` makes two real failures on loopback (a port nothing listens on, a service that closes at once) and reads the reasons and the log.

## Decoded frames to Metal

FreeRDP's H.264/AVC444 decoder uses FFmpeg and VideoToolbox on iPhone.
When VideoToolbox initialization or its frame format fails, the receiver hides the picture and explains the hardware-decoding failure.
It offers Continue with software decoding or Go back, explicitly warning that software is slower and uses more battery.
Only that choice enables software decoding in the existing paired session.
Stop, backgrounding or loss of pairing cancels a pending choice.
No design found for remembering the choice across sessions: each new session starts with hardware decoding.
It applies to the hash-pinned FreeRDP source before compilation and is included in the core artifact beside the source lock.
The patch does not change the host test decoder, and does not establish hardware operation on any phone.
The negotiated session currently advertises H.264, not HEVC; the compiled HEVC decoder alone is not an HEVC session claim.

FreeRDP transfers the decoded hardware image to CPU memory and reconstructs the desktop's BGRA GDI surface.
This integration copies each completed dirty paint into an owned frame, then uploads the latest frame to a shared Metal texture.
It is not a zero-copy path.
The producer keeps only one pending frame; replacing it cannot change a frame already being read.
At most two GPU commands are in flight, and each new texture stays immutable while the GPU uses it.
The fragment shader reads matching panel texels, with no eye rescaling, new separation or output-format choice.
A native extent mismatch fails visibly.
The ten-language status layer covers a missing picture and renderer failures.
Stop, session failure, control loss and backgrounding close the frame queue and hide the old picture.

The Linux checks exercise padded BGRA rows, both eye positions, invalid dimensions, concurrent ownership and latest-frame replacement.
A separate test allocates a real FreeRDP GDI surface, invokes the production paint handoff and checks forty complete pairs plus dirty-region reset and revocation.
These are memory and integration checks, not an encoded stream or a Metal render.
The native Metal view, decoding-choice UI and core callback passed hosted run 44783586937.
Both still require a later authorized device check.

The Linux decoder-choice analogue exercises both failure reasons and each action, verifies that pending frames disappear while consent is outstanding, and decodes the real H.264 fixture only after approval.
It also checks cancellation, repeated surfaces within the same session and a fresh session returning to hardware by default.
A connection deadline is held while a decoder decision is outstanding, then returns to its normal bound.
No time spent waiting is treated as consent.

To run `Sources/Computers.mm` against the app's own pairing code, the Viewer and Codec sheets and `Sources/VolumeWatch.mm` on Linux, run `bash ios/Tools/run_glue_test.sh BUILD-FOLDER`.
For a Linux syntax check of the desktop, computer and viewer-settings controllers without Apple headers, run `bash ios/Tools/check_objc_syntax.sh`.
See [the authored test doubles](Tests/ObjCStubs/README.md) for its scope and limits; the hosted Xcode build remains required.


## iStereoVR's on-screen menu

In the tracked mode only, an on-screen menu holds Recenter and Brightness, drawn once in each eye at the same place (`EyeElement::Menu`) and only while it is open; the Flat Headset mode keeps what it had.
Its rules are `Sources/OsdMenu.hpp`, tested by `osd-menu-test` and worked in the rig by `rig-session --menu=1`, `--menu=message` and `--menu=volume` (`check.py tracked-menu`, `tracked-message`, `tracked-volume`).
It has two keys, volume up and volume down:
- Closed, either key opens it, by a press or a hold, and that touch does nothing else.
- On the main page a press of up or down moves the mark (going round), a hold of up chooses the marked entry (Recenter asks the computer to recenter and closes the menu; Brightness opens its page), a hold of down closes the menu.
- Recenter needs head tracking working: chosen while the pose channel is missing, closed, not yet selected by the computer, or while the computer's pose receiver is unavailable, it does not recenter; the menu stays on this page with Recenter marked, and the band's own first line for that state ("Head tracking stopped", "PC disconnected", "Head tracking pending", "Head tracking unavailable", "PC pose receiver unavailable") stands under the word Recenter in both eyes, until the next key acts (it does what it does on this page) or the menu's 5 s close it. The Android arm keeps its menu the same way. The log keeps one line with the state: "menu: recenter chosen, not requested: head tracking is not active (pose state 5/11, the pose channel's client closed); the reason under Recenter, the menu stays".
- On the brightness page a bar shows the screen's brightness; a press of up or down moves it to the next tenth above or below (from 47 %, up gives 50 % and down 40 %), down to 1 % at the lowest (the Android arm's floor, so both phones have one rule; the next press up gives 10 %), a hold of down goes back to the main page, a hold of up does nothing. The volume buttons' clicks and holds there are below.
- A hold is a key down for 0.5 s (Apple's own long-press default, `UILongPressGestureRecognizer.minimumPressDuration`); open and left alone for 5 s, the menu closes.
- The menu's clock runs on a timer of its own, not on drawn frames: it closes on time even when the picture stops.
- The menu works whatever the pose state, while the screen shows a picture: a lost connection, a closed pose channel or a failed write turns nothing off; the band says the state, Brightness works, and Recenter is refused as above. The computer does not open a closed pose channel again inside the same desktop session, so each state that ends head tracking for the session (`pose::endsHeadTracking`) is followed in the band by what is true for its kind of end (`pose::recovery`). An end that a new session undoes (the channel closed or stopped, a malformed message, no clock exchange, no answer in time, an error without a reason, a permission refused): "To get head tracking back, leave the app, press and hold its icon, choose iStereoVR and press Catch." Leaving the app is what ends the session in that view; iStereoVR in the icon's own menu opens this mode also when iOS ended the app meanwhile, and the computer is linked again by itself, so Catch works in both cases. A permission refused (4/3) is among them because KRdp gives each connection a permission of its own (`PanelSessionService.cpp` 143 to 161 in 6.7.4-1+stereo3d35). Another version of the pose channel (4/2): "The app or the computer needs an update." A missing sensor (3/1 on the phone, 4/1 from the computer) is followed by nothing: no act of the person's brings it back. The computer's pose receiver not running is no end at that KRdp: it says 3/6, tries again every second and goes on by itself; a KRdp that does end the session for it (4/6) would do so again at the next Catch, so nothing is promised after it. The Android arm still says one sentence for all of them, with its own button, Connect.
- A recenter asked and not sent yet is cancelled when the computer says its pose receiver is unavailable: the band says "PC pose receiver unavailable" for 5 s, even when the receiver is back at once. While head tracking works, the short pending state after each Recenter is not said. Both are the Android arm's rules.
- The band is as high as its text, in every language and in both eyes (`bandInBothEyes`), upward from the bottom edge; when it reaches the open menu, the menu stands higher (`osd::menuAbove`). While the open menu shows a notice about the volume buttons, the band leaves its volume line out, so one sentence stands once (`osd::bandSaysVolume`); with the menu closed the band says it.
- The menu closes at once, and takes no key, while a question about decoding takes the screen (until it is answered), once the picture has stopped, and once the session ended. The log says each reason ("menu: closed: the picture stopped") and "menu: can be shown again" when none is left. A stopped picture is not resumed on that screen: the picture's queue is closed only when the session ends or the screen goes (`Frames::close`, final by design: `Frames::active` never turns true again), so the menu stays closed until the desktop screen is left.
- When the session ends the desktop screen stays, with the end said in both eyes, until the person goes back; it is not dismissed by itself. In the tracked mode it adds the line "Press a volume button to go back." under the end text, and the first touch of either volume button does what Go back does ("menu: the session ended: volume down goes back, as Go back does"). Only a touch that begins on that screen does: a step in the same direction that follows the one before, back to one seen before the end, by iOS's repeat (no later than 0.15 s, below), or once by its first repeat (no later than 0.41 s), goes on from what the person was doing (a held button), is dropped, and the log says "volume: step down, 62 ms after the last (to 0.4500), goes on from before the session ended: dropped, the end screen stays". So of presses 0.33 s apart the second at the latest goes back, and a held button never does. The Flat Headset mode is unchanged.
- A key that has not acted yet keeps the menu open. Once its hold acted, the 5 s run from the hold although the key is still down ("as any osd after some 5 sec it also goes away"), and its release starts them again; otherwise the 5 s count from the last key.
- One rule on both phones, as the Android arm has it: a key cancelled (its channel ended, its controller left) makes no action and leaves the menu where it is, the 5 s as they were before it went down; a second key of the same way while one is down is not taken, and the log says so.

The two keys come three ways:
- **The phone's volume buttons**, read as iOS shows them to an app.
- **A game controller connected to the phone**: its Menu button held with the directional pad's up or down is volume up or volume down (Apple's `GCController`; every extended gamepad has a Menu button, while Options is optional). One controller at a time: the one whose Menu button went down first, until its keys are all up; a controller that leaves with a key down makes no press.
- **The controller connected to the computer**, where a person playing a VR game holds it: the computer sends the keys on the pose channel as MENU_KEY ([the definition](../docs/pose-channel-menu-keys.md)). The phone times each key from the moment its message arrives. A computer without it (KRdp today) and a phone without the menu keep today's bytes.

One way works the menu at a time: the way whose key went down first, until all its keys are up. A key of another way meanwhile is not taken, and the log says so ("menu: a key of the computer's controller (down) is not taken: a key of the phone's game controller is down; that way works the menu until its keys are up"). A volume touch not taken acts in nothing: it restarts no 5 s and logs no press.

The band's tap to recenter is gone: the menu recenters.

### The volume buttons on the iPhone

Apple's pages let an app observe the output volume (`AVAudioSession.outputVolume`, key-value observing) and say "Only the user can directly set the system volume". A press is seen only as the volume it moved, so at an end of the range a button is not seen at all. So:
- **The app keeps the phone's volume while the iStereoVR desktop is open, and gives it back**. It reads the person's own volume when the desktop opens and sets it back after every press, so both buttons always have steps to make. When the session ends, the app is left, an interruption takes the sound or another screen of iOS comes in front, his own volume comes back, exactly and once; the log has both values. His own volume survives readings that come close together (Control Centre closed and an interruption ended, a new audio route): a setting of the app's still on its way is never taken for his. The band says "Volume buttons open the menu. Your volume comes back on the speaker or headphones in use when you leave, and on the others when you use them again with this app open."
  - **What is kept is his own volume**, except within four steps of an end (three steps, the most the measured phone delivered at once, and one more): there it is moved four steps inside. Until the phone's step is known (two equal steps, once for as long as the app runs: `VolumeMemory`), a step counts as a sixteenth: somebody at full volume hears other apps' sound at 75 %, at zero volume at 25 %. After it, a phone of 20 steps, as the measured one is, gives 80 % and 20 %, one of 16 steps the same 75 % and 25 %. A small change that no button made (up to three steps) is set back like a press.
  - **A change no button made is his**: Control Centre, an interruption, a jump of more than three steps. It becomes his own volume, and that is kept from then on.
  - **Each audio output has a volume of its own**: what is kept and what is given back belongs to the output in use when it was read. That an iPhone keeps a volume per output is taken for granted here: no page of Apple's that was read says it. The app hears a new output twice, as another volume and as a route change, and Apple gives neither the order nor the time between them; within a second of the notice (`AroundARoute`, ours) a change of the volume is not told as a press, and what the app sets there it sets after that second, or at once when that lowers it. A route change that is not about a device that came or went changes nothing.
  - **A press near a change of output is counted for the output it was made on**. A volume that a press makes of where the app had the old output is remembered as that output's, so coming back to it his own there is the one from before the press. A step within the second around the notice, from where the app has this output, is a press on it, counted from his own there. The app's old setting, read back on an output he returns to, is not the answer to a new one. Where the app cannot tell whose a volume is, the quieter of the two is his.
  - **What can still go wrong with outputs**, on model phones, with the two notices up to 60 ms apart: he leaves within about a tenth of a second of plugging in, before iOS told both, and that output stays at the other one's volume (at 80 and 100 ms 72 of 19,296 ways each, from 150 ms none). A phone that rounds a set volume, or an output iOS does not name, can be left a few steps quieter than he had it. Where iOS names the new output only with its notice, a press on the speaker within the second after the headphones come out leaves it a step louder in 3 to 4 of 1,000 ways. A setting on its way to the old output as the sound moves lands on the new one until the app lowers it. Where that output was never kept before and the setting lands on it before iOS has shown its volume, nobody saw that volume, and it can be left up to three steps louder (40 of 1,296 ways, only where the old output’s volume is still read at the notice and the new one is told 10 to 60 ms later). A volume changed without a button (by Siri, or by a headset’s own control) in the last second before the sound moves reads like the other output’s own: the output left can get back the volume it had before that change, which may be louder. `volume-outputs-test` has the orders of events.
  - **An output he left during the desktop gets its own volume back when it is in use again with the app active**, on every page (`Sources/VolumeHome.hpp`): the speaker he left by plugging in headphones stands where the app had it until the headphones come out; then a volume below his is raised to it after the second the notices take, and one above it is lowered at once. iOS lets an app set only the output in use, and an app that is not active hears nothing: then it is done when the app is active again.
  - **His own comes back also when the app is ended or crashes meanwhile**: the output, his own volume, the app's and the time are kept in the app's settings (`volume.kept`) from the first setting until his own was read back, and written again every minute while the desktop is open. When the app is active on that output again, and at the latest when he leaves the next desktop there, a volume that still stands where the app left it is given back: always where his own is the quieter; where it is the louder only within ten minutes of the last writing (`StoredPairRaises`, ours), because he may have put the volume on that very step himself since. After that it is left as it stands, and the log says "too long ago to raise it". One he moved since is left as it is. A press the app heard is covered; when the app is ended in the milliseconds between a press and iOS telling the app of it, the volume stands a step off and is left so. The log says "his own 1.0000 is given back" when it is asked for and "is back" only after it was read.
  - **A silent or low phone is raised, and the band says so**: "Volume buttons open the menu. The phone’s volume is set to 25% while the desktop is open, so both buttons can be read. Your volume comes back on the speaker or headphones in use when you leave, and on the others when you use them again with this app open." The figure is the one the volume is set to, and set back to after each press; it is no ceiling: while volume up is held the volume stands higher for a moment, up to 37.5 % on a model phone of 16 steps and 35 % on one of 20.
  - **The app's own setting is never a press.** Each setting carries a mark of its own under a thousandth of the volume, so its echo is told from a press of the other button that lands on the same place. A phone that rounds a set volume to its own steps loses the mark; the volume is kept there too, and one press may be lost: the other button within about 0.15 s of a press (the quickest measured is 442 ms) looks the same as the app's own setting. A setting that takes hold more than three seconds after it was asked for can read as a press. The log says which kind the phone is: "volume: the phone keeps the value it is given", or "rounds".
  - **When it cannot be set** (iOS shows no control, or the volume reads back as another value twice in a row) the menu and the band say so once: "The phone's volume cannot be kept: at full or at zero volume a button may not be seen." What the app had moved it gives back first; where that cannot be shown to have arrived, the sentence is "The phone’s volume cannot be kept, and it may have changed: at full or at zero volume a button may not be seen." Then each press changes the volume, and the notices about the ends below stand. While the volume is kept none of them shows.
  - **How:** Apple's `MPVolumeView`, "a slider control for setting the system audio output volume", used "by embedding an instance of it in your view hierarchy"; "The volume slider is a UISlider object." Apple does not document finding that slider from code, moving it and sending its events, nor that iOS leaves out its own volume indicator while the view is on the screen. "You can't change the volume or choose a route with this class while testing in the Simulator": only a phone shows it. The decisions are `Sources/VolumeKeeper.hpp`, which `volume-keeper-test` runs against a phone of our own with the measured phone's times; `Sources/VolumeWatch.hpp` decides when the volume is read, kept and let go (`volume-watch-test`), `Sources/VolumeHome.hpp` does the rest of the app (`volume-outputs-test`), and `VolumeWatch.mm`, run by `run_glue_test.sh`, only passes values.
- **A hold is iOS's own repeat; any other step is a click, and each click is a press.** The rule is `gap()` in `Sources/VolumeKeys.hpp`, over iOS's first repeat delay and its cadence (`VolumeRepeat`). Apple documents neither; an iPhone 8 Plus showed them: a second step 352, 362 and 373 ms after the first in three touches whose first two steps came one at a time (mean 362 ms), then steps logged 17 to 99 ms apart (two holds, mean 62 ms), with a change of two steps inside some of those gaps. Only the 352 ms touch is shown to be a hold (its repeats went on, 18 steps down in 598 ms); the 373 ms one (down, 0.95 to 0.90) stopped with room to go on, so it was a release about 0.37 to 0.41 s after the button or two presses; the 362 ms one (up, 0.95 to 1.00) reached the top and cannot show which. With 0.05 s either side (`RepeatTolerance`), a second step 0.31 to 0.41 s after the first may be the repeat, and so may one within 0.11 s (iOS's steps delivered together, faster than a person presses twice); steps 0.11 to 0.31 s apart and slower ones are presses. Once a touch repeats, the next step is the same hold's up to 0.15 s after the one before (`NextRepeatLatest`, ours: later than any of his, the longest 99 ms, so a repeat delivered a little late does not split a hold, and sooner than a person's quick clicks; a repeat later than that does split it, and a step within 0.15 s of the second of two presses 0.31 to 0.41 s apart is read as one hold with them, because that is exactly how a held button looks), and a change of two steps is iOS's steps delivered together. `volume-timing-test` walks a person's clicks, a click then a hold, a hold let go before its first repeat, and his five recorded touches, each against what the person did.
- **Every step is in the log** with its time and the time since the step before: "volume: step up, 362 ms after the last (to 0.6250, at 100.362 s)". Hold a button for about 2 s and read the lines: the first interval is iOS's first repeat delay, the next ones its cadence.
- **A press acts when its step is known not to be the repeat**: after the repeat's window (0.41 s) and 0.05 s more for a late change to arrive (`DeliveryMargin`, ours), so about 0.46 s after the button, or at once when the next step comes sooner than iOS repeats. Each step is decided by the time it was observed, not by when it reached the menu. A hold acts 0.5 s after its first step, or when its touch ends if the repeats stop sooner.
- **A hold is known by its third step**, on every page and with the menu closed. Two steps 0.31 to 0.41 s apart are a hold's first two, or two presses, or a press and the first step of a hold; the third step tells. At iOS's cadence it makes the three one hold, since the first step. When none comes within 0.15 s and the margin of 0.05 s, the first was a press, and the second begins a touch of its own ("volume: up twice 362 ms apart and no repeat 200 ms after: the first was a press"). So presses at any even pace are presses, and a press, then a hold of the same button is that. Measured by `volume-keys-test` in the model, at iOS's first repeat of 0.312, 0.362 and 0.412 s: a press alone is told 0.46 to 0.48 s after its step; the first of two at the latest 0.22 s after the second; a hold acts 0.50 to 0.52 s after its first step, or at the latest 0.15 s after its second step when its next repeat is that late.
  - **Withdrawn by this:** a button held only until its first repeat and let go (two steps, about 0.36 to 0.42 s) was one hold; it is two presses now. Who holds until something happens sees no difference.
  - **At the very top or bottom no third step can come, so two steps are a hold there.** The fault that remains is in any run of presses of one button 0.31 to 0.41 s apart whose last two seen reach the end of the range: those two are read as a hold. From two steps below the top, two, three or four such presses of volume up are one hold; from three steps below, three or four of them are a press and then a hold (with Recenter marked after the first, it recenters). A press and then a hold of the same button 0.31 to 0.41 s later, from two steps below, is one hold too. At the bottom volume down does the same, and the hold closes the menu or goes back. Slower presses, and quicker ones, are presses there as well.
- **Only the buttons are keys.** A change counts only while the app is active (not under Control Centre, an alert or the app switcher). When the app is active again, after a new audio output (headphones, Bluetooth) and after an interruption (a call, an alarm), the volume is read again as the new starting point, and nothing acts. Outside a touch iOS is repeating, a change larger than one step (more than one and a half times the step, to allow for rounding) is never a key, the first change after a start included.
- **On the brightness page a press is a click** (a click is a single press of volume up or volume down). A touch that begins there tells its first two steps at once, as clicks, each moving the bar a tenth, so the bar answers each click as it comes. **A hold is not clicks, in either direction**: the third step of one touch iOS is repeating is the hold, and that touch's clicks are taken back; then a hold of down goes back to the main page and a hold of up stays on the bar. So a held button moves the bar for a moment, until its third step comes. **The hold takes away its own two clicks and nothing else**: the brightness becomes what it would be had they never happened ("menu: the bar back to 60%, as if that hold's clicks had not been"). A click before the hold stays, also one 0.31 to 0.41 s before it, where iOS's first repeat would come: the hold is known by its next repeat, no later than 0.15 s after, and only the last two steps are taken back. A tenth moved by a controller meanwhile stays, and so does a brightness set from outside (Control Centre, the phone's automatic brightness). Every click steps from the screen as it is: with the bar at 60 % and the screen moved to 25 %, down gives 20 % and up 30 %. While the page is shown its number and its bar follow the screen's brightness as it is read, at each tick of the menu's clock, and the log says a move from outside once, when it stands still. How a move from outside is told from the menu's own value coming late is below, under the brightness the menu sets. A touch that began on the brightness page stays by this rule to its end, and one that began on another page stays by the rule above. A hold there needs three steps of room, so from less than three steps above the bottom this page has a notice of its own. **After opening the page with a hold of volume up, the volume is usually at its top, because that hold raised it, and a press of volume up is then not seen there.** The page says so and how to make room: "At full volume, volume up is not seen. Hold volume down for a second, then open Brightness. Controllers work." The hold of down goes back to the main page with Brightness marked, and a hold of up opens it again. How much room the hold made depends on how long it lasted, so the main page says itself when it is too little: "Too little room for volume up on the bar. Presses of volume down clear this notice; then open Brightness." They are single presses: a hold of down there closes the menu, and nothing else happens. The notice goes when the mark is on Brightness and the volume is two steps above the bottom, 18 below the top on the measured phone. What the hold that opens the page takes and two presses more is 20 steps (`RoomSteps`), the whole range: a held button steps every 33 ms (99 steps in 3.290 s over eight holds in its logs; the mean gap between two deliveries, 62 ms, is not that time and said 12), and he held on for 0.26 to 0.32 s after the bar showed (`LetGo`). `volume-keys-test` follows the sentences as they are shipped, for holds of down from the shortest that is a hold to 3 s, at steps of 0.05 and 0.0625, at a first repeat of 0.312, 0.362 and 0.412 s and with presses 0.25 to 1 s apart: each ends on the bar with room for two presses of up, let go up to 0.3 s after the bar shows on the measured phone (a phone of sixteen steps leaves 0.14 to 0.24 s). All of this counts only where the volume cannot be kept. Held longer, the hold fills the volume again, two presses of up do not both raise the bar, and "At full volume, volume up is not seen." stands there again. (A fixed count such as "press it 4 times" is true for one length of hold: a short hold left too little room even then, and a long one reached the bottom before the fourth press.) At the bottom a press of volume down is not seen, nor its hold, and volume up works: "At zero volume, volume down is not seen. Volume up raises the bar and makes room. Controllers work."
- **The step** is one sixteenth until the phone shows its own: two one-step changes in a row of the same size, neither ending at the very top or bottom, teach it. It is kept when the volume is read again, and changes when two equal steps after such a reading show another, as another audio output may; else it never changes, except that a step taken for now from two coarse changes is replaced by a finer one (below). So a short first press (the volume left between two marks by Control Centre's slider) teaches nothing, and the full presses after it stay keys. The iPhone 8 Plus measured steps by one twentieth, which is a key under one sixteenth from the first press. A phone whose step is coarser than one and a half sixteenths (0.094) would have no key at all under one sixteenth, so before a step is learned two changes in a row of the same size, outside a touch iOS is repeating and neither ending at the very top or bottom, teach it: the first is no key ("volume: a change of 0.1000 to 0.6000, more than one step (0.0625), is no key"), the second is judged as one step ("volume: the phone's step is 0.1000, for now, from two equal changes larger than one and a half sixteenths; two equal smaller ones in a row will show the phone's own (two steps delivered together look like this)"), and every press after it is a key. A step taken that way is only for now, because two steps iOS delivered together look the same: two equal one-step changes in a row of a smaller size teach the phone's own and replace it ("volume: the phone's step is 0.0500, smaller than the one taken for now from two larger changes"), so the notices at the ends are said from the right step.
- **The ends of the range are said truthfully**, because iOS sends no change there. In the band's third line, whenever the band speaks, and under the open menu, in both eyes:
  - at the top, "At full volume, volume up is not seen. Two presses of volume down clear this notice and also work the menu." (after the first press the notice below stands);
  - less than two steps below the top, where a press of up is seen and its hold is not (the repeat finds no room), "Near full volume, a hold of volume up is a press. Presses of volume down clear this notice and work the menu.";
  - and the same two for volume down at the bottom ("At zero volume, volume down is not seen. Two presses of volume up clear this notice and also work the menu."; "Near zero volume, a hold of volume down is a press. Presses of volume up clear this notice and work the menu.").
  At the top, volume down still opens the menu, and at the bottom volume up does. Both are said from the start, with the step of one sixteenth until the phone's own is learned; on a phone that steps by one twentieth, at 0.90 and 0.10 the hold notice shows until two equal presses teach the step.
- When the volume cannot be read (the audio session refused), the band's third line says that the volume buttons cannot open the menu; the controllers still can.
- The audio session is ambient: other apps' sound mixes with ours and is not stopped.
- The buttons are not taken. `AVCaptureEventInteraction` (iOS 17.2) reports the buttons without changing the volume, but "You can only use this API for capture use cases".
- App Review Guidelines 2.5.9 ("Apps that alter or disable the functions of standard switches, such as the Volume Up/Down ... will be rejected") is a fact for a later App Store release: a press does not stay in the volume while the desktop is open. The app is installed from our own build.

### The brightness the menu sets

`UIScreen.brightness` stays as set "until the person locks their device".
The menu keeps the person's own brightness at its first change and gives it back when the tracked session ends, when the desktop screen goes and when the app is left.
**What the phone reads back late is never taken for the person's**. For 0.6 s after a value was set (`BrightnessSettle`, ours; tests hold rows at 0.05, 0.15, 0.3, 0.5 and exactly 0.6 s, and one at 0.65 s, where the late read is taken for a move from outside) a read that lies between the value the screen had and the value set, both included, is the screen on its way: the page keeps the menu's value, no click is lost, and the person's own brightness stays the one to give back. Any other value is a move from outside, followed at the next tick of the menu's clock, also in that time. A move from outside to a value on the way cannot be told apart for those 0.6 s: the person's own value wins, and the page follows at the first read after them.
The log measures it, one line for each value set: "menu: brightness set to 60%: read back after 34 ms; read before that: 50%, 55%", or that it was not read back within 2 s (`BrightnessMeasure`).
It gives it back only while the screen still shows what the menu set. A brightness the person (Control Centre) or the phone (auto-brightness) set meanwhile stays, and the log says so: "menu: the brightness is left at 30%, set since the menu's 50% by the person or the phone; 47% is not given back (the app was left)".
When the menu steps the brightness after such a change, that brightness becomes the one given back later, whoever set it ("menu: the brightness was moved to 30% outside the menu, by the person or the phone, since the menu's 50%; 30% is now the brightness given back at the end").
If the app ends abruptly (a crash, or iOS ending it), the menu's brightness stays until the phone is locked, by Apple's rule.

## Android viewer mathematics

Choose the viewer before connecting to a computer. Uncorrected is the default; the saved selection is separate from the session-only decoder consent.
The selection is captured with the physical panel dimensions for the paired connection and cannot change during that connection.
The request and authenticated reply must agree on the complete panel descriptor, including its lens profile.
No mode changes the RDP dimensions, eye order, separation or output format.

- **Uncorrected:** read each received texel at its own panel pixel.
- **Shinecon fitted (D):** use the existing Android `headset_fitted.frag` mapping and strength 0.13, including its integer centre, diagonal-normalized radius and half-pixel operations. This is the previously checked fit for one adjustable viewer and Android phone placement, not a universal Shinecon calibration. The iPhone UI explicitly asks to check alignment through the lenses before using it. It is not composed with QR correction.
- **Cardboard QR profile:** use the actual profile parameters and pinned Cardboard inverse-distortion mesh. Cardboard v1 is an explicit choice, not a substitute for an invalid imported profile. Import accepts the full `google.com/cardboard/cfg?p=` link without network access; expand a short link separately first. The separate Cardboard profile program and its scanner are still to follow.

- **Custom viewer**: for a viewer with no QR code or lens profile. The person sets by touch the middle's place (a touch on the middle line, slid), the middle's spacing (a slide beside the line, on the picture), and each outer border alone (left of the left eye, right of the right eye, top, bottom); then the calibration scene (October's scene: a grid at the screen, a blue sphere behind it, an amber one at it, a green one in front) gives the lens curve in steps of 0.01 with "Bow lines inward" and "Bow lines outward" (true at every value; October's letters A 0, B +0.12, C -0.12, D +0.13, E +0.14 go to the log only); then "Save profile". The pages' text and buttons stand inside the pictures, off their edges, the middle line and the borders, and everything for the person in the viewer, the page's whole set of buttons included, is drawn once in each eye at the same place (a touch on either eye's button does the same). The editor keeps every picture at least 316 points high, so each button is at least 44 points high and none lies in a line's 22-point touch zone; a press at either end of the curve says so, and a curve set by hand outside the buttons' range moves only toward it. A button acts only on a tap: a touch that travels more than 10 points is a slide wherever it began, a button included. "Go back" with changes not saved asks "Leave without saving this viewer?" in both eyes, with "Stay" and "Leave"; leaving the app (the Home button, a lock, a call) asks nothing and loses nothing, since iOS gives an app no moment to ask there: the page, its changes and an open question are as they were on return, unless iOS ended the app meanwhile, which takes the changes not saved with it; a profile whose pictures are smaller than the page can show opens on the whole panel, and both eyes say so and that saving under its name replaces it. Each eye's whole picture keeps its shape: one factor for both eyes and both directions, centred in its own space; widening the middle changes only the spacing. The rules are in `Viewer/CustomViewer.hpp`, the mapping in `Viewer/Sampling.h` (`customSample`, the same in Metal), and `custom-viewer-test` and `profile-file-test` hold them.

### The saved viewer profiles

`Documents/viewer-profiles.json` holds the Custom viewer's profiles, kept per viewer, phone and side: one name once for each landscape side.
It is the person's own data: only "Save profile" writes it, a profile of the same viewer, phone and side is replaced only when the person says so, a file that cannot be read is never written over, and a save writes only a file the reader reads back whole.
A profile the app cannot take is kept in the file as the bytes it was read from, in its place in the list, and named in the Viewer menu with its reason (the first three, then how many more); the other profiles stay usable.
The reader splits the list into its entries by their bytes, without recursion, and reads each entry alone, so no entry can close the app, and an entry that is itself well-formed JSON cannot reach the others. A fault in the list's own structure refuses the whole file, which is then never written over: a quote or a bracket that does not close inside the list, a quote, bracket, brace or colon right after an entry, or anything between two entries but blanks and one comma (a comma before the list's end included).
An entry whose bytes stand apart but which is not a profile this app reads (`tru`, which is not JSON; a number; a list) is kept and named with its reason; the profiles around it are read.
A save writes back every entry it did not change as the bytes it was read from, with the bytes that stood between the entries and the bytes between the last entry and the list's end.
A save also keeps the file's own bytes before the list and after it: the members' order, their spacing and line ends; a new profile goes after the last entry with the app's spacing; a byte-order mark is not written.
Every refusal says what failed and what the person can do: the file is found in the Files app, On My iPhone, Flat Headset, and removing it loses only the saved viewer profiles.
The panel descriptor names the viewer `custom`.

```json
{
  "format": "flatheadset-viewer-profiles",
  "version": 1,
  "profiles": [
    {
      "viewer": "VR Shinecon",
      "phone": {"model": "iPhone10,5", "panelWidth": 1920, "panelHeight": 1080},
      "orientation": "landscapeRight",
      "outer": {"left": 30.0, "right": 1920.0, "top": 0.0, "bottom": 1080.0},
      "middle": {"place": 960.0, "spacing": 120.0},
      "curve": {"k1": 0.13, "k2": 0.0}
    }
  ]
}
```

- `viewer`: the name the person gave, 1 to 64 characters of text without control characters; "Save profile" checks a name by this same rule before it writes. With `phone`, the profile's key.
- `phone`: `model` is the phone's model identifier (`uname` machine), `panelWidth` and `panelHeight` the landscape panel in pixels; a profile is offered only on a phone of that model and panel, and refused, never stretched, on another.
- `orientation`: `landscapeLeft` or `landscapeRight` (UIKit's names: the Home button on the left or the right), the way the phone was turned when the profile was made. The view keeps the person's up and left either way, but where the screen sits in the viewer moves by the phone's own off-centre screen, which the app does not know, so a profile is used only that way round: a Catch the other way round is refused with its reason, and a Custom session keeps that side.
- `outer`: the four borders in panel pixels from the panel's top left corner, the left eye's half first.
- `middle`: `place` is the middle line's x in panel pixels, `spacing` the width of the middle, half on each side of the line.
- `curve`: FFmpeg lenscorrection's k1 and k2 about each eye's picture, the radius in units of half the diagonal of the eye's half of the panel (as the fitted viewer's curve and October's clips).
- Each eye's space keeps at least a tenth of the panel's width and a fifth of its height; the curve's numbers are from -1 to 1; the model is at most 64 bytes.
- The whole file is refused (and never written over) when it is larger than 1 MiB, not UTF-8 text, not JSON at its top level or between its entries, not this format (a top-level member written twice included), or of a newer version; a folder under its name or a file that cannot be opened is told as that. A byte-order mark before the text is skipped (RFC 8259, 8.1), and a save writes the file without one.
- One profile is skipped, kept and named when it is longer than 64 KiB, nests more than 16 levels, is not JSON the app can read (a number too large for a double), has any other member, a missing one, a wrong type, a number not finite, a name or orientation the app does not take, numbers that cannot be shown, the name of an earlier profile of the same phone and side, or a place after the first 100. Its side is kept when it names one, so a Catch tells this side's skipped profile before a usable one made for the other side. "Save profile" refuses a 101st profile, and a save that would make the file larger than 1 MiB, with their sentences.

The geometry source, exact default profile and phone DPI table are documented in [ThirdParty/Cardboard/README.md](ThirdParty/Cardboard/README.md).
Unknown physical screen dimensions or invalid profiles produce a localized refusal; no DPI or optical coefficient is guessed.
Both corrected paths retain a full-panel viewport and sample only the selected eye's texels; QR geometry uses separate half-panel scissors and fitted samples outside the eye are black.
There is no extra resize to hide black edges or fill a lens mask.

The ordinary CMake suite tests real Cardboard v1 and I/O 2015 profiles, malformed inputs, known/unknown screen dimensions and fitted eye bounds.
On Linux with EGL, GLES2 and OpenSSL development packages, add `-DFH_VIEWER_GLES_TEST=ON -DFH_VIEWER_SESSION_TEST=ON` to the CMake command above.
The GLES test runs the actual Android shader against the same scalar mapping compiled into Metal: uncorrected output is exact, fitted output allows one channel value of interpolation rounding, and an intentionally wrong coefficient must fail the comparison.
The paired-panel test accepts the selected profile only through the pinned identity and rejects an altered profile echo.
A separate comparison with unmodified Cardboard at the pinned commit and its generated protobuf parser checked every vertex, UV and index byte for both real profiles at 1920x1080, 2340x1080 and 1280x720.
None of these Linux checks executes Metal or establishes optical alignment on an iPhone.
