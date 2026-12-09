#!/bin/bash
# at-stop-receiver.sh OUT (FH_RIG_AT_SCRIPT; row 1034, trap 69): the phone stops mid-stream: the receiver (rig-session) is
# stopped FH_RIG_AT seconds in and never continued; the link stays up. Times are CLOCK_MONOTONIC, as the logs'.
out=$1
mono() { python3 -c 'import time; print(f"{time.monotonic():.3f}")'; }
receiver=""
for p in /proc/[0-9]*; do
  if tr '\0' ' ' < "$p/cmdline" 2>/dev/null | grep -q '^[^ ]*rig-session '; then receiver=${p#/proc/}; break; fi
done
[ -n "$receiver" ] || { echo "no receiver"; exit 1; }
echo "$(mono) the receiver (rig-session $receiver) stops; last acknowledgement before it: see server.log"
kill -STOP "$receiver"
