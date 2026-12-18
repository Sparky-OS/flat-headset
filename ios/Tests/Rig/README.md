# The receiver against a real KRdp

The phone's own session code (`ios/Session`) runs on Linux against a real KRdp server with a 1920×1080 split-eye panel, all in one container with no network.
Row 737's three faults were invisible because no test connected to a server; this rig is the base of the later tests.

What one row does (`row.sh`, inside the container): PipeWire, KWin with a 1920×1080 virtual output, KRdp with a panel descriptor (`--plasma --panel-descriptor`, the link format given), the moving rig picture full screen on the panel, then `rig-session` for the given seconds.
With a link format, the row first asks the same KRdp, as its panel service over its own discovery's transport (`rig-acquire --confirm=ssdp`), which descriptor it confirms, and the receiver shows the stream in the format the Android app would give its view for that reply (`link-confirmation.py`, the app's rule; `link-shown` in the row folder says which): a guess the computer set aside is shown as the native link (row 1034, trap 71).
`python3 -I link-confirmation.py --cases ../../../android/src/test/resources/headset-link-confirmation-cases.json` runs the cases the app's unit tests run.
`rig-session` makes its paired grant the way a KDE Connect reply makes it, runs `RdpSession`, and reads back every picture it hands to the presentation queue: its sequence, the picture's frame number in each eye, the time.
The picture logs the time it painted each frame number, on the same clock, so `check.py` gives latency, delivery and the load beside each row.

## Build

```sh
python3 ios/Tools/fetch_core_sources.py CORE_SOURCES            # or --archives with the three verified archives
bash ios/Tools/build_core.sh host CORE_SOURCES CORE_BUILD        # FreeRDP 3.28.0 with ios/Core/patches
cmake -S ios/Tests/Rig -B RIG_BUILD -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DFH_CORE_BUILD=CORE_BUILD
cmake --build RIG_BUILD                                           # rig-session
cmake -S ios/Tests/Rig/fixture -B PICTURE_BUILD -G Ninja          # inside the rig image: its Qt
cmake --build PICTURE_BUILD                                       # rig-picture
```

`rig-session` needs ICU 78, libstdc++ and libc at run time; the core is static.

## Run and judge a row

```sh
export DOCKER_HOST=... FH_RIG_BIN=FOLDER_WITH_BOTH_PROGRAMS FH_RIG_OUT=ROWS FH_RIG_NAME=PREFIX- FH_RIG_IDS=CONTAINER_ID_FILE
export FH_RIG_RENDER_NODE=/dev/dri/renderD128                    # required: KWin and the encoders on that GPU
bash ios/Tests/Rig/run.sh ROW native h264 60                      # LINK: native sbs-720 tb-half-720 sbs-half-720 tb-720
python3 ios/Tests/Rig/check.py ROWS/ROW h264-picture             # or hevc-picture; exit 0 when met
```

`hevc` as the codec is the person's "Use HEVC": the session registers the headset video channel `org.sparky.Headset.Video1` and decodes its HEVC with the same code as the phone, through FFmpeg's software decoder (Linux has no VideoToolbox; the software decoder exists only in host builds, `FH_HEVC_SOFTWARE_FOR_TESTS`).
`h264` declines KRdp's offer, and the graphics pipeline's H.264 carries the picture.
Switches for `run.sh`, all optional:

