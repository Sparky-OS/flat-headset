#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# One rig row, inside a container with no network: a 1920x1080 KWin, KRdp with the panel descriptor,
# the moving rig picture on the panel, then the receiver's own session code for SECONDS.
# Usage: row.sh OUT LINK CODEC SECONDS   (LINK: native sbs-720 tb-half-720 sbs-half-720 tb-720; CODEC: h264 hevc)
set -euo pipefail
out=${1:?}; link=${2:?}; codec=${3:?}; seconds=${4:?}
rig=$(cd "$(dirname "$0")" && pwd)
bin=${FH_RIG_BIN:?the folder with rig-session and rig-picture}
# The installed kwin_wayland carries cap_sys_nice, which a container user without that capability cannot execute
# ("Operation not permitted"); FH_RIG_KWIN names a byte-identical copy without the file capability.
mkdir -p "$out/home" "$out/run"; chmod 700 "$out/run"
export HOME="$out/home" XDG_RUNTIME_DIR="$out/run" LANG=C.UTF-8 KWIN_DISABLE_VULKAN=1 QT_QPA_PLATFORM=offscreen
export KWIN_WAYLAND_NO_PERMISSION_CHECKS=1
export QT_LOGGING_RULES='org.kde.krdp*=true;kpipewire*=true;kwin_*.debug=false'
[ -n "${FH_RIG_RENDER_NODE:-}" ] && export KWIN_RENDER_NODES="$FH_RIG_RENDER_NODE"
case "$link" in
  native) decoded=1920x1080 ;; sbs-720) decoded=2560x720 ;; tb-720) decoded=1280x1440 ;;
  tb-half-720|sbs-half-720) decoded=1280x720 ;; *) echo "unknown link $link" >&2; exit 2 ;;
esac
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$out/key.pem" -out "$out/cert.pem" -subj /CN=is762i-rig -days 1 > "$out/certificate.log" 2>&1
head -c 18 /dev/urandom | base64 > "$out/password"; chmod 600 "$out/password"
python3 -I - "$out/panel.json" "$link" <<'PANEL'
import json, sys
panel = dict(version=1, identity='is762i-panel', name='Flat Headset rig', width=1920, height=1080, refreshMilliHz=60000,
             scale=1, widthMm=0, heightMm=0, splitEye=True, lensProfile='none')
if sys.argv[2] != 'native':
    panel.update(version=2, linkFormat=sys.argv[2])
json.dump(panel, open(sys.argv[1], 'w'))
PANEL
date -u +%FT%TZ > "$out/started"; cat /proc/loadavg > "$out/load-start"
pids=()
cleanup() { for p in "${pids[@]}"; do kill "$p" 2>/dev/null || true; done; wait 2>/dev/null || true; }
trap cleanup EXIT
pipewire > "$out/pipewire.log" 2>&1 & pids+=($!)
wireplumber > "$out/wireplumber.log" 2>&1 & pids+=($!)
"${FH_RIG_KWIN:-kwin_wayland}" --no-lockscreen --virtual --socket is762i --width 1920 --height 1080 > "$out/kwin.log" 2>&1 & kwin=$!; pids+=($kwin)
for _ in $(seq 1 80); do [ -S "$XDG_RUNTIME_DIR/is762i" ] && break; sleep .25; done
test -S "$XDG_RUNTIME_DIR/is762i"
export WAYLAND_DISPLAY=is762i QT_QPA_PLATFORM=wayland
script=
for _ in $(seq 1 40); do script=$(qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript "$rig/place.js" is762iplace 2>/dev/null) && break; sleep .25; done
test -n "$script"
qdbus6 org.kde.KWin "/Scripting/Script$script" org.kde.kwin.Script.run
if [ "$codec" = hevc ]; then hevc=1; else hevc=0; fi
krdpserver --plasma --panel-descriptor "$out/panel.json" -u bench -p "$(cat "$out/password")" --address 127.0.0.1 --port 3391 \
  --certificate "$out/cert.pem" --certificate-key "$out/key.pem" > "$out/server.log" 2>&1 & server=$!; pids+=($server)
for _ in $(seq 1 40); do (exec 3<>/dev/tcp/127.0.0.1/3391) 2>/dev/null && break; sleep .25; done
WAYLAND_DEBUG=${FH_RIG_PICTURE_DEBUG:-0} "$bin/rig-picture" "$out/picture-frames.log" > "$out/picture.log" 2>&1 & picture=$!; pids+=($picture)
cputime() { awk '{print $14+$15}' "/proc/$1/stat" 2>/dev/null || echo 0; }
"$bin/rig-session" --port=3391 --user=bench --password-file="$out/password" --certificate="$out/cert.pem" \
  --decoded="$decoded" --panel=1920x1080 --millihz=60000 --seconds="$seconds" --layout="$link" --hevc="$hevc" --out="$out" \
  --record-messages="${FH_RIG_RECORD_MESSAGES:-0}" --ready-at-offer="${FH_RIG_READY_AT_OFFER:-0}" --dump-frame="${FH_RIG_DUMP_FRAME:-0}" \
  > "$out/receiver.log" 2>&1 & receiver=$!
wait "$receiver"; echo "$?" > "$out/receiver-exit"
cat /proc/loadavg > "$out/load-end"; date -u +%FT%TZ > "$out/ended"
printf '{"server": %s, "kwin": %s, "picture": %s, "ticksPerSecond": %s}\n' "$(cputime $server)" "$(cputime $kwin)" "$(cputime $picture)" "$(getconf CLK_TCK)" > "$out/cpu-ticks.json"
kill -TERM "$server" 2>/dev/null || true; sleep 1
