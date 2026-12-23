#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check every native catalog key and product name; print the per-key coverage table."""
import argparse
import json
from pathlib import Path
import plistlib
import re
import sys
import xml.etree.ElementTree as ElementTree

ROOT = Path(__file__).resolve().parents[1]
LANGUAGES = ('en', 'pl', 'pt-BR', 'fr', 'de', 'es', 'ja', 'ko', 'zh-Hans', 'zh-Hant')
KEYS = {'Localizable.strings': {'pair_in_kdeconnect','viewer_scanned_confirm','viewer_title','viewer_none','viewer_fitted','viewer_qr','viewer_v_one','viewer_import','viewer_use','viewer_qr_hint','viewer_fit_note','viewer_invalid','viewer_disconnect','hardware_decode_failed','continue_software','decoder_go_back','software_decoding','waiting_picture', 'picture_timeout', 'computers', 'disconnect', 'disconnected', 'catch_desktop','stop_session','session_untrusted','session_unavailable','session_idle','session_waiting','session_permission','session_starting','session_connecting','session_connected','session_refused','session_invalid','session_certificate','session_failed','session_failed_unreachable','session_failed_security','session_failed_timeout','session_failed_size','session_failed_closed','session_log_note','session_timeout','session_stopped', 'choose_computer', 'connecting', 'renderer_failed', 'render_failed', 'finding_computers',  'metal_unavailable', 'headset_hevc', 'headset_hevc_failed', 'headset_use_h264', 'headset_hevc_no_offer',
        'codec_automatic', 'codec_automatic_no_offer', 'codec_automatic_declined', 'catch_settings_invalid',
        'stereopose_pending', 'stereopose_active', 'stereopose_paused', 'stereopose_unavailable', 'stereopose_stopped',
        'stereopose_no_sensor', 'stereopose_version', 'stereopose_denied', 'stereopose_timing',
        'stereopose_invalid', 'stereopose_recenter', 'stereopose_disconnected',
        'stereopose_pc_missing', 'stereopose_source_game', 'stereopose_source_compass'},
        'InfoPlist.strings': {'CFBundleDisplayName', 'CFBundleName', 'NSLocalNetworkUsageDescription'}}
