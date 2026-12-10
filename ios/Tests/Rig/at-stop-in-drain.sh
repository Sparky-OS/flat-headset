#!/bin/bash
# at-stop-in-drain.sh OUT (FH_RIG_AT_SCRIPT with FH_RIG_AT=1; row 1034, trap 69): the phone stops when KRdp begins its first
# drain before a new size, the encoder held: the longest wait the acknowledgement deadline allows (the drain's hold, then
# the deadline). The receiver (rig-session) is stopped and never continued; the link stays up. Times are CLOCK_MONOTONIC.
out=$1
mono() { python3 -c 'import time; print(f"{time.monotonic():.3f}")'; }
for i in $(seq 1 1200); do grep -q 'the link drains before' "$out/server.log" 2>/dev/null && break; sleep 0.05; done
grep -q 'the link drains before' "$out/server.log" || { echo "no drain in the row"; exit 0; }
receiver=""
for p in /proc/[0-9]*; do
  if tr '\0' ' ' < "$p/cmdline" 2>/dev/null | grep -q '^[^ ]*rig-session '; then receiver=${p#/proc/}; break; fi
done
[ -n "$receiver" ] || { echo "no receiver"; exit 1; }
echo "$(mono) the receiver (rig-session $receiver) stops in the drain"
kill -STOP "$receiver"
