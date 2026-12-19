#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs one rig row in its own container with no network, then removes the container by its name.
# A shell stays the container's first process (a second statement keeps bash from exec'ing its only command):
# timeout as process 1 exits 125 (skill stereo-proof-rig).
# Usage: run.sh ROW LINK CODEC SECONDS
# Environment:
#   DOCKER_HOST         the container socket to use
#   FH_RIG_BIN          host folder holding rig-session and rig-picture
#   FH_RIG_RECORD_MESSAGES  record this many headset video messages to headset-video.rec (0: none)
#   FH_RIG_READY_AT_OFFER   1: the receiver answers the HEVC offer at once, before the graphics pipeline confirms
#                           its capabilities (the red of KRdp's ordering trap); default 0
#   FH_RIG_DUMP_FRAME       write the Nth received picture to frame-N.ppm (0: none)
#   FH_RIG_DUMP_EVERY       keep every Nth taken picture as taken-T-frame-L-R.ppm, written after the row (0: none)
#   FH_RIG_DUMP_MAX         at most this many kept pictures (default 40)
#   FH_RIG_CONTENT          optional host path of a picture the rig picture shows instead of its bar (the artifact measure)
#   FH_RIG_PAN              pixels the content moves left each painted frame (default 4)
#   FH_RIG_OUT          host folder that receives the row folder ROW
#   FH_RIG_NAME         container name prefix (the lane's prefix)
#   FH_RIG_IDS          file that receives each container's full ID before it is removed
#   FH_RIG_IMAGE        the image with KWin, PipeWire and KRdp (default sd762-protocol-build:28)
#   FH_RIG_KWIN         a kwin_wayland without file capabilities (default: the image's copy in /opt/sd762/fixtures/kwin-bin)
#   FH_RIG_RENDER_NODE  the render node for KWin and the encoders, for example /dev/dri/renderD128 (required: without one
#                       KWin composites with QPainter and refuses every screencast, "Unsupported compositing type")
#   FH_RIG_CDI          optional CDI device name for the card, for example nvidia.com/gpu=0: the row gets the card, its render
#                       node and its driver libraries through CDI, and FH_RIG_RENDER_NODE names that card's node (renderD129)
#   FH_RIG_TRACKED      1: the iStereoVR row (native link only): KRdp's panel service, the tracked descriptor, poses
#   FH_RIG_MOTION       host path of the motion file for the tracked row (ios/Tests/head-motion.rec)
#   FH_RIG_LENS         the tracked row's viewer id in the panel descriptor (default none; custom for the Custom viewer)
#   FH_RIG_MENU         the tracked row works iStereoVR's on-screen menu on a fixed script: 1 with a game controller on the phone
#                       (check.py tracked-menu), message with the computer's controller through MENU_KEY and the rig's
#                       stand-in computer (tracked-message), volume with the volume buttons as iOS shows them (tracked-volume)
#   FH_RIG_LOG_RULES    optional QT_LOGGING_RULES for every program of the row (default: KRdp and KPipeWire debug)
#   FH_RIG_CLOCK        1: the second clock (rig-clock, from FH_RIG_BIN) logs every 10 ms to clock.log in the row's container
#   FH_RIG_KWIN_PERF    1: KWin logs every presented frame to "kwin perf statistics Virtual-1.csv" in the row folder
#   FH_RIG_PICTURE_DEBUG  1: the picture's Wayland requests and events (WAYLAND_DEBUG) go to picture.log
#   FH_RIG_PICTURE_LOG_RULES  optional QT_LOGGING_RULES for the picture alone (for example qt.qpa.wayland*=true)
#   FH_RIG_AT_SCRIPT    optional host path of a script run inside the row FH_RIG_AT seconds (default 10) into the session,
#                       with the row folder as its argument (Display Settings' tools against the panel, a mode change)
#   FH_RIG_TIMESTAMPS   1: every Qt message of KWin, KRdp and KPipeWire carries the time since boot
#   FH_RIG_RECEIVER_PANEL  optional WxH: the receiver's own panel when it differs from the picture KRdp sends
#   FH_RIG_ANY_SIZE=1   the panel descriptor carries "anySize": true, as the apps of flat-headset order1034 send it (kdeconnect
#                       echoes the app's descriptor; the rig writes its own), so KRdp +17 asks no size and KWin sends its
#                       transmission size; unset, the rig stands in for an older app
#   FH_RIG_LINK_AUTOMATIC=1  with a link format: the descriptor marks it as the Android app's own Automatic guess
#                       ("linkFormatAutomatic": true); KRdp from +stereo3d26 then calibrates as on the native link.
#                       With any link format the receiver shows the stream in the format the app would, from the
#                       computer's confirmation (row.sh: link-confirmation.py; the row's link-shown says which)
#   FH_RIG_DECODER_REFUSES optional WxH: the receiver's decoder refuses to open a picture larger than WxH (a phone whose
#                       decoder takes less), for the refusal and the stop that tells the computer why
#   FH_RIG_MEMORY=1     every file the row writes while it runs goes to a tmpfs of the container (/outm), copied to
#                       the row folder after the row ends: no row file waits on a disk's journal (row 1034, continuation 7)
#   FH_RIG_WRITE_DIR    the same with a host folder instead of the tmpfs (the control: the row's files on that disk)
#   FH_RIG_SOURCE_PICTURES optional WxH[,WxH]: output pictures KWin may fit into the stream (row 1034); the receiver
#                       also reads the frame number where each would stand
#   FH_RIG_TOOLS        optional host folder mounted read only at /rig-tools (FH_RIG_TOOLS=/rig-tools inside), for the
#                       programs a script of FH_RIG_AT_SCRIPT runs (row 1034: Display Settings' page driven by fake input)
#   FH_RIG_PLACE_CLASSES  window classes, separated by commas, that the rig puts full screen on the panel beside its own picture
#                       (for example org.kde.gwenview for a viewer row); any other window stays where KWin places it
#   FH_RIG_HOLD_AFTER   seconds the session stays up after the receiver ended, so a row can watch the desktop after the
#                       phone left (the row's own script stops the receiver)
#   FH_RIG_SPLIT_EYE=0  the panel descriptor without split eye: KWin makes a networked screen with one picture, as for a
#                       Cast device (row 1034: the page shows no transmission resolution for it)
#   FH_RIG_KRDP         optional host folder of a KRdp build (its bin/ holds krdpserver and libKRdp): the row runs that
#                       krdpserver with its libraries first, instead of the image's installed KRdp
set -euo pipefail
row=${1:?}; link=${2:?}; codec=${3:?}; seconds=${4:?}
rig=$(cd "$(dirname "$0")" && pwd)
: "${FH_RIG_BIN:?}" "${FH_RIG_OUT:?}" "${FH_RIG_NAME:?}" "${FH_RIG_IDS:?}"
# Without a render node KWin's virtual output is drawn with QPainter, and KWin answers KRdp's screencast request with
# "Unsupported compositing type": KRdp then ends the session at activation without a log line of its own.
: "${FH_RIG_RENDER_NODE:?a render node is required (KWin refuses screencasts without OpenGL compositing), for example /dev/dri/renderD128}"
image=${FH_RIG_IMAGE:-sd762-protocol-build:28}
name="${FH_RIG_NAME}row-$row"
mkdir -p "$FH_RIG_OUT/$row"
device=()
tracked=()
if [ "${FH_RIG_TRACKED:-0}" = 1 ]; then
  tracked=(-e FH_RIG_TRACKED=1 --mount "type=bind,src=${FH_RIG_MOTION:?},dst=/rig-motion.rec,readonly" -e FH_RIG_MOTION=/rig-motion.rec ${FH_RIG_LENS:+-e "FH_RIG_LENS=$FH_RIG_LENS"} ${FH_RIG_MENU:+-e "FH_RIG_MENU=$FH_RIG_MENU"})
