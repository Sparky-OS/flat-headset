#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read one rig row folder and judge it against an expectation; print one JSON line.

h264-picture: the desktop arrived over the graphics pipeline's H.264, both eyes carrying the same frame.
hevc-picture: KRdp streamed HEVC on org.sparky.Headset.Video1 and the receiver decoded it, both eyes the same.
tracked-pose: iStereoVR. KRdp's panel service took the tracked descriptor, the receiver's pose channel reached KRdp, and
  the StereoDroidVR socket received KRdp's head orientation: at least 20 poses a second over the row's second half,
  within 0.5 degrees of the head path the motion file was made from, with the receiver's recenter as a new origin (from
  then on the path turned back by the head's yaw at the recenter, so its first pose looks forward); no
  text drawn over the picture while tracking was active, and every other state drawn (row 1090).
tracked-menu: tracked-pose, and iStereoVR's on-screen menu (round 7) worked on rig-session's script with a game controller
  on the phone: three opens, a recenter chosen in it, the brightness 0.5 to 0.8 in tenths, back and closed by holds,
  closed once by itself; laid out only while open, in both eyes at the same place (round 8, R7-5); the person's own
  brightness given back when the tracked session ended (round 8, R7-1).
tracked-message: tracked-menu, with the computer's controller: the same script as MENU_KEY messages (round 8) through the
  rig's stand-in for a computer that has the menu keys; the phone offered them, the session chose them, all 22 arrived.
