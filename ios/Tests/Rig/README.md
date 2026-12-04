# The receiver against a real KRdp

The phone's own session code (`ios/Session`) runs on Linux against a real KRdp server with a 1920×1080 split-eye panel, all in one container with no network.
Row 737's three faults were invisible because no test connected to a server; this rig is the base of the later tests.

What one row does (`row.sh`, inside the container): PipeWire, KWin with a 1920×1080 virtual output, KRdp with a panel descriptor (`--plasma --panel-descriptor`, the link format given), the moving rig picture full screen on the panel, then `rig-session` for the given seconds.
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
export FH_RIG_RENDER_NODE=/dev/dri/renderD128                    # optional: KWin and the encoders on that GPU
bash ios/Tests/Rig/run.sh ROW native h264 60                      # LINK: native sbs-720 tb-half-720 sbs-half-720 tb-720
python3 ios/Tests/Rig/check.py ROWS/ROW h264-picture             # or hevc-picture; exit 0 when met
```

## Traps

- `timeout` as the container's first process exits 125 with no output; `bash -c 'cmd'` is not enough, because bash runs a lone command by `exec`. `run.sh` adds a second statement.
- The installed `kwin_wayland` carries `cap_sys_nice`; a container user without that capability gets "Operation not permitted". `FH_RIG_KWIN` names a copy without the file capability (the image keeps one in `/opt/sd762/fixtures/kwin-bin`).
- On a split-eye panel a full-screen window is one eye wide (960×1080 on a 1920×1080 panel) and KWin draws it into both eyes; the picture paints one view.
- A Qt raster window stopped after three frames: KWin kept its shared-memory buffers while it streamed the panel. The picture draws through OpenGL.
- The installed FreeRDP-Client package of a static core names a target `rdpsnd-common` it does not install, so `find_package` fails; `CMakeLists.txt` names the archives.
