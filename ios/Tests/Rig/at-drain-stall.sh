#!/bin/bash
# at-drain-stall.sh OUT (FH_RIG_AT_SCRIPT with FH_RIG_AT=1; row 1034, trap 69): the shaped link stalls 2318 ms when KRdp begins its first
# drain before a new size (the drain measured in c23-t-3M-amd-hevc-1-k75r27), then carries on at its rate. The link
# relay is stopped and continued; the phone (the receiver) is never touched. Times are CLOCK_MONOTONIC, as the logs'.
out=$1
mono() { python3 -c 'import time; print(f"{time.monotonic():.3f}")'; }
for i in $(seq 1 1200); do grep -q 'the link drains before' "$out/server.log" 2>/dev/null && break; sleep 0.05; done
grep -q 'the link drains before' "$out/server.log" || { echo "no drain in the row"; exit 0; }
relay=""
for p in /proc/[0-9]*; do
  if tr '\0' ' ' < "$p/cmdline" 2>/dev/null | grep -q 'link-relay\.py'; then relay=${p#/proc/}; break; fi
done
[ -n "$relay" ] || { echo "no link relay"; exit 1; }
echo "$(mono) the link stalls (relay $relay) for 2318 ms"
kill -STOP "$relay"; sleep 2.318; kill -CONT "$relay"
echo "$(mono) the link carries again"
