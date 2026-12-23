#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# One rig row, inside a container with no network: a 1920x1080 KWin, KRdp with the panel descriptor,
# the moving rig picture on the panel, then the receiver's own session code for SECONDS.
# Usage: row.sh OUT LINK CODEC SECONDS   (LINK: native sbs-720 tb-half-720 sbs-half-720 tb-720; CODEC: h264 hevc automatic)
# FH_RIG_TRACKED=1: iStereoVR. KRdp runs as its panel service (krdpserver --panel-service, FH_RIG_KRDPSERVER names the
# program), the receiver writes its tracked descriptor, rig-acquire asks the panel service for it over D-Bus as the
# computer's KDE Connect plugin does and holds the lease, and the motion file FH_RIG_MOTION stands in for Core Motion.
# A pause in the picture: FH_RIG_CLOCK=1 runs the second clock (rig-clock, clock.log, every 10 ms) in the same container;
# FH_RIG_KWIN_PERF=1 has KWin write each presented frame to "kwin perf statistics Virtual-1.csv" (KWIN_LOG_PERFORMANCE_DATA);
# FH_RIG_PICTURE_DEBUG=1 writes the picture's Wayland requests and events to picture.log, and FH_RIG_PICTURE_LOG_RULES
# gives the picture alone its Qt logging rules (for example qt.qpa.wayland*=true).
set -euo pipefail
out=${1:?}; link=${2:?}; codec=${3:?}; seconds=${4:?}
rig=$(cd "$(dirname "$0")" && pwd)
bin=${FH_RIG_BIN:?the folder with rig-session and rig-picture}
# The installed kwin_wayland carries cap_sys_nice, which a container user without that capability cannot execute
# ("Operation not permitted"); FH_RIG_KWIN names a byte-identical copy without the file capability.
mkdir -p "$out/home" "$out/run"; chmod 700 "$out/run"
export HOME="$out/home" XDG_RUNTIME_DIR="$out/run" LANG=C.UTF-8 KWIN_DISABLE_VULKAN=1 QT_QPA_PLATFORM=offscreen
export KWIN_WAYLAND_NO_PERMISSION_CHECKS=1
# KWin's ScreenShot2 without its permission prompt, so a script in the row (FH_RIG_AT_SCRIPT) can capture the rig's output
export KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1
export QT_LOGGING_RULES=${FH_RIG_LOG_RULES:-'org.kde.krdp*=true;kpipewire*=true;kwin_*.debug=false'}
[ -n "${FH_RIG_RENDER_NODE:-}" ] && export KWIN_RENDER_NODES="$FH_RIG_RENDER_NODE"
# FH_RIG_TIMESTAMPS=1: every Qt message carries the time since boot (the clock of receiver-frames.log and the steps).
[ "${FH_RIG_TIMESTAMPS:-0}" = 1 ] && export QT_MESSAGE_PATTERN='[%{time boot}] %{category}: %{message}'
decoded_for() {
  case "$1" in
    native) decoded=1920x1080 ;; sbs-720) decoded=2560x720 ;; tb-720) decoded=1280x1440 ;;
    tb-half-720|sbs-half-720) decoded=1280x720 ;; *) echo "unknown link $1" >&2; exit 2 ;;
  esac
  # FH_RIG_RECEIVER_PANEL=WxH: the receiver's own panel (its grant) differs from what KRdp sends, as a phone's panel
  # differs from a link format's picture (a 2560x720 sbs-720 picture on a 1920x1080 phone) or from a smaller transmission.
  decoded=${FH_RIG_RECEIVER_PANEL:-$decoded}
}
decoded_for "$link"
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$out/key.pem" -out "$out/cert.pem" -subj /CN=is762i-rig -days 1 > "$out/certificate.log" 2>&1
head -c 18 /dev/urandom | base64 > "$out/password"; chmod 600 "$out/password"
python3 -I - "$out/panel.json" "$link" <<'PANEL'
import json, os, sys
panel = dict(version=1, identity='is762i-panel', name='Flat Headset rig', width=1920, height=1080, refreshMilliHz=60000,
             scale=1, widthMm=0, heightMm=0, splitEye=os.environ.get('FH_RIG_SPLIT_EYE', '1') != '0', lensProfile='none')
if os.environ.get('FH_RIG_ANY_SIZE') == '1':
    panel['anySize'] = True
if sys.argv[2] != 'native':
    panel.update(version=2, linkFormat=sys.argv[2])
    # the Android app's own Automatic guess of that format, marked (row 1034, continuation 21)
    if os.environ.get('FH_RIG_LINK_AUTOMATIC') == '1':
        panel['linkFormatAutomatic'] = True