fi
if [ -n "${FH_RIG_KRDP:-}" ]; then
  tracked+=(--mount "type=bind,src=$FH_RIG_KRDP,dst=/krdp,readonly" -e FH_RIG_KRDPSERVER=/krdp/bin/krdpserver -e LD_LIBRARY_PATH=/krdp/bin)
fi
if [ -n "${FH_RIG_CONTENT:-}" ]; then
  tracked+=(--mount "type=bind,src=$FH_RIG_CONTENT,dst=/rig-content.png,readonly" -e FH_RIG_CONTENT=/rig-content.png -e FH_RIG_PAN="${FH_RIG_PAN:-4}")
fi
if [ -n "${FH_RIG_TOOLS:-}" ]; then
  tracked+=(--mount "type=bind,src=$FH_RIG_TOOLS,dst=/rig-tools,readonly" -e FH_RIG_TOOLS=/rig-tools)
fi
if [ -n "${FH_RIG_AT_SCRIPT:-}" ]; then
  tracked+=(--mount "type=bind,src=$FH_RIG_AT_SCRIPT,dst=/rig-at.sh,readonly" -e FH_RIG_AT_SCRIPT=/rig-at.sh -e FH_RIG_AT="${FH_RIG_AT:-10}")
fi
if [ -n "${FH_RIG_CDI:-}" ]; then
  device=(--device "$FH_RIG_CDI" --group-add "$(stat -c %g "$FH_RIG_RENDER_NODE")" -e "FH_RIG_RENDER_NODE=$FH_RIG_RENDER_NODE")
elif [ -n "${FH_RIG_RENDER_NODE:-}" ]; then
  device=(--device "$FH_RIG_RENDER_NODE" --group-add "$(stat -c %g "$FH_RIG_RENDER_NODE")" -e "FH_RIG_RENDER_NODE=$FH_RIG_RENDER_NODE")