# Row 762i, continuation 3: sentences added in English only. The translation lane adds them to the other nine catalogs
# and moves each key from here to KEYS. The app reads them through FHText (Sources/Text.h), which shows the English
# sentence until the person's catalog has the key, never the key's name.
ENGLISH_ONLY = {'osd_volume_raised_band', 'osd_volume_not_kept_moved', 'pairing_required', 'mode_flat_line', 'mode_vr_line', 'setup_heading', 'codec_title', 'viewers_built_in', 'viewers_saved', 'codec_next', 'test_pattern', 'link_no_answer', 'link_other_identity', 'link_pairing_changed', 'link_unreadable', 'link_several_identities', 'link_keychain', 'link_not_completed', 'link_ended', 'search_failed', 'search_refused', 'last_computer_looking', 'last_computer_not_found', 'osd_bar_up_not_seen', 'osd_bar_down_not_seen', 'osd_make_room', 'osd_volume_not_kept', 'osd_volume_kept_band', 'stereopose_update', 'custom_curve', 'custom_curve_beyond_inward', 'custom_curve_beyond_outward', 'custom_curve_end_inward', 'custom_curve_end_outward', 'custom_curve_inward', 'custom_curve_outward', 'custom_default_name', 'custom_file_unreadable', 'custom_full', 'custom_leave', 'custom_leave_question', 'custom_missing', 'custom_name', 'custom_name_invalid', 'custom_name_note', 'custom_other_orientation', 'custom_other_panel', 'custom_other_phone', 'custom_place_button', 'custom_place_help', 'custom_profile_number', 'custom_profile_skipped', 'custom_profile_unusable', 'custom_profiles_skipped_more', 'custom_reason_beyond', 'custom_reason_curve', 'custom_reason_entries', 'custom_reason_entry_deep', 'custom_reason_entry_json', 'custom_reason_entry_large', 'custom_reason_file_folder', 'custom_reason_file_json', 'custom_reason_file_json_at', 'custom_reason_file_large', 'custom_reason_file_newer', 'custom_reason_file_profiles', 'custom_reason_file_text', 'custom_reason_file_unopened', 'custom_reason_name', 'custom_reason_orientation', 'custom_reason_panel', 'custom_reason_phone', 'custom_reason_phone_long', 'custom_reason_room', 'custom_reason_save_large', 'custom_reason_twice', 'custom_reason_write', 'custom_replace', 'custom_replace_action', 'custom_reset_note', 'custom_save', 'custom_save_failed', 'custom_save_no_folder', 'custom_save_refused', 'custom_scene_button', 'custom_scene_help', 'custom_stay', 'osd_bar_hold_not_seen', 'osd_brightness', 'osd_brightness_level', 'osd_down_hold_not_seen', 'osd_down_not_seen', 'osd_recenter', 'osd_up_hold_not_seen', 'osd_up_not_seen', 'osd_volume_band', 'osd_volume_unreadable', 'end_press_volume', 'session_asking', 'session_no_answer', 'stereopose_no_fresh_pose', 'stereopose_no_fresh_pose_off', 'stereopose_reconnect', 'viewer_custom', 'viewer_fit_align', 'viewer_fit_note_own'}
# Row 762i, continuation 11, settled point 3: what the computer reports is said in one wording on both phones. These
# are the Android arm's English sentences under the same keys (its stereopose_strings.xml, build 13526), word for word.
# Continuation 12, settled point 10: with --android FILE (that file), each is also read from the Android arm itself and a
# drift fails; without it the check says that it compared nothing with Android. stereopose_reconnect has the same key there
# and differs on purpose (continuation 14, settled point 7): it names the acts and the button of the phone it is on, which
# here is Catch ("catch_desktop"), so the check holds it to that name instead.
SHARED_WITH_ANDROID = {'stereopose_no_fresh_pose': 'The PC gets no fresh head pose',
                       'stereopose_no_fresh_pose_off': 'The PC gets no fresh head pose; its head tracking is off',
                       'stereopose_unavailable': 'Head tracking unavailable', 'stereopose_stopped': 'Head tracking stopped',
                       'stereopose_disconnected': 'PC disconnected', 'stereopose_pc_missing': 'PC pose receiver unavailable'}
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


def android_strings(path):
    """The Android arm's English values by key (res/values/*.xml), unescaped as Android resources are (\\' and \\")."""
    try:
        tree = ElementTree.parse(path)
    except ElementTree.ParseError as error:
        raise ValueError(f'{path}: not a readable Android strings file ({error})') from error
    values = {}
    for item in tree.getroot().iter('string'):
        text = ''.join(item.itertext())
        values[item.get('name')] = re.sub(r"\\(['\"\\])", r'\1', text)
    return values


def compare_android(english, path):
    """Continuation 12, settled point 10: each shared sentence, read from the Android arm's own file, equals the iPhone's."""
    android = android_strings(path)
    for key in sorted(SHARED_WITH_ANDROID):
        if key not in android:
            raise ValueError(f'{path}: the Android arm has no {key}; the shared sentence {english.get(key)!r} cannot be compared')
        if android[key] != english.get(key):
            raise ValueError(f'{key}: the iPhone says {english.get(key)!r}, the Android arm ({Path(path).name}) says {android[key]!r}')
    return len(SHARED_WITH_ANDROID)