json.dump(panel, open(sys.argv[1], 'w'))
PANEL
date -u +%FT%TZ > "$out/started"; cat /proc/loadavg > "$out/load-start"
pids=()
cleanup() { for p in "${pids[@]}"; do kill "$p" 2>/dev/null || true; done; wait 2>/dev/null || true; }
trap cleanup EXIT
[ "${FH_RIG_CLOCK:-0}" = 1 ] && { "$bin/rig-clock" "$out/clock.log" 10 & pids+=($!); }
# FH_RIG_PIPEWIRE_DEBUG: the PipeWire daemon's own log levels (PIPEWIRE_DEBUG, for example 2,pw.link:4,mod.client-node:4),
# given to the daemon alone so that the programs under test keep their timing.
if [ -n "${FH_RIG_PIPEWIRE_DEBUG:-}" ]; then
  case "$FH_RIG_PIPEWIRE_DEBUG" in *[!A-Za-z0-9.,:*_-]*) echo "FH_RIG_PIPEWIRE_DEBUG takes PipeWire's level list" >&2; exit 2 ;; esac
  PIPEWIRE_DEBUG=$FH_RIG_PIPEWIRE_DEBUG pipewire > "$out/pipewire.log" 2>&1 & pids+=($!)
else
  pipewire > "$out/pipewire.log" 2>&1 & pids+=($!)
fi
# WirePlumber ends at once when PipeWire's socket is not there yet, and the row then has no picture: seen once on a loaded
# machine ("Failed to connect to PipeWire", 0 pictures; row 762i, continuation 18), so the socket is waited for as KWin's is.
for _ in $(seq 1 80); do [ -S "$XDG_RUNTIME_DIR/pipewire-0" ] && break; sleep .25; done
[ -S "$XDG_RUNTIME_DIR/pipewire-0" ] || { echo "PipeWire did not start (pipewire.log)" >&2; exit 3; }
wireplumber > "$out/wireplumber.log" 2>&1 & pids+=($!)
# KWin writes its performance file into its working folder, so it starts in the row's folder.
(cd "$out" && KWIN_LOG_PERFORMANCE_DATA=${FH_RIG_KWIN_PERF:-0} exec "${FH_RIG_KWIN:-kwin_wayland}" --no-lockscreen --virtual --socket is762i \
  --width 1920 --height 1080 > "$out/kwin.log" 2>&1) & kwin=$!; pids+=($kwin)
for _ in $(seq 1 80); do [ -S "$XDG_RUNTIME_DIR/is762i" ] && break; sleep .25; done
test -S "$XDG_RUNTIME_DIR/is762i"
export WAYLAND_DISPLAY=is762i QT_QPA_PLATFORM=wayland
script=
place=$rig/place.js
if [ -n "${FH_RIG_PLACE_CLASSES:-}" ]; then
  case "$FH_RIG_PLACE_CLASSES" in *[!A-Za-z0-9._,-]*) echo "FH_RIG_PLACE_CLASSES takes window classes separated by commas" >&2; exit 2 ;; esac
  place=$XDG_RUNTIME_DIR/place.js
  sed "s/^const classes = \[\"rig-picture\"\];/const classes = [\"rig-picture\", \"${FH_RIG_PLACE_CLASSES//,/\", \"}\"];/" "$rig/place.js" > "$place"
fi
# FH_RIG_PLACE_WINDOWED: window classes sent to the panel output but not made full screen (a window that covers part of
# the phone's screen), separated by commas.
if [ -n "${FH_RIG_PLACE_WINDOWED:-}" ]; then
  case "$FH_RIG_PLACE_WINDOWED" in *[!A-Za-z0-9._,-]*) echo "FH_RIG_PLACE_WINDOWED takes window classes separated by commas" >&2; exit 2 ;; esac
  src=$place; place=$XDG_RUNTIME_DIR/place-windowed.js
  sed "s/^const windowed = \[\];/const windowed = [\"${FH_RIG_PLACE_WINDOWED//,/\", \"}\"];/" "$src" > "$place"