tracked-volume: tracked-menu's acts by the volume buttons as iOS shows them (round 8, VolumeKeys): three opens, the
  recenter, 0.6/0.7/0.8, back, closed by a hold and by itself (continuation 12, settled point 6: on the brightness page
  each step is a click, so the held down that goes back takes two clicks, 0.7 and 0.6, and its third step, the hold,
  puts the screen's 0.8 back); under the open menu, one step below the top that a hold
  of up is not seen, at the top that up is not seen, one step below again the hold's notice, and none after the second
  press of down (round 9, point 3), and none on the brightness page, two steps below the top, where a hold of up does
  nothing anyway (continuation 14, settled point 6); KRdp as it is, so the menu keys offered and not chosen.
Every expectation also fails a row whose picture froze or whose session ended while the picture went on: a frame the
rig picture painted that no taken picture shows within FREEZE_LIMIT seconds (the picture painted on, the phone did not
follow). A picture that stops painting (a still screen) paints no frame and is not counted.
Usage: check.py ROW EXPECT [MINIMUM] [SECONDS]: MINIMUM pictures a second the receiver must take (5), SECONDS the row's
length (30), which bounds the frames the receiver was meant to show.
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
seconds = float(sys.argv[4]) if len(sys.argv) > 4 else 30.0  # the row's length
FREEZE_LIMIT = 1.5  # seconds; above the station's journal waits (under 1 s, trap 14), far below a frozen picture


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
# KRdp logs "H.264 fallback" also when the session ends; only a fallback before its last HEVC packet ended the stream.
server_lines = server.splitlines()
fallbacks = [i for i, line in enumerate(server_lines) if 'Headset video: H.264 fallback' in line]
hevc_packets = [i for i, line in enumerate(server_lines) if re.search(r'hevc_(?:vaapi|nvenc) @ \S+\] Output packet', line)]
fallback_during_stream = bool(fallbacks) and (not hevc_packets or fallbacks[0] < hevc_packets[-1])
# With time stamps on KRdp's lines (FH_RIG_TIMESTAMPS=1, the same clock as the receiver's takes) a fallback is during the
# stream when the receiver took pictures after it; NVENC logs no packet lines, so the session's own end counted before.
def menu_layout(lines, panel):
    """Round 8, R7-5: each view the menu showed, laid out as the app lays it out (rig-session writes, per view, the menu's
    box in each eye and the notice's strip, from inBothEyes and osd::parts, the functions Desktop.mm's FHMenuPair draws
    with). Closed: nothing laid out. Open: the box inside each eye, the same size and height in both, the right eye's half
    a panel to the right; the notice's strip exactly when the view has a notice, under the box, inside the eye. A view
    line with no layout is wrong (round 7's rows wrote none)."""
    width, height = panel if len(panel) == 2 else (0, 0)
    rect = r'(-?[0-9.]+),(-?[0-9.]+),(-?[0-9.]+),(-?[0-9.]+)'
    pair = re.compile(r' L ' + rect + r' R ' + rect)
    shown, wrong = 0, []
    def inside(r, left):
        x0 = 0 if left else width / 2
        return r[0] >= x0 - 0.05 and r[1] >= -0.05 and r[0] + r[2] <= x0 + width / 2 + 0.05 and r[1] + r[3] <= height + 0.05 and r[2] > 0 and r[3] > 0
    def same_place(l, r):
        return abs(r[0] - l[0] - width / 2) <= 0.15 and all(abs(r[k] - l[k]) <= 0.15 for k in (1, 2, 3))
    for line in lines:
        if ' shown ' not in line:
            continue
        shown += 1
        view = line.split(' shown ', 1)[1]
        if ' at ' not in view:
            wrong.append('no layout: ' + line)
            continue
        described, layout = view.split(' at ', 1)
        if described.startswith('closed'):
            if layout.strip() != 'none':
                wrong.append('laid out while closed: ' + line)
            continue
        parts = layout.split(' notice ')
        box = pair.match(' ' + parts[0].strip())
        if not box or not width:
            wrong.append('open with no box: ' + line)
            continue
        l, r = [float(v) for v in box.groups()[:4]], [float(v) for v in box.groups()[4:]]
        if not (inside(l, True) and inside(r, False) and same_place(l, r)):
            wrong.append('box not in both eyes at the same place: ' + line)
        has_notice = 'notice: ' in described
        if has_notice != (len(parts) == 2):
            wrong.append('notice strip without a notice or a notice without its strip: ' + line)
            continue
        if has_notice:
            strip = pair.match(' ' + parts[1].strip())
            if not strip:
                wrong.append('unreadable notice strip: ' + line)
                continue
            nl, nr = [float(v) for v in strip.groups()[:4]], [float(v) for v in strip.groups()[4:]]
            if not (inside(nl, True) and inside(nr, False) and same_place(nl, nr) and nl[1] >= l[1] + l[3] - 0.05):
                wrong.append('notice strip not under the box in both eyes: ' + line)
    return {'shown': shown, 'wrong': wrong[:5], 'wrongCount': len(wrong)}


def stamp(line):
    m = re.match(r'\[\s*(\d+\.\d+)\]', line)
    return float(m.group(1)) if m else None
if fallbacks and taken and stamp(server_lines[fallbacks[0]]) is not None:
    fallback_during_stream = stamp(server_lines[fallbacks[0]]) < int(taken[-1][3]) / 1e9 - 0.5
# A frozen picture or an ended session: for each frame painted while the receiver was meant to show it, the time until a
# taken picture shows that frame or a later one (numbers are 12 bits, unwrapped); none: the time to the window's end.
frozen_seconds = None
if taken and painted:
    shown, previous, best = [], None, -1
    for _, left, right, time in taken:
        if left != right or int(left) < 0:
            continue
        n = int(left)
        if previous is not None:
            n += 4096 * round((previous - n) / 4096)
        previous = n
        best = max(best, n)
        shown.append((int(time) / 1e9, best))
    start = int(taken[0][3]) / 1e9
    end = min(int(painted[-1][1]) / 1e9, start + seconds - 1.0)
    frozen_seconds, k = 0.0, 0
    for number, time in sorted((int(n), int(t) / 1e9) for n, t in painted):
        if time < start or time > end - FREEZE_LIMIT:
            continue
        while k < len(shown) and shown[k][1] < number:
            k += 1
        frozen_seconds = max(frozen_seconds, (shown[k][0] if k < len(shown) else end) - time)
    frozen_seconds = round(frozen_seconds, 3)
distinct = {left for _, left, right, _ in taken if left == right and int(left) >= 0}
result = {
    'row': row.name,
    'expect': expect,
    'paintedFrames': len(painted),
    'paintedPerSecond': round(len(painted) / paint_span, 1) if paint_span else 0,
    'takenFrames': len(taken),
    'takenPerSecond': round(len(taken) / duration, 1) if duration else 0,
    'eyesMatched': summary.get('eyesMatched', 0),
    'distinctFrameNumbers': len(distinct),
    'latencyMs': {'p50': round(statistics.median(latencies), 1), 'p95': round(sorted(latencies)[int(len(latencies) * .95) - 1], 1),
                  'max': round(max(latencies), 1)} if latencies else None,
    'receiverReplaced': summary.get('framesReplacedBeforeTaken'),
    'krdpLateDropped': late[-1] if late else 0,
    'krdpLateEvents': len(late),
    'headsetCounters': [list(map(int, c)) for c in counters][-1:],
    'liveHevc': 'Headset video: live HEVC Main' in server,
    'h264Fallback': fallback_during_stream,
    'channelRefusedThenData': 'ChannelId 2 not found' in receiver_log,
    'hevcChosen': summary.get('hevcChosen'),
    'receiverHevcFrames': summary.get('headsetFrames', 0),
    'receiverHevcDecodeMs': {'mean': round(summary.get('headsetDecodeMeanMs', 0), 1), 'max': round(summary.get('headsetDecodeMaxMs', 0), 1)},
    'codecFailure': summary.get('codecFailure', ''),
    'backgroundRGB': summary.get('backgroundRGB'),
    'encoders': encoders,
    'encodedPackets': len(packets),
    'encodedMbps': round(sum(packets) * 8 / paint_span / 1e6, 2) if packets and paint_span else None,
    'avc420Failures': len(re.findall(r'avc420_decompress failure', receiver_log)),
    'cpuSeconds': {'krdp': round(cpu.get('server', 0) / ticks, 1), 'kwin': round(cpu.get('kwin', 0) / ticks, 1),
                   'picture': round(cpu.get('picture', 0) / ticks, 1), 'receiver': round(summary.get('cpuSeconds', 0), 1)},
    'stationLoad': {'start': load_start, 'end': load_end},
    'frozenSeconds': frozen_seconds,
}
# Both eyes equal is not enough: blocks read in the wrong place give the background's number in both eyes.
# Every taken picture is a newer painted frame, so its number changes from picture to picture.
enough = (duration > 0 and len(taken) / duration >= minimum and summary.get('eyesMatched', 0) >= 0.95 * len(taken)
          and len(distinct) >= 0.9 * len(taken) and frozen_seconds is not None and frozen_seconds <= FREEZE_LIMIT)
if expect == 'h264-picture':
    passed = enough and not result['liveHevc'] and result['receiverHevcFrames'] == 0
elif expect == 'hevc-picture':
    passed = enough and result['liveHevc'] and not result['h264Fallback'] and result['receiverHevcFrames'] > 0 and not result['codecFailure']
elif expect in ('tracked-pose', 'tracked-menu', 'tracked-message', 'tracked-volume'):
    pose = summary.get('pose') or {}
    result['pose'] = pose
    result['statuses'] = text('pose-statuses.log').splitlines()[-6:]
    result['acquire'] = text('acquire.log').strip()[-300:]
    records = [line.split() for line in text('sdvr-records.log').splitlines()]
    poses = [r for r in records if r and r[0] == '1']
    span = (int(poses[-1][2]) - int(poses[0][2])) / 1e9 if len(poses) > 1 else 0.0
    result['poseSpanSeconds'] = round(span, 1)
    result['posesPerSecond'] = round(len(poses) / span, 1) if span else 0
    # Row 1090: no text over the picture while tracking works, and every other state still said. Each status line is
    # "T ms STATE/REASON text N source S R Hz drawn yes|no"; a line without "drawn" comes from a receiver that drew the
    # band in every state, so it counts as drawn.
    # Continuation 14: a 0/10 while tracking works (the answer to each Recenter) is not said either, as on the Android arm.
    shown_while_active, hidden_otherwise, works = 0, 0, False
    for line in text('pose-statuses.log').splitlines():
        fields = line.split()
        if len(fields) < 3 or '/' not in fields[2]:
            continue
        state, reason = fields[2].split('/')
        drawn = fields[fields.index('drawn') + 1] == 'yes' if 'drawn' in fields else True
        if (state, reason) == ('1', '0'):
            works = True
            shown_while_active += drawn
        elif works and (state, reason) == ('0', '10'):
            shown_while_active += drawn
        else:
            works = False
            hidden_otherwise += not drawn
    result['textWhileTracking'] = shown_while_active
    result['stateNotSaid'] = hidden_otherwise
    # The tracked mode is the desktop with head tracking: the picture must arrive as in a flat row, and the poses too.
    passed = (enough and summary.get('tracked') is True and pose.get('registered', 0) >= 1 and len(poses) >= 200
              and result['posesPerSecond'] >= 20 and pose.get('maxErrorDegrees', 180) <= 0.5 and pose.get('recenterYawDegrees', 180) <= 0.5 and pose.get('unmatched', 1) == 0
              and pose.get('maxOrigin', 0) >= 2 and pose.get('selected') is True
              and result['textWhileTracking'] == 0 and result['stateNotSaid'] == 0)
    if expect != 'tracked-pose':
        # Round 7: iStereoVR's on-screen menu worked on rig-session's fixed script: opened three times, one recenter
        # chosen in it (and KRdp's new origin above), the brightness from 0.5 up three tenths to 0.8 on its page, back with
        # a hold of down, closed with a hold of down and once by itself after 5 s, closed at the end.
        menu = summary.get('menu') or {}
        result['menu'] = menu
        result['layout'] = menu_layout(text('menu.log').splitlines(), menu.get('panel') or [0, 0])
        sets = [round(v, 3) for v in menu.get('brightnessSets', [])]
        # Continuation 12, settled point 6: with the volume buttons the held down on the brightness page clicks twice,
        # then its third step is the hold, which goes back with the bar as before that touch.
        expected_sets = [0.6, 0.7, 0.8, 0.7, 0.6, 0.8] if expect == 'tracked-volume' else [0.6, 0.7, 0.8]
        result['brightnessSetsExpected'] = expected_sets
        passed = (passed and menu.get('opens') == 3 and menu.get('recenters') == 1 and pose.get('recentered') is True
                  and sets == expected_sets and abs(menu.get('brightnessEnd', 0) - 0.8) < 1e-9 and menu.get('backs') == 1
                  and menu.get('closedByHold') == 1 and menu.get('closedByTimeout') == 1 and menu.get('finalPage') == 'closed'
                  # Round 8, R7-1: the screen's 0.5 given back at the session's end.
                  and abs(menu.get('brightnessGivenBack', -1) - 0.5) < 1e-9
                  # Round 8, R7-5 (round 7's "drawn yes|no" compared two words written from one variable and could not
                  # fail): every view shown laid out as the app lays it out; nothing laid out while closed.
                  and result['layout']['shown'] > 0 and result['layout']['wrongCount'] == 0)
        # Every tracked row of round 8 offers the menu keys (the app's tracked mode); KRdp as it is never chooses them.
        offered, chosen = pose.get('menuKeysOffered'), pose.get('menuKeysChosen')
        if expect == 'tracked-message':
            passed = (passed and menu.get('way') == 'message' and offered is True and chosen is True and menu.get('keysChosen') is True
                      and menu.get('keysSent') == 22 and pose.get('menuKeys') == 22)
        elif expect == 'tracked-volume':
            passed = (passed and menu.get('way') == 'volume' and offered is True and chosen is False and pose.get('menuKeys') == 0
                      and menu.get('volumeSteps') == 28 and menu.get('noticesShown') == 3 and menu.get('noticeCleared') is True
                      and menu.get('noticeNames') == ['a hold of volume up not seen', 'volume up not seen', 'a hold of volume up not seen'])
        else:
            passed = passed and menu.get('way', '1') == '1' and chosen is not True
else:
    raise SystemExit(f'unknown expectation {expect}')
result['passed'] = passed
print(json.dumps(result))
sys.exit(0 if passed else 1)
