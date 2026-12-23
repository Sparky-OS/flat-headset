# Linux Objective-C++ syntax check

Run `bash ios/Tools/check_objc_syntax.sh` with Clang, the C++ standard library headers and Linux development headers installed.
It parses the complete `Main.mm`, `Desktop.mm`, `Computers.mm`, `ViewerSettings.mm`, `MotionSensor.mm`, `VolumeWatch.mm` and `CustomViewerPage.mm` translation units, including `Desktop.h`, with C++17, ARC, blocks and warnings as errors.
It checks Objective-C instance-variable declarations, C++ members and captures, method bodies, nested blocks and calls against the declarations here.
It does not link or run anything (`Tests/ObjCRun` does, for one file: below).

These are our own minimal test doubles, written from the receiver's call sites without Apple's headers.
They deliberately do not promise the real SDK's types, values, layouts, availability, ownership annotations or API completeness.
They cannot validate SDK compatibility, linking, Metal shaders, UIKit behavior, hardware decoding or a phone session.
The hosted Xcode build against the real SDK remains required.
Only the Linux check adds this include directory, and a dedicated macro guards against accidental product use.
Keep new declarations limited to what the checked sources need; never copy SDK headers here.

An Objective-C instance-variable block is not a C++ struct: `NSUInteger _presentationEpoch=0;` is invalid there.
Clang rejects that declaration with `expected ';' at end of declaration list` before and accepts `_presentationEpoch;` after the correction.
Objective-C allocation zeroes scalar instance variables; any nonzero initialization belongs in the initializer method.

`Tests/ObjCRun` runs one of these files instead of only parsing it: `bash ios/Tools/run_glue_test.sh BUILD-FOLDER` compiles `Sources/Computers.mm` with these declarations, links it with bodies for them (`Kit.mm`), a small Objective-C runtime (`Runtime.cpp`) and the app's own pairing, link and session code, and `ComputersGlueTest.mm` plays the person, the network and the computers.
The same script builds a second program that runs `Sources/ViewerSettings.mm` and `Sources/ViewerSheets.mm` with `ViewerSheetsTest.mm`: each row of the Viewer and Codec sheets is tapped, and what is kept is read back.
A third runs `Sources/VolumeWatch.mm` with `VolumeWatchGlueTest.mm`: what is asked of the audio session and of the volume control's slider is recorded, its value and its events, and what iOS would say is said.
The script fails when one of the programs fails; read its exit, never a count of PASS lines, because a program that aborts has printed those too.
What it shows is what `Computers.mm` does with the events it is given; when iOS gives them, and what its keychain, Bonjour and UIKit do, only a phone shows.