fi
for _ in $(seq 1 40); do script=$(qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript "$place" is762iplace 2>/dev/null) && break; sleep .25; done
test -n "$script"
qdbus6 org.kde.KWin "/Scripting/Script$script" org.kde.kwin.Script.run
case "$codec" in h264|hevc|automatic) ;; *) echo "unknown codec $codec" >&2; exit 2 ;; esac
if [ "${FH_RIG_TRACKED:-0}" = 1 ]; then
  [ "$link" = native ] || { echo "the tracked row is native only" >&2; exit 2; }
  "${FH_RIG_KRDPSERVER:-krdpserver}" --panel-service > "$out/server.log" 2>&1 & server=$!; pids+=($server)
  # Wait for the row's own server to own the name: a call to the name before that would make D-Bus start the image's
  # installed krdpserver from its service file instead, and the row would measure the wrong KRdp.
  for _ in $(seq 1 80); do qdbus6 2>/dev/null | grep -q 'org\.kde\.krdp\.PanelSessions$' && break; sleep .25; done
  qdbus6 2>/dev/null | grep -q 'org\.kde\.krdp\.PanelSessions$' || { echo "the panel service did not start" >&2; exit 3; }
  qdbus6 org.kde.krdp.PanelSessions /PanelSessions > "$out/panel-service.introspect" 2>&1 || true
  cputime() { awk '{print $14+$15}' "/proc/$1/stat" 2>/dev/null || echo 0; }
  "$bin/rig-session" --tracked=1 ${FH_RIG_LENS:+--lens="$FH_RIG_LENS"} ${FH_RIG_MENU:+--menu="$FH_RIG_MENU"} --motion="${FH_RIG_MOTION:?}" --decoded="$decoded" --panel=1920x1080 --millihz=60000 \
    --seconds="$seconds" --layout="$link" --codec="$codec" --out="$out" > "$out/receiver.log" 2>&1 & receiver=$!
  for _ in $(seq 1 120); do [ -f "$out/panel-request.json" ] && break; sleep .25; done
  "$bin/rig-acquire" "$out/panel-request.json" "$out/acquire-reply.json" > "$out/acquire.log" 2>&1 & pids+=($!)
  for _ in $(seq 1 120); do [ -f "$out/acquire-reply.json" ] && break; sleep .25; done
  WAYLAND_DEBUG=0 "$bin/rig-picture" "$out/picture-frames.log" > "$out/picture.log" 2>&1 & picture=$!; pids+=($picture)
  # FH_RIG_HOLD_AFTER: seconds the session stays up after the receiver ended (a phone that left while the desktop goes on);
# the receiver's exit is then recorded whatever it is, since the row's own script stops it
case "${FH_RIG_HOLD_AFTER:-0}" in
  0) wait "$receiver"; echo "$?" > "$out/receiver-exit" ;;
  *[!0-9]*) echo "FH_RIG_HOLD_AFTER takes whole seconds" >&2; exit 2 ;;
  *) rc=0; wait "$receiver" || rc=$?; echo "$rc" > "$out/receiver-exit"; sleep "$FH_RIG_HOLD_AFTER" ;;
esac
  cat /proc/loadavg > "$out/load-end"; date -u +%FT%TZ > "$out/ended"
  printf '{"server": %s, "kwin": %s, "picture": %s, "ticksPerSecond": %s}\n' "$(cputime $server)" "$(cputime $kwin)" "$(cputime $picture)" "$(getconf CLK_TCK)" > "$out/cpu-ticks.json"
  kill -TERM "$server" 2>/dev/null || true; sleep 1
  exit 0
fi
# The format the receiver shows the stream in follows the computer's confirmation of the descriptor, by the Android app's
# own rule (link-confirmation.py, the cases its unit tests share; row 1034, trap 71). The row's KRdp answers the descriptor
# as its panel service over its own discovery's transport, "ssdp" (the standalone app's route: KRdp's discovery writes that
# reply's descriptor into the phone's connect message), and the receiver's picture size and layout become those of the
# format the app would give its view. A guess the computer set aside is shown as the native link; a computer that keeps
# the guess (KRdp up to +stereo3d25) keeps it. Before this the receiver took the guess whatever the computer sent.
shown=$link
if [ "$link" != native ]; then
  "${FH_RIG_KRDPSERVER:-krdpserver}" --panel-service > "$out/confirm-server.log" 2>&1 & confirmer=$!; pids+=($confirmer)
  # the row's own server must own the name first, or D-Bus would start the image's installed krdpserver (as above)
  for _ in $(seq 1 80); do qdbus6 2>/dev/null | grep -q 'org\.kde\.krdp\.PanelSessions$' && break; sleep .25; done
  qdbus6 2>/dev/null | grep -q 'org\.kde\.krdp\.PanelSessions$' || { echo "the panel service did not start for the confirmation" >&2; exit 3; }
  "$bin/rig-acquire" --confirm=ssdp "$out/panel.json" "$out/confirmed-panel.json" > "$out/confirm.log" 2>&1 \
    || { echo "the computer did not confirm the panel (confirm.log)" >&2; exit 3; }
  kill -TERM "$confirmer" 2>/dev/null || true; wait "$confirmer" 2>/dev/null || true
  shown=$(python3 -I "$rig/link-confirmation.py" "$out/panel.json" "$out/confirmed-panel.json" 2>> "$out/confirm.log") \
    || { echo "the app refuses the computer's reply (confirm.log)" >&2; exit 3; }
  decoded_for "$shown"