- `FH_RIG_RECORD_MESSAGES=N`: the first N headset video messages, exactly as received, to `headset-video.rec` (a 32-bit little-endian length, then the message). `Tests/headset-video.rec` is the first 11 messages of such a row (the offer and ten frames), which `headset-video-test` decodes offline.
- `FH_RIG_READY_AT_OFFER=1`: the receiver answers the offer at once, as the Android arm does, instead of after the graphics pipeline's confirmation: the red of the ordering trap below.
- `FH_RIG_DUMP_FRAME=N`: the Nth received picture to `frame-N.ppm`.
- `FH_RIG_LENS=custom` (tracked rows): the viewer id the receiver's panel descriptor carries, as the Custom viewer sends it (row 1106); KRdp's panel service takes any id. A tracked row's `pose-statuses.log` also says, per state, whether the band would be drawn over the picture, and `check.py` fails text drawn while tracking is active (row 1090).
- `FH_RIG_LINK=rate=20M,delay=10,jitter=2,loss=0.001,queue=262144` (any subset; `change=S:rate=5M;delay=40` replaces keys S seconds after the connection): the receiver reaches KRdp through `link-relay.py`, a shaped link in user space inside the row's own network namespace (port 3392 to 3391), one line a second per direction in `link.log`. A lost packet costs one round trip of that direction (TCP sends it again), never data. The kernel's netem and tbf are not used: they are modules, and loading one from a container changes the computer's kernel.
- `FH_RIG_AT_SCRIPT=at-drain-stall.sh` with `FH_RIG_AT=1`: the shaped link (`FH_RIG_LINK`) stalls 2318 ms when KRdp logs its first "the link drains before": the relay is stopped with `SIGSTOP` and continued, the receiver is never touched; the script's two lines (`at-script.log`) carry `CLOCK_MONOTONIC` times, the clock of the server's lines with `FH_RIG_TIMESTAMPS=1`. With `FH_RIG_LINK=rate=6M,delay=15,queue=262144`, HEVC and the panning photograph this ended KRdp +stereo3d27's HEVC in three rows of three (trap 69 of the skill headset-stream-quality.md); check.py's frozen-picture clause fails such a row by the stall itself, so read `liveHevc`, `h264Fallback` and the server's lines.
- `FH_RIG_AT_SCRIPT=at-stop-receiver.sh` with `FH_RIG_AT=S`: the phone stops S seconds in: `rig-session` is stopped with `SIGSTOP` and never continued, the link stays up. The time from the script's line to the server's "H.264 fallback" line is the wait the acknowledgement deadline allowed. The row ends at the rig's own timeout.
- `FH_RIG_AT_SCRIPT=at-stop-in-drain.sh` with `FH_RIG_AT=1`: the phone stops when KRdp logs its first "the link drains before", the encoder held: the longest wait the deadline allows. With nothing acknowledged every window of the search fails and it drains again before each size; KRdp +stereo3d28's first build excused each of those holds and fell back 28 s after the stop, the fixed build 5.2 s after it.

`check.py` prints, besides delivery and latency, KRdp's late frames, the headset channel's counters, the encoders and their bit rate, each program's processor seconds, the station's load at the start and the end, and `backgroundRGB` (the picture's background as received, to compare the two codecs' colours).
A row passes only when both eyes carry the same frame number and that number changes from picture to picture.

## Traps

- `timeout` as the container's first process exits 125 with no output; `bash -c 'cmd'` is not enough, because bash runs a lone command by `exec`. `run.sh` adds a second statement.
- The installed `kwin_wayland` carries `cap_sys_nice`; a container user without that capability gets "Operation not permitted". `FH_RIG_KWIN` names a copy without the file capability (the image keeps one in `/opt/sd762/fixtures/kwin-bin`).
- On a split-eye panel a full-screen window is one eye wide (960×1080 on a 1920×1080 panel) and KWin draws it into both eyes; the picture paints one view.
- A Qt raster window stopped after three frames: KWin kept its shared-memory buffers while it streamed the panel. The picture draws through OpenGL.
- The installed FreeRDP-Client package of a static core names a target `rdpsnd-common` it does not install, so `find_package` fails; `CMakeLists.txt` names the archives.
- On a 720-line link the picture's window is the link's own eye (1280×720 on `sbs-720`), not the panel's 960×1080 eye scaled: read with the panel's geometry, every 720 row gave the background's number (577 to 596) in both eyes and passed on "eyes matched". Found with `FH_RIG_DUMP_FRAME`; the reader now uses the eye's own pixels and the check requires changing numbers.
- On the two half links KRdp crops each 1280×720 eye from the 2560×720 output and squeezes it to 640×720 (`sbs-half-720`) or 1280×360 (`tb-half-720`); its log shows the crop (`w:2560 h:720 -> w:1280 h:720`) before the scale. Read at the unsqueezed geometry, those rows still had equal eyes but 15 and 66 numbers in 1,139 and 1,131 pictures; the reader now scales the block positions by the squeeze.
- KRdp logs "Headset video: H.264 fallback" also when the session ends; only a fallback before its last HEVC packet means the stream fell back.
- Editing `run.sh` or `row.sh` while a row runs breaks that row: bash reads a script as it goes ("unexpected EOF"). Copy a measurement loop elsewhere and leave the two scripts alone until it ends.
