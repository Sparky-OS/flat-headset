#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check every native catalog key and product name; print the per-key coverage table."""
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
LANGUAGES = ('en', 'pl', 'pt-BR', 'fr', 'de', 'es', 'ja', 'ko', 'zh-Hans', 'zh-Hant')
KEYS = {'Localizable.strings': {'pair_in_kdeconnect','viewer_scanned_confirm','viewer_title','viewer_none','viewer_fitted','viewer_qr','viewer_v_one','viewer_import','viewer_use','viewer_qr_hint','viewer_fit_note','viewer_invalid','viewer_disconnect','hardware_decode_failed','continue_software','decoder_go_back','software_decoding','waiting_picture', 'picture_timeout', 'computers', 'disconnect', 'disconnected', 'catch_desktop','stop_session','session_untrusted','session_unavailable','session_idle','session_waiting','session_permission','session_starting','session_connecting','session_connected','session_refused','session_invalid','session_certificate','session_failed','session_failed_unreachable','session_failed_security','session_failed_timeout','session_failed_size','session_failed_closed','session_log_note','session_timeout','session_stopped', 'choose_computer', 'connecting', 'renderer_failed', 'render_failed', 'finding_computers', 'pairing_failed', 'metal_unavailable', 'headset_hevc', 'headset_hevc_failed', 'headset_use_h264', 'headset_hevc_no_offer',
        'codec_automatic', 'codec_automatic_no_offer', 'codec_automatic_declined', 'catch_settings_invalid',
        'stereopose_pending', 'stereopose_active', 'stereopose_paused', 'stereopose_unavailable', 'stereopose_stopped',
        'stereopose_no_sensor', 'stereopose_version', 'stereopose_denied', 'stereopose_timing', 'stereopose_stale',
        'stereopose_lost', 'stereopose_invalid', 'stereopose_recenter', 'stereopose_disconnected',
        'stereopose_recenter_action', 'stereopose_pc_missing', 'stereopose_source_game', 'stereopose_source_compass'},
        'InfoPlist.strings': {'CFBundleDisplayName', 'CFBundleName', 'NSLocalNetworkUsageDescription'}}
# A value's format specifiers (%@, %d) must be the English value's, in the same order, or the app prints garbage.
SPECIFIER = re.compile(r'%(?:\d+\$)?[@dsuxf]')
PAIR = re.compile(r'\s*("(?:[^"\\]|\\.)*")\s*=\s*("(?:[^"\\]|\\.)*")\s*;')


def read_catalog(path):
    text = path.read_text(encoding='utf-8')
    result = {}
    pos = 0
    while text[pos:].strip():
        match = PAIR.match(text, pos)
        if not match:
            raise ValueError(f'{path}: invalid .strings syntax at offset {pos}')
        key, value = (json.loads(token) for token in match.groups())
        if key in result or not value.strip():
            raise ValueError(f'{path}: duplicate key or empty value: {key}')
        result[key] = value
        pos = match.end()
    return result


def check(root=ROOT):
    english = read_catalog(root / 'Resources' / 'en.lproj' / 'Localizable.strings')
    for filename, required in KEYS.items():
        for language in LANGUAGES:
            path = root / 'Resources' / f'{language}.lproj' / filename
            values = read_catalog(path)
            if filename == 'Localizable.strings':
                for key, value in values.items():
                    if key in english and SPECIFIER.findall(value) != SPECIFIER.findall(english[key]):
                        raise ValueError(f'{language}/{filename}: {key} has format {SPECIFIER.findall(value)}, English has {SPECIFIER.findall(english[key])}')
            if values.keys() != required:
                raise ValueError(f'{language}/{filename}: missing {required - values.keys()}, extra {values.keys() - required}')
            if filename == 'InfoPlist.strings' and {values[k] for k in ('CFBundleDisplayName', 'CFBundleName')} != {'Flat Headset'}:
                raise ValueError(f'{language}: product name must remain Flat Headset')
    source = '\n'.join(p.read_text() for p in (root / 'Sources').glob('*.mm'))
    used = set(re.findall(r'(?:failWithKey:|NSLocalizedString\()@"([a-z0-9_]+)"', source))
    if used != KEYS['Localizable.strings']:
        raise ValueError(f'Native source/catalog key mismatch: {used}')
    print('| Key | ' + ' | '.join(LANGUAGES) + ' |')
    print('| --- | ' + ' | '.join('---' for _ in LANGUAGES) + ' |')
    for filename, keys in KEYS.items():
        for key in sorted(keys):
            print('| ' + filename + ': ' + key + ' | ' + ' | '.join('yes' for _ in LANGUAGES) + ' |')
    print(f'PASS: all {sum(map(len, KEYS.values()))} keys in all 10 native catalogs')


if __name__ == '__main__':
    try:
        check()
    except (OSError, ValueError) as error:
        print(f'FAIL: {error}', file=sys.stderr)
        sys.exit(1)