fi
printf 'asked %s shown %s decoded %s\n' "$link" "$shown" "$decoded" > "$out/link-shown"
"${FH_RIG_KRDPSERVER:-krdpserver}" --plasma --panel-descriptor "$out/panel.json" -u bench -p "$(cat "$out/password")" --address 127.0.0.1 --port 3391 \
  --certificate "$out/cert.pem" --certificate-key "$out/key.pem" > "$out/server.log" 2>&1 & server=$!; pids+=($server)
for _ in $(seq 1 40); do (exec 3<>/dev/tcp/127.0.0.1/3391) 2>/dev/null && break; sleep .25; done
# FH_RIG_LINK: a shaped link between the receiver and KRdp (link-relay.py: rate, delay, jitter, loss, queue, a change at a time),
# in user space inside this container's own network namespace; the receiver then reaches KRdp through port 3392.
port=3391
if [ -n "${FH_RIG_LINK:-}" ]; then
  python3 "$rig/link-relay.py" 3392 3391 "$FH_RIG_LINK" "$out/link.log" > "$out/link-relay.log" 2>&1 & relay=$!; pids+=($relay)
  for _ in $(seq 1 40); do (exec 3<>/dev/tcp/127.0.0.1/3392) 2>/dev/null && break; sleep .25; done
  port=3392
fi
content=()
[ -n "${FH_RIG_CONTENT:-}" ] && content=("$FH_RIG_CONTENT" "${FH_RIG_PAN:-4}")
WAYLAND_DEBUG=${FH_RIG_PICTURE_DEBUG:-0} QT_LOGGING_RULES=${FH_RIG_PICTURE_LOG_RULES:-$QT_LOGGING_RULES} \
  "$bin/rig-picture" "$out/picture-frames.log" "${content[@]}" > "$out/picture.log" 2>&1 & picture=$!; pids+=($picture)
cputime() { awk '{print $14+$15}' "/proc/$1/stat" 2>/dev/null || echo 0; }
"$bin/rig-session" --port="$port" --user=bench --password-file="$out/password" --certificate="$out/cert.pem" \
  --decoded="$decoded" --panel=1920x1080 --millihz=60000 --seconds="$seconds" --layout="$shown" --codec="$codec" --out="$out" \
  --record-messages="${FH_RIG_RECORD_MESSAGES:-0}" --ready-at-offer="${FH_RIG_READY_AT_OFFER:-0}" --dump-frame="${FH_RIG_DUMP_FRAME:-0}" \
  --dump-every="${FH_RIG_DUMP_EVERY:-0}" --dump-max="${FH_RIG_DUMP_MAX:-40}" \
  > "$out/receiver.log" 2>&1 & receiver=$!
# FH_RIG_AT_SCRIPT: a script run inside the row FH_RIG_AT seconds (default 10) into the session, with the row folder as
# its argument and the row's KWin, D-Bus session and PipeWire (for example Display Settings' tools against the panel).
if [ -n "${FH_RIG_AT_SCRIPT:-}" ]; then
  (sleep "${FH_RIG_AT:-10}"; bash "$FH_RIG_AT_SCRIPT" "$out") > "$out/at-script.log" 2>&1 & pids+=($!)
fi
# FH_RIG_HOLD_AFTER: seconds the session stays up after the receiver ended (a phone that left while the desktop goes on);
# the receiver's exit is then recorded whatever it is, since the row's own script stops it
case "${FH_RIG_HOLD_AFTER:-0}" in
  0) wait "$receiver"; echo "$?" > "$out/receiver-exit" ;;
  *[!0-9]*) echo "FH_RIG_HOLD_AFTER takes whole seconds" >&2; exit 2 ;;
  *) rc=0; wait "$receiver" || rc=$?; echo "$rc" > "$out/receiver-exit"; sleep "$FH_RIG_HOLD_AFTER" ;;
esac
cat /proc/loadavg > "$out/load-end"; date -u +%FT%TZ > "$out/ended"
printf '{"server": %s, "kwin": %s, "picture": %s, "ticksPerSecond": %s}\n' "$(cputime $server)" "$(cputime $kwin)" "$(cputime $picture)" "$(getconf CLK_TCK)" > "$out/cpu-ticks.json"
kill -TERM "$server" 2>/dev/null || true; sleep 1
