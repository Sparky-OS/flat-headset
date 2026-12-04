#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Write Tests/head-motion.rec: a synthetic Core Motion stream for a known head path, and what KRdp must output.

No phone recorded it: it is generated, so its "sensor" follows our reading of CMAttitude (device to reference frame,
xArbitraryZVertical, world Z up). Each line: t (s), the attitude quaternion x y z w, gravity in the device frame
(g, as CMDeviceMotion.gravity), and the canonical head orientation x y z w KRdp must give for mounting 1 (look -Z,
up +Y). The head path: still, turn left 30 degrees, back, look up 20 degrees, back, left ear down 10 degrees, back.
The world's X starts at an arbitrary 37 degrees, as xArbitraryZVertical's does; the recenter removes it.
"""
import math
import sys
from pathlib import Path


def mul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def conj(q):
    return (-q[0], -q[1], -q[2], q[3])


def axis(x, y, z, degrees):
    h = math.radians(degrees) / 2
    return (x * math.sin(h), y * math.sin(h), z * math.sin(h), math.cos(h))


def rotate(q, v):
    r = mul(mul(q, (v[0], v[1], v[2], 0.0)), conj(q))
    return r[:3]


def ramp(t, start, length, value):
    if t <= start:
        return 0.0
    if t >= start + length:
        return value
    return value * (1 - math.cos(math.pi * (t - start) / length)) / 2


def head(t):
    yaw = ramp(t, 1.0, 1.0, 30.0) - ramp(t, 2.5, 1.0, 30.0)
    pitch = ramp(t, 4.0, 1.0, 20.0) - ramp(t, 5.5, 1.0, 20.0)
    roll = ramp(t, 7.0, 1.0, 10.0) - ramp(t, 8.5, 1.0, 10.0)
    return mul(mul(axis(0, 1, 0, yaw), axis(1, 0, 0, pitch)), axis(0, 0, 1, roll))


def main(out):
    rate, seconds = 100, 10.0
    world = mul(axis(0, 0, 1, 37.0), axis(1, 0, 0, 90.0))   # arbitrary yaw, then canonical to the Z-up world
    unmount = conj(axis(0, 0, 1, 90.0))                       # KRdp's mounting 1: head = device * Rz(90)
    lines = ['# Synthetic Core Motion stream (make_head_motion.py): t, attitude xyzw, gravity xyz (g), canonical head xyzw for mounting 1']
    for i in range(int(seconds * rate) + 1):
        t = i / rate
        canonical = head(t)
        device = mul(mul(world, canonical), unmount)
        gravity = rotate(conj(device), (0.0, 0.0, -1.0))
        values = (t, *device, *gravity, *canonical)
        lines.append(' '.join(f'{v:.9f}' for v in values))
    Path(out).write_text('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else str(Path(__file__).with_name('head-motion.rec')))
