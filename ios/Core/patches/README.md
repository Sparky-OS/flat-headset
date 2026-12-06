# Receiver core patches

`0001-require-videotoolbox.patch` applies to FreeRDP 3.28.0, revision 5370fb26fbf034ecd11d3026b6ad639b5fff493f, whose source hash is in the adjacent `sources.json`.
Its filename is retained from the first strict-hardware integration; its policy now offers an explicit software choice after a hardware failure.
Hardware decoding remains the default for every new paired session.
No design found for remembering the software choice across sessions, so this implementation never persists it.

The patch adds a receiver-local per-decoder permission callback and passes it from GDI into both AVC420 and AVC444 surfaces before decoder initialization.
A nonblocking query lets later surfaces in the same session use already-approved software decoding.
A VideoToolbox device/format initialization failure or unexpected decoded frame format invokes the failure callback before any software frame can be presented.
The receiver clears its pending frame and hides the picture while the decoder waits.
The main thread offers Continue with software decoding or Go back, with the warning that software is slower and uses more battery, in all ten languages.
Only Continue authorizes FFmpeg software decoding within this session; Back, Stop, backgrounding and lost pairing cancel the waiter and close presentation.
Nothing silently switches, no reconnect is needed to accept the choice, and neither pairing credentials nor this choice is put in a URL or preference.

For hardware initialization failure, the accepted path opens FFmpeg without the VideoToolbox setup.
For FFmpeg hardware format negotiation failure, the accepted formats are YUV420P and YUVJ420P.
For an unexpected software frame, permission precedes taking an owned reference to its YUV420P/YUVJ420P planes; other unsupported formats still fail instead of being interpreted as those planes.
Future surfaces and codec resets retain consent only through the same session policy.
The callback also exists in the Linux build: the analogue tests invoke both failure reasons through the real core API, test each decision and cancellation, and decode the supplied H.264 eye pair using the accepted software context.
Those tests do not simulate Apple's API or establish an actual hardware decoder failure on an iPhone.

`0002-codec-h264-allow-h264-frames-smaller-than-surface.patch` is FreeRDP's own commit f6380daa9183ca5850ca14955d5bdf963e757cd9 by Armin Novak, unchanged, released in FreeRDP 3.29.0.
FreeRDP 3.28.0 compares each decoded H.264 frame with the surface, whose size it rounds up to a multiple of 16, so a 1920x1080 desktop (surface 1920x1088) had every frame dropped with only "avc420_decompress failure: -1, ignoring update" in the log: the session stayed connected and the receiver kept waiting for the picture.
The check entered FreeRDP on 2026-06-11 (0cd45b70b) and upstream replaced it on 2026-07-07, the day after the pinned release.
It applies after 0001 and goes when the pin moves to 3.29.0 or newer.

`build_core.sh` applies the patches in their numbered order before building and accepts each only as a clean application or already applied.
Use a freshly extracted pinned source tree when replacing an earlier revision of this patch.
The core archive includes this directory beside sources.json, so its provenance includes the local change.
FreeRDP's default branch and VideoToolbox commits/pull requests were checked on 2026-11-20; they do not supply this receiver's per-session user choice.
FreeRDP authors and license remain in the source and packaged FreeRDP license.

`0003-c23-fix-gcc-compatibility-issues.patch` is FreeRDP's own commit 5f89037488aa6288e613564c0f653b6f81008bb2 by Armin Novak ("[c23] fix gcc compatibility issues", master since 2026-08-31, in no release up to 3.31.0), carried unchanged.
Under C23, which GCC 16 compiles as `-std=gnu2x`, 3.28.0's `WINPR_LOCAL` stayed `__attribute__((visibility("hidden")))` while `WINPR_ATTR_MALLOC` became `[[gnu::malloc(...)]]`, and GCC refuses a standard attribute after a GNU one (`winpr/libwinpr/utils.h:33: expected identifier or '(' before 'WCHAR'`), so the host core could be built with clang only.
