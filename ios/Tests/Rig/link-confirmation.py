#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# The Android app's rule for the link format a stream comes in, after the computer confirmed the panel descriptor
# (android/.../headset/HeadsetLinkConfirmation.kt and PanelControlServer.kt; row 1034, trap 71), for the rig's receiver.
# The rule is the app's, line for line; android/src/test/resources/headset-link-confirmation-cases.json holds the cases
# both the app's unit tests and --cases here run, so the two stay one rule.
#
# Usage: link-confirmation.py REQUESTED.json CONFIRMED.json
#          prints the format the app's headset view is given on the route through the computer's own discovery
#          (StandaloneHeadsetActivity), or exits 1 when the app refuses the reply ("Host accepted a different panel
#          descriptor", PanelControlServer); CONFIRMED.json may hold null (no descriptor in the connect message)
#        link-confirmation.py --cases CASES.json   runs every case of the shared table, exit 1 on a difference
import json
import sys

NATIVE = 'native'
MARK = 'linkFormatAutomatic'


def same_value(expected, actual):
    # JSON does not keep Integer and Double apart: KRdp writes the scale 1.0 back as 1 (the app's comparison)
    numbers = (int, float)
    if isinstance(expected, numbers) and not isinstance(expected, bool) and isinstance(actual, numbers) and not isinstance(actual, bool):
        return float(expected) == float(actual)
    return type(expected) is type(actual) and expected == actual


def confirmed_format(requested, confirmed):
    """HeadsetLinkConfirmation.format: the confirmed format, or None for another panel."""
    if confirmed is None:
        return None
    guessed = requested.get(MARK) is True
    settled = {'version', 'linkFormat', MARK} if guessed else set()
    for key, expected in requested.items():
        if key in settled:
            continue
        if key not in confirmed or not same_value(expected, confirmed[key]):
            return None
    asked = requested.get('linkFormat', NATIVE)
    if not guessed:
        return asked
    if 'linkFormat' in confirmed:
        return asked if confirmed.get('linkFormat') == asked and confirmed.get('version') == requested.get('version') else None
    if confirmed.get(MARK) is True and confirmed.get('version') == 1:
        return NATIVE
    return None


def shown(requested, confirmed):
    """PanelControlServer's check, then StandaloneHeadsetActivity's extra (HeadsetLinkConfirmation.shown)."""
    found = confirmed_format(requested, confirmed)
    if requested.get('version') == 2 and found is None:
        raise ValueError('Host accepted a different panel descriptor')
    return found if found is not None else requested.get('linkFormat', NATIVE)


def shown_over_kde_connect(confirmed):
    """RemoteDesktopActivity's extra (HeadsetLinkConfirmation.shownOverKdeConnect), after RemoteDesktopPlugin's check."""
    return confirmed.get('linkFormat', NATIVE) if confirmed is not None else NATIVE


def run_cases(path):
    cases = json.load(open(path))['cases']
    failed = 0
    for case in cases:
        requested, confirmed = case['requested'], case['confirmed']
        try:
            got = shown(requested, confirmed)
        except ValueError:
            got = None
        if got != case['shown']:
            failed += 1
            print(f"{case['name']}: shown {got!r}, the table says {case['shown']!r}")
        if 'shownOverKdeConnect' in case:
            accepted = confirmed_format(requested, confirmed) is not None
            over = shown_over_kde_connect(confirmed) if accepted else None
            if over != case['shownOverKdeConnect']:
                failed += 1
                print(f"{case['name']}: over KDE Connect {over!r}, the table says {case['shownOverKdeConnect']!r}")
    print(f'{len(cases)} cases, {failed} differences')
    return 1 if failed else 0


def main(argv):
    if len(argv) == 3 and argv[1] == '--cases':
        return run_cases(argv[2])
    if len(argv) != 3:
        print(__doc__ or 'usage: link-confirmation.py REQUESTED.json CONFIRMED.json', file=sys.stderr)
        return 2
    requested = json.load(open(argv[1]))
    confirmed = json.load(open(argv[2]))
    try:
        print(shown(requested, confirmed))
    except ValueError as refused:
        print(f'the app refuses this reply: {refused}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