def check(root=ROOT, android=None):
    english = read_catalog(root / 'Resources' / 'en.lproj' / 'Localizable.strings')
    for key, sentence in SHARED_WITH_ANDROID.items():
        if english.get(key) != sentence:
            raise ValueError(f'en/Localizable.strings: {key} is {english.get(key)!r}; the Android arm says {sentence!r}')
    if english.get('catch_desktop', '?') not in english.get('stereopose_reconnect', ''):
        raise ValueError(f'en/Localizable.strings: stereopose_reconnect does not name the button that starts a session, {english.get("catch_desktop")!r}')
    # Continuation 15, settled point 2: it also names this mode's own entry (Info.plist's Home Screen quick action), because the
    # app opened by its icon alone starts in the Flat Headset mode when iOS ended it meanwhile.
    for action in plistlib.loads((ROOT / 'Info.plist').read_bytes())['UIApplicationShortcutItems']:
        if action['UIApplicationShortcutItemTitle'] not in english.get('stereopose_reconnect', ''):
            raise ValueError(f'en/Localizable.strings: stereopose_reconnect does not name the entry of the tracked mode, {action["UIApplicationShortcutItemTitle"]!r}')
    compared = compare_android(english, android) if android else 0
    for filename, required in KEYS.items():
        for language in LANGUAGES:
            path = root / 'Resources' / f'{language}.lproj' / filename
            values = read_catalog(path)
            if filename == 'Localizable.strings':
                for key, value in values.items():
                    if key in english and SPECIFIER.findall(value) != SPECIFIER.findall(english[key]):
                        raise ValueError(f'{language}/{filename}: {key} has format {SPECIFIER.findall(value)}, English has {SPECIFIER.findall(english[key])}')
            expected = required | ENGLISH_ONLY if filename == 'Localizable.strings' and language == 'en' else required
            if values.keys() != expected:
                raise ValueError(f'{language}/{filename}: missing {expected - values.keys()}, extra {values.keys() - expected}')
            if filename == 'InfoPlist.strings' and {values[k] for k in ('CFBundleDisplayName', 'CFBundleName')} != {'Flat Headset'}:
                raise ValueError(f'{language}: product name must remain Flat Headset')
    source = '\n'.join(p.read_text() for p in (root / 'Sources').glob('*.mm'))
    used = set(re.findall(r'(?:failWithKey:|NSLocalizedString\()@"([a-z0-9_]+)"', source))
    english_first = set(re.findall(r'FHText\(@"([a-z0-9_]+)"\)', source))
    if used | english_first != KEYS['Localizable.strings'] | ENGLISH_ONLY:
        raise ValueError(f'Native source/catalog key mismatch: {(used | english_first) ^ (KEYS["Localizable.strings"] | ENGLISH_ONLY)}')
    if used & ENGLISH_ONLY:
        raise ValueError(f'Read with NSLocalizedString while only English has them (use FHText): {sorted(used & ENGLISH_ONLY)}')
    print('| Key | ' + ' | '.join(LANGUAGES) + ' |')
    print('| --- | ' + ' | '.join('---' for _ in LANGUAGES) + ' |')
    for filename, keys in KEYS.items():
        for key in sorted(keys):
            print('| ' + filename + ': ' + key + ' | ' + ' | '.join('yes' for _ in LANGUAGES) + ' |')
    print(f'WAITING: {len(ENGLISH_ONLY)} keys in English only, for the translation lane: {", ".join(sorted(ENGLISH_ONLY))}')
    print(f'PASS: all {sum(map(len, KEYS.values()))} keys in all 10 native catalogs; {len(ENGLISH_ONLY)} in English only, read through FHText')
    if compared:
        print(f'PASS: the {compared} sentences shared with the Android arm are the same in {android}')
    else:
        print(f'NOTE: compared nothing with Android: the {len(SHARED_WITH_ANDROID)} shared sentences were checked against this file\'s own list only; '
              'give --android FILE (the Android arm\'s res/values/stereopose_strings.xml) to compare them')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--android', metavar='FILE', help="the Android arm's res/values/stereopose_strings.xml, to compare the shared sentences")
    arguments = parser.parse_args()
    try:
        check(android=arguments.android)
    except (OSError, ValueError) as error:
        print(f'FAIL: {error}', file=sys.stderr)
        sys.exit(1)
