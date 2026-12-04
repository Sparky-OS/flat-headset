#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Draw the iPhone app icon from the Android launcher drawing, so both phones show one picture.

Usage: make_app_icon.py [--check]
Reads android/src/main/res/drawable/flat_headset_{background,foreground}.xml, writes
ios/Resources/Assets.xcassets/AppIcon.appiconset/icon-1024.png (opaque, 1024 by 1024). Needs rsvg-convert and Pillow.
With --check it fails when the committed picture differs from a fresh drawing.
"""
import io
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from PIL import Image, ImageChops

A = '{http://schemas.android.com/apk/res/android}'
AAPT = '{http://schemas.android.com/aapt}'
ROOT = Path(__file__).resolve().parents[2]
DRAWABLES = ROOT / 'android/src/main/res/drawable'
ICON = ROOT / 'ios/Resources/Assets.xcassets/AppIcon.appiconset/icon-1024.png'
# Android shows the middle 72 of the drawing's 108 units; the iPhone icon shows the same window.
WINDOW = '18 18 72 72'


def colour(value):
    """Android writes #AARRGGBB; SVG wants the colour and its opacity apart."""
    if len(value) == 9:
        return '#' + value[3:], int(value[1:3], 16) / 255
    return value, 1.0


def svg():
    defs, shapes = [], []
    for layer in ('background', 'foreground'):
        for number, path in enumerate(ET.parse(DRAWABLES / f'flat_headset_{layer}.xml').getroot().iter('path')):
            fill, fill_alpha = colour(path.get(A + 'fillColor', 'none'))
            gradient = path.find(f'{AAPT}attr/gradient')
            if gradient is not None:
                name = f'{layer}{number}'
                stops = ''.join(f'<stop offset="{i.get(A + "offset")}" stop-color="{i.get(A + "color")}"/>' for i in gradient.iter('item'))
                defs.append(f'<linearGradient id="{name}" gradientUnits="userSpaceOnUse" x1="{gradient.get(A + "startX")}" '
                            f'y1="{gradient.get(A + "startY")}" x2="{gradient.get(A + "endX")}" y2="{gradient.get(A + "endY")}">{stops}</linearGradient>')
                fill, fill_alpha = f'url(#{name})', 1.0
            fill_alpha *= float(path.get(A + 'fillAlpha', '1'))
            stroke, stroke_alpha = colour(path.get(A + 'strokeColor', 'none'))
            shapes.append(f'<path d="{path.get(A + "pathData")}" fill="{fill}" fill-opacity="{fill_alpha:.4f}" stroke="{stroke}" '
                          f'stroke-opacity="{stroke_alpha:.4f}" stroke-width="{path.get(A + "strokeWidth", "0")}" '
                          f'stroke-linecap="{path.get(A + "strokeLineCap", "butt")}"/>')
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{WINDOW}"><defs>{"".join(defs)}</defs>{"".join(shapes)}</svg>'


def draw():
    png = subprocess.run(['rsvg-convert', '-w', '1024', '-h', '1024'], input=svg().encode(), stdout=subprocess.PIPE, check=True).stdout
    return Image.open(io.BytesIO(png)).convert('RGB')  # An iPhone icon has no transparency.


def main():
    fresh = draw()
    if sys.argv[1:] == ['--check']:
        if not ICON.is_file() or ImageChops.difference(fresh, Image.open(ICON).convert('RGB')).getbbox():
            raise SystemExit('FAIL: the iPhone icon is not the Android drawing; run ios/Tools/make_app_icon.py')
        print('PASS: the iPhone icon is the Android launcher drawing.')
        return
    ICON.parent.mkdir(parents=True, exist_ok=True)
    fresh.save(ICON, optimize=True)
    print('wrote', ICON.relative_to(ROOT))


if __name__ == '__main__':
    main()
