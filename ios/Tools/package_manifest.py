#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify an unsigned IPA's metadata and emit the receiver's renewal-manifest entry."""
import argparse
import hashlib
import json
from pathlib import Path
import plistlib
import zipfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('ipa', type=Path)
parser.add_argument('--commit', required=True)
args = parser.parse_args()
def require(condition, message):
    if not condition:
        raise ValueError(message)


with zipfile.ZipFile(args.ipa) as archive:
    info = plistlib.loads(archive.read('Payload/FlatHeadset.app/Info.plist'))
    require(info['CFBundleDisplayName'] == 'Flat Headset', 'Unexpected product name')
    require(info['CFBundleIdentifier'] == 'org.sparkyos.flatheadset', 'Unexpected bundle identifier')
    require(info['MinimumOSVersion'] == '16.0', 'Unexpected deployment target')
    require(info['CFBundleExecutable'] == 'FlatHeadset', 'Unexpected executable')
    require(archive.read('Payload/FlatHeadset.app/FlatHeadset'), 'Missing executable')
    require(not any('/_CodeSignature/' in n or n.endswith('embedded.mobileprovision') for n in archive.namelist()), 'IPA must be unsigned')
    # The home screen shows a blank tile for an app without an icon; Xcode names the icon's files here when the catalogue has one.
    icons = info.get('CFBundleIcons', {}).get('CFBundlePrimaryIcon', {}).get('CFBundleIconFiles', [])
    require(icons and all(any(n.startswith('Payload/FlatHeadset.app/' + icon) and n.endswith('.png') for n in archive.namelist()) for icon in icons), 'The app has no icon')
    # A failure's message points the person to the log in the Files app; without these two keys the folder is not shown there.
    require(info.get('UIFileSharingEnabled') is True and info.get('LSSupportsOpeningDocumentsInPlace') is True, 'The log is not shown in the Files app')
    # iStereoVR, the tracked mode, is reached by its own Home Screen quick action and by flatheadset://vr.
    shortcuts = info.get('UIApplicationShortcutItems', [])
    require(any(item.get('UIApplicationShortcutItemType') == 'org.sparkyos.flatheadset.istereovr' and item.get('UIApplicationShortcutItemTitle') == 'iStereoVR' for item in shortcuts), 'The iStereoVR quick action is missing')
    require(any('flatheadset' in t.get('CFBundleURLSchemes', []) for t in info.get('CFBundleURLTypes', [])), 'The flatheadset link scheme is missing')
with args.ipa.open('rb') as stream:
    digest = hashlib.file_digest(stream, 'sha256').hexdigest()
entry = {'role': 'flat-headset', 'path': args.ipa.name, 'sha256': digest, 'bundle_id': info['CFBundleIdentifier']}
args.ipa.with_name('flat-headset-artifact.json').write_text(json.dumps({'commit': args.commit, 'apps': [entry]}, indent=2) + '\n')
args.ipa.with_name('SHA256SUMS').write_text(f'{digest}  {args.ipa.name}\n')
print('PASS: unsigned Flat Headset IPA metadata; receiver manifest entry written')
