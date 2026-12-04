#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read one rig row folder and judge it against an expectation; print one JSON line.

h264-picture: the desktop arrived over the graphics pipeline's H.264, both eyes carrying the same frame.
hevc-picture: KRdp streamed HEVC on org.sparky.Headset.Video1 and the receiver decoded it, both eyes the same.
Exit 0 when the row meets the expectation, 1 when it does not.
"""
import json
import re
import statistics
import sys
from pathlib import Path

row = Path(sys.argv[1])
expect = sys.argv[2]
minimum = float(sys.argv[3]) if len(sys.argv) > 3 else 5.0  # pictures per second the receiver must take


def text(name):
    path = row / name
    return path.read_text(errors='replace') if path.exists() else ''


summary = json.loads(text('receiver-summary.json') or '{}')
server, receiver_log = text('server.log'), text('flat-headset.log')
painted = [line.split() for line in text('picture-frames.log').splitlines() if len(line.split()) == 2]
taken = [line.split() for line in text('receiver-frames.log').splitlines() if len(line.split()) == 4]
paint_times = {}
for number, time in painted:
    paint_times.setdefault(int(number), []).append(int(time))
# Latency: a taken picture is matched to the latest paint of its frame number before it was taken.
latencies = []
for _, left, right, time in taken:
    if left != right or int(left) < 0:
        continue
    earlier = [t for t in paint_times.get(int(left), []) if t <= int(time)]
    if earlier:
        latencies.append((int(time) - max(earlier)) / 1e6)
duration = (int(taken[-1][3]) - int(taken[0][3])) / 1e9 if len(taken) > 1 else 0.0
paint_span = (int(painted[-1][1]) - int(painted[0][1])) / 1e9 if len(painted) > 1 else 0.0
late = [int(n) for n in re.findall(r'Late video frames dropped (\d+)', server)]
counters = re.findall(r'Headset video counters: sent (\d+) acknowledged (\d+) queued (\d+)', server)
cpu = json.loads(text('cpu-ticks.json') or '{}')
ticks = cpu.get('ticksPerSecond', 100) or 100
load_start, load_end = text('load-start').split()[:3], text('load-end').split()[:3]
packets = [int(n) for n in re.findall(r'_(?:vaapi|nvenc)\s@\s\S+\] Output packet: .*?size (\d+) bytes', server)]
encoders = sorted(set(re.findall(r'\[(h264_vaapi|hevc_vaapi|libx264|libx265|libopenh264|h264_nvenc|hevc_nvenc)\s@', server)))
result = {
    'row': row.name,
    'expect': expect,
    'paintedFrames': len(painted),
    'paintedPerSecond': round(len(painted) / paint_span, 1) if paint_span else 0,
    'takenFrames': len(taken),
    'takenPerSecond': round(len(taken) / duration, 1) if duration else 0,
    'eyesMatched': summary.get('eyesMatched', 0),
    'latencyMs': {'p50': round(statistics.median(latencies), 1), 'p95': round(sorted(latencies)[int(len(latencies) * .95) - 1], 1),
                  'max': round(max(latencies), 1)} if latencies else None,
    'receiverReplaced': summary.get('framesReplacedBeforeTaken'),
    'krdpLateDropped': late[-1] if late else 0,
    'krdpLateEvents': len(late),
    'headsetCounters': [list(map(int, c)) for c in counters][-1:],
    'liveHevc': 'Headset video: live HEVC Main' in server,
    'h264Fallback': 'Headset video: H.264 fallback' in server,
    'channelRefusedThenData': 'ChannelId 2 not found' in receiver_log,
    'receiverHevcFrames': len(re.findall(r'^.* headset video: HEVC frame', receiver_log, re.M)),
    'encoders': encoders,
    'encodedPackets': len(packets),
    'encodedMbps': round(sum(packets) * 8 / paint_span / 1e6, 2) if packets and paint_span else None,
    'avc420Failures': len(re.findall(r'avc420_decompress failure', receiver_log)),
    'cpuSeconds': {'krdp': round(cpu.get('server', 0) / ticks, 1), 'kwin': round(cpu.get('kwin', 0) / ticks, 1),
                   'picture': round(cpu.get('picture', 0) / ticks, 1), 'receiver': round(summary.get('cpuSeconds', 0), 1)},
    'stationLoad': {'start': load_start, 'end': load_end},
}
enough = duration > 0 and len(taken) / duration >= minimum and summary.get('eyesMatched', 0) >= 0.95 * len(taken)
if expect == 'h264-picture':
    passed = enough and not result['liveHevc']
elif expect == 'hevc-picture':
    passed = enough and result['liveHevc'] and not result['h264Fallback']
else:
    raise SystemExit(f'unknown expectation {expect}')
result['passed'] = passed
print(json.dumps(result))
sys.exit(0 if passed else 1)