fi
memory=() command='nice -n 10 timeout "$1" dbus-run-session -- bash /rig/row.sh /out "$2" "$3" "$4"; exit $?'
if [ "${FH_RIG_MEMORY:-0}" = 1 ] || [ -n "${FH_RIG_WRITE_DIR:-}" ]; then
  if [ -n "${FH_RIG_WRITE_DIR:-}" ]; then mkdir -p "$FH_RIG_WRITE_DIR/$row"; memory=(--mount "type=bind,src=$FH_RIG_WRITE_DIR/$row,dst=/outm"); else memory=(--tmpfs /outm:rw,exec,size=1g,mode=1777); fi
  command='cp -a /out/. /outm/; nice -n 10 timeout "$1" dbus-run-session -- bash /rig/row.sh /outm "$2" "$3" "$4"; rc=$?; cp -a /outm/. /out/; exit $rc'
fi
docker run -d --name "$name" --pull=never --ulimit core=1 --network none --cpus 4 --user "$(id -u):$(id -g)" "${device[@]}" "${tracked[@]}" \
  --mount "type=bind,src=$rig,dst=/rig,readonly" --mount "type=bind,src=$FH_RIG_BIN,dst=/rig-bin,readonly" \
  --mount "type=bind,src=$FH_RIG_OUT/$row,dst=/out" -e FH_RIG_BIN=/rig-bin -e FH_RIG_KWIN="${FH_RIG_KWIN:-/opt/sd762/fixtures/kwin-bin/kwin_wayland}" \
  -e FH_RIG_RECORD_MESSAGES="${FH_RIG_RECORD_MESSAGES:-0}" -e FH_RIG_READY_AT_OFFER="${FH_RIG_READY_AT_OFFER:-0}" -e FH_RIG_DUMP_FRAME="${FH_RIG_DUMP_FRAME:-0}" \
  -e FH_RIG_DUMP_EVERY="${FH_RIG_DUMP_EVERY:-0}" -e FH_RIG_DUMP_MAX="${FH_RIG_DUMP_MAX:-40}" ${FH_RIG_LOG_RULES:+-e "FH_RIG_LOG_RULES=$FH_RIG_LOG_RULES"} \
  ${FH_RIG_ANY_SIZE:+-e "FH_RIG_ANY_SIZE=$FH_RIG_ANY_SIZE"} ${FH_RIG_LINK_AUTOMATIC:+-e "FH_RIG_LINK_AUTOMATIC=$FH_RIG_LINK_AUTOMATIC"} ${FH_RIG_SPLIT_EYE:+-e "FH_RIG_SPLIT_EYE=$FH_RIG_SPLIT_EYE"} ${FH_RIG_PLACE_CLASSES:+-e "FH_RIG_PLACE_CLASSES=$FH_RIG_PLACE_CLASSES"} ${FH_RIG_PLACE_WINDOWED:+-e "FH_RIG_PLACE_WINDOWED=$FH_RIG_PLACE_WINDOWED"} ${FH_RIG_PIPEWIRE_DEBUG:+-e "FH_RIG_PIPEWIRE_DEBUG=$FH_RIG_PIPEWIRE_DEBUG"} ${FH_RIG_HOLD_AFTER:+-e "FH_RIG_HOLD_AFTER=$FH_RIG_HOLD_AFTER"} ${FH_RIG_LINK:+-e "FH_RIG_LINK=$FH_RIG_LINK"} ${FH_RIG_RECEIVER_PANEL:+-e "FH_RIG_RECEIVER_PANEL=$FH_RIG_RECEIVER_PANEL"} ${FH_RIG_DECODER_REFUSES:+-e "FH_RIG_DECODER_REFUSES=$FH_RIG_DECODER_REFUSES"} ${FH_RIG_SOURCE_PICTURES:+-e "FH_RIG_SOURCE_PICTURES=$FH_RIG_SOURCE_PICTURES"} -e FH_RIG_TIMESTAMPS="${FH_RIG_TIMESTAMPS:-0}" -e FH_RIG_CLOCK="${FH_RIG_CLOCK:-0}" -e FH_RIG_KWIN_PERF="${FH_RIG_KWIN_PERF:-0}" -e FH_RIG_PICTURE_DEBUG="${FH_RIG_PICTURE_DEBUG:-0}" \
  ${FH_RIG_PICTURE_LOG_RULES:+-e "FH_RIG_PICTURE_LOG_RULES=$FH_RIG_PICTURE_LOG_RULES"} \
  "${memory[@]}" "$image" bash -c "$command" row $((seconds + 120)) "$link" "$codec" "$seconds" > /dev/null
id=$(docker inspect -f '{{.Id}}' "$name")
status=$(docker wait "$name")
docker logs "$name" > "$FH_RIG_OUT/$row/container.log" 2>&1 || true
printf '%s %s\n' "$id" "$name" >> "$FH_RIG_IDS"
docker rm "$name" > /dev/null
printf '%s %s %s: container exit %s\n' "$row" "$link" "$codec" "$status"
