#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the pinned iPhone sources on a Mac; optionally sign and install over USB; or copy Flat Headset's log from the phone.

No credentials are accepted. Add the account in Xcode itself before a signed run.
Logs and provisioning results stay in the private session directory on the Mac.
--logs copies Flat Headset's two log files, and nothing else of the phone, over its cable into a new folder of that directory with
the USB tool a session already built there; it fetches, builds and installs nothing.
"""
import argparse
from datetime import datetime, timezone
import fnmatch
import hashlib
import json
import os
from pathlib import Path
import plistlib
import re
import shlex
import shutil
import subprocess
import sys
import tarfile
import tempfile

LOCK = Path(__file__).with_name('sources.json')

class Stop(Exception):
    pass


def run(argv, *, cwd=None, log=None, quiet=False, failure=None, masked=None):
    """MASKED (the phone's identifier and name): the tool's output is masked before LOG keeps it, and added to LOG."""
    if failure is None:
        failure = f'{Path(str(argv[0])).name} failed; ' + (f'inspect {Path(log).name} and retry.' if log else 'check this tool and the private session directory, then retry.')
    try:
        result = subprocess.run([str(x) for x in argv], cwd=cwd, stdin=subprocess.DEVNULL,
                                stdout=subprocess.DEVNULL if quiet else subprocess.PIPE,
                                stderr=subprocess.DEVNULL if quiet else subprocess.PIPE, timeout=3600)
    except (OSError, subprocess.TimeoutExpired) as error:
        raise Stop(failure) from error
    if log and masked is not None:
        with Path(log).open('a', encoding='utf-8') as kept:
            kept.write(mask((result.stdout or b'').decode('utf-8', errors='replace') + (result.stderr or b'').decode('utf-8', errors='replace'), masked))
    elif log:
        Path(log).write_bytes(result.stdout + result.stderr)
    if result.returncode:
        raise Stop(failure)
    return (result.stdout or b'').decode('utf-8', errors='replace')


def version(text):
    match = re.search(r'\d+(?:\.\d+)*', text)
    if not match:
        raise Stop('The version response was unreadable; check the selected Xcode and macOS.')
    return tuple(int(x) for x in match[0].split('.'))


def check_versions(system, mac, xcode):
    if system != 'Darwin':
        raise Stop('This session needs macOS; run it on the Mac, not the Linux station.')
    m, x = version(mac), version(xcode)
    if x[0] >= 27:
        raise Stop('This Xcode is too new for the iOS 16 phone; select Xcode 26.3.')
    if x != (26, 3):
        raise Stop('This recipe is verified with Xcode 26.3; select that version before continuing.')
    if not ((m[0] == 15 and m >= (15, 6)) or m[0] == 26):
        raise Stop('This macOS cannot run the verified Xcode 26.3; update to Sequoia 15.6 or Tahoe 26.')


def host_check():
    system = run(['uname', '-s']).strip()
    if system != 'Darwin':
        check_versions(system, '0', '0')
    mac = run(['sw_vers', '-productVersion'])
    xcode = run(['xcodebuild', '-version'], failure='Xcode is unavailable; install Xcode 26.3, open it once and select its Command Line Tools in Settings > Locations.')
    check_versions(system, mac, xcode.splitlines()[0])
    selected = run(['xcode-select', '-p']).strip()
    metal = run(['xcrun', '--sdk', 'iphoneos', 'metal', '--version'], failure='The Metal Toolchain is missing; in Xcode Settings > Components install Metal Toolchain, or run xcodebuild -downloadComponent MetalToolchain on this Mac, then retry.')
    print('macOS:', mac.strip(), '|', xcode.replace('\n', ' ').strip())
    print('Host processor:', run(['uname', '-m']).strip())
    print('xcode-select:', selected)
    print('Effective DEVELOPER_DIR:', os.environ.get('DEVELOPER_DIR', selected))
    print('Metal:', metal.splitlines()[0])
    print(run(['df', '-h', '.']).strip())
    for name in ('git', 'curl', 'cmake', 'ninja', 'pkg-config', 'perl', 'make'):
        if not shutil.which(name):
            raise Stop(f'{name} is missing; install the build prerequisites listed on the session page, then retry.')
    if sys.version_info < (3, 12):
        raise Stop('Python 3.12 or newer is required; select that Python on this Mac and retry.')
    print('PASS: Mac, Xcode 26.3, Metal and build tools are ready.')


def fetch_repository(root, name, revision):
    if not re.fullmatch('[a-f0-9]{40}', revision):
        raise Stop('A source pin is invalid; restore the reviewed sources.json.')
    destination = root / name
    url = 'https://github.com/Sparky-OS/' + name + '.git'
    if not destination.exists():
        run(['git', 'init', destination])
        run(['git', '-C', destination, 'remote', 'add', 'origin', url])
    if run(['git', '-C', destination, 'remote', 'get-url', 'origin']).strip() != url:
        raise Stop(f'{name} has a different source remote; use a new empty session directory.')
    if run(['git', '-C', destination, 'status', '--porcelain']).strip():
        raise Stop(f'{name} has local changes; keep that work and use a new session directory.')
    run(['git', '-C', destination, 'fetch', '--depth=1', 'origin', revision],
        failure=f'Could not fetch the pinned {name} commit; check the connection and that the reviewed commit has been pushed.')
    run(['git', '-C', destination, 'checkout', '--detach', revision])
    if run(['git', '-C', destination, 'rev-parse', 'HEAD']).strip() != revision:
        raise Stop(f'{name} is not at the reviewed commit; stop and restore the source pin.')
    print(f'PASS: {name} at {revision}')
    return destination


def build_installer(lock, work):
    """Only source is fetched. Apple's MobileDevice framework is linked on the Mac."""
    item = lock['ios-deploy']
    archive = work / 'ios-deploy.tar.gz'
    run(['curl', '--fail', '--location', '--retry', '3', '--proto', '=https', item['url'], '--output', archive],
        failure='Could not download the pinned USB installer source; check the connection and retry.')
    if hashlib.file_digest(archive.open('rb'), 'sha256').hexdigest() != item['sha256']:
        raise Stop('The USB installer source hash differs; stop and have the source pin reviewed.')
    with tarfile.open(archive) as package:
        package.extractall(work / 'installer-source', filter='data')
    source = work / 'installer-source' / ('ios-deploy-' + item['commit'])
    # The upstream Xcode target copies MobileDevice.framework into its source tree.
    # Compile its one source directly and link the installed framework in place.
    frameworks = [Path('/Library/Apple/System/Library/PrivateFrameworks'),
                  Path('/System/Library/PrivateFrameworks')]
    framework = next((p for p in frameworks if (p / 'MobileDevice.framework').is_dir()), None)
    if framework is None:
        raise Stop('Apple MobileDevice.framework is missing; finish the Xcode/iOS components installation on the Mac.')
    (source / 'src/ios-deploy/lldb.py.h').write_text(json.dumps((source / 'src/scripts/lldb.py').read_text()) + '\n')
    binary = work / 'ios-deploy'
    run(['xcrun', '--sdk', 'macosx', 'clang', '-std=gnu99', '-fno-objc-arc', '-fblocks', '-O2',
         '-DNDEBUG=1', '-DIOS_DEPLOY_FEATURE_DEVELOPER_MODE=1',
         '-isysroot', run(['xcrun', '--sdk', 'macosx', '--show-sdk-path']).strip(),
         '-mmacosx-version-min=15.6', '-F' + str(framework), '-Wl,-rpath,' + str(framework),
         '-framework', 'Foundation', '-framework', 'CoreFoundation', '-framework', 'MobileDevice',
         source / 'src/ios-deploy/ios-deploy.m', '-o', binary],
        log=work / 'installer-build.log', failure='The USB installer did not build; inspect installer-build.log before connecting a phone.')
    run([binary, '--version'], failure='The built USB installer could not run; inspect installer-build.log.')
    if b'--check-developer-mode' not in binary.read_bytes():
        raise Stop('The USB installer lacks its Developer Mode check; inspect its build definition before continuing.')
    return binary


def json_events(text):
    decoder = json.JSONDecoder()
    values = []
    text = text.strip()
    while text:
        try:
            value, end = decoder.raw_decode(text)
        except ValueError as error:
            raise Stop('The USB installer returned unreadable device data; check its version before retrying.') from error
        values.append(value)
        text = text[end:].lstrip()
    return values


def select_phone(events):
    devices = {e['Device']['DeviceIdentifier']: e['Device'] for e in events
               if e.get('Event') == 'DeviceDetected' and e.get('Interface') == 'USB'
               and e.get('Device', {}).get('DeviceIdentifier')}
    if not devices:
        raise Stop('No USB phone was found; connect and unlock the intended phone and accept Trust on its screen.')
    if len(devices) != 1:
        raise Stop('More than one USB device is connected; leave only the intended phone connected and retry.')
    uid, device = next(iter(devices.items()))
    if not device.get('ProductVersion') or not device.get('DeviceClass'):
        raise Stop('The phone information is unavailable; unlock it, accept Trust and check it in Xcode Devices and Simulators.')
    if device['DeviceClass'] != 'iPhone' or version(device['ProductVersion'])[0] != 16:
        raise Stop('This session is prepared for an iPhone on iOS 16; have the other device route reviewed before installing.')
    return uid


def check_phone(installer):
    events = json_events(run([installer, '--detect', '--no-wifi', '--json', '--timeout', '5'],
        failure='USB discovery failed; connect and unlock the phone, accept Trust and retry.'))
    uid = select_phone(events)
    available = json.loads(run(['xcrun', 'xcdevice', 'list', '--timeout', '10'],
        failure='Xcode could not inspect the phone; open Devices and Simulators on the Mac and settle its reported error.'))
    matches = [d for d in available if d.get('identifier') == uid and not d.get('simulator')]
    if len(matches) != 1 or not matches[0].get('available') or matches[0].get('error'):
        raise Stop('The phone is unavailable or not trusted in Xcode; unlock it, accept Trust and finish preparation in Devices and Simulators.')
    events = json_events(run([installer, '--id', uid, '--no-wifi', '--json', '--timeout', '10', '--check-developer-mode'],
        failure='The phone could not authorize development; accept Trust, enable Developer Mode and check it in Xcode.'))
    states = [e for e in events if e.get('Event') == 'DeveloperMode']
    if len(states) != 1 or states[0].get('Code', 0) or states[0].get('IsEnabled') is not True:
        raise Stop('The phone is not ready for development; accept Trust and enable Developer Mode on its screen, then retry.')
    print('PASS: one USB iPhone on iOS 16 reports Developer Mode enabled.')
    return uid


LOG_APP = 'org.sparkyos.flatheadset'
LOG_FILES = ('flat-headset.log', 'flat-headset.previous.log')
LOG_TAIL = 20
# What --logs prints, and the tool's output it keeps (phone-logs-copy.log), is masked: the phone's identifier and name,
# addresses, hardware identifiers, mail addresses. The two copied logs are kept as the phone wrote them, in the private
# session directory.
MASKS = [
    (re.compile(r'[\w.+-]+@[\w-]+(?:\.[\w-]+)+'), '[address]'),
    (re.compile(r'\b[0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12}\b'), '[identifier]'),
    (re.compile(r'\b[0-9A-Fa-f]{8}-[0-9A-Fa-f]{16}\b'), '[identifier]'),
    (re.compile(r'(?<![\w-])_?[0-9A-Fa-f]{8}_[0-9A-Fa-f]{4}_[0-9A-Fa-f]{4}_[0-9A-Fa-f]{4}_[0-9A-Fa-f]{12}_?(?![\w-])'), '[identifier]'),
    (re.compile(r'\b[0-9A-Fa-f]{24,}\b'), '[identifier]'),
    (re.compile(r'\b[0-9A-Fa-f]{2}(?::[0-9A-Fa-f]{2}){5,}\b'), '[identifier]'),
    (re.compile(r'\b(?:\d{1,3}\.){3}\d{1,3}\b'), '[address]'),
    (re.compile(r'(?<![\w:])(?:[0-9A-Fa-f]{0,4}:){3,7}[0-9A-Fa-f]{0,4}(?:%[\w.]+)?(?![\w:])'), '[address]'),  # three colons or more: never a clock time
    # IPv6's short forms with "::" and fewer colons (fe80::1, ::1, ::), a zone too: a clock time has no "::".
    (re.compile(r'(?<![\w:])(?:[0-9A-Fa-f]{1,4}(?::[0-9A-Fa-f]{1,4})*)?::(?:[0-9A-Fa-f]{1,4}(?::[0-9A-Fa-f]{1,4})*)?(?:%[\w.]+)?(?![\w:])'), '[address]'),
]


def mask(text, known=()):
    for value in sorted({v for v in known if v}, key=len, reverse=True):
        text = text.replace(value, '[the phone]')
    for pattern, word in MASKS:
        text = pattern.sub(word, text)
    return text


def log_phone(events):
    """The one USB phone to read. No version or Developer Mode check: copying the app's files works while
    the phone is locked or in a headset session, when those checks fail (skill 3d-to-vr, iPhone arm, trap 13)."""
    ids = {e['Device']['DeviceIdentifier'] for e in events
           if e.get('Event') == 'DeviceDetected' and e.get('Interface') == 'USB'
           and e.get('Device', {}).get('DeviceIdentifier')}
    if not ids:
        raise Stop('No phone was found on the cable; connect the phone by its cable, accept Trust on its screen if it asks, and retry.')
    if len(ids) != 1:
        raise Stop('More than one device is on a cable; leave only the phone with Flat Headset connected and retry.')
    return next(iter(ids))


def phone_name(events, uid):
    """The name the phone was given (ios-deploy's DeviceName), masked like its identifier."""
    for e in events:
        device = e.get('Device', {})
        if device.get('DeviceIdentifier') == uid and device.get('DeviceName'):
            return device['DeviceName']
    return ''


def built_tool(root):
    """The USB tool a session already built in ROOT (build_installer, in each session- folder): the newest that runs and
    carries its Developer Mode check. A copy fetches and compiles nothing (row 762i, round 11, settled point 6)."""
    tools = [p for p in root.glob('session-*/ios-deploy') if p.is_file() and os.access(p, os.X_OK)]
    for tool in sorted(tools, key=lambda p: p.stat().st_mtime, reverse=True):
        if b'--check-developer-mode' not in tool.read_bytes():
            continue
        try:
            run([tool, '--version'], quiet=True)
        except Stop:
            continue
        return tool
    raise Stop(f'The USB tool that a session builds is not in {root}; run the session once with this same --work '
               '(an --unsigned run is enough: it builds the tool and installs nothing), then retry the copy.')


def fetch_logs(installer, work):
    events = json_events(run([installer, '--detect', '--no-wifi', '--json', '--timeout', '5'],
        failure='Looking for the phone on the cable failed; connect it by its cable, accept Trust on its screen if it asks, and retry.'))
    uid = log_phone(events)
    known = (uid, phone_name(events, uid))
    staging = work / 'phone-logs-staging'
    staging.mkdir()
    try:
        folder = work / 'phone-logs'
        folder.mkdir()
        kept = []
        for name in LOG_FILES:
            # The pinned ios-deploy fetches the one file a path names and nothing beside it (ios-deploy.m at its pin:
            # read_dir calls copy_file_callback once for a path that is not a folder, and copies nothing for a path the
            # phone does not have), to the same path under --to.
            run([installer, '--id', uid, '--no-wifi', '--bundle_id', LOG_APP, f'--download=/Documents/{name}', '--to', staging],
                log=work / 'phone-logs-copy.log', masked=known,
                failure="Flat Headset's log could not be copied from the phone; check that Flat Headset is installed and the phone is on its cable, then retry.")
            arrived = sorted(str(p.relative_to(staging)) for p in staging.rglob('*') if p.is_file())
            if any(a not in [f'Documents/{n}' for n in LOG_FILES] for a in arrived):
                raise Stop('The copy from the phone brought more than its log; nothing is kept. Inspect phone-logs-copy.log before retrying.')
            found = staging / 'Documents' / name
            if found.is_file():
                shutil.copy2(found, folder / name)
                kept.append(folder / name)
    finally:
        shutil.rmtree(staging, ignore_errors=True)
    if not kept or kept[0].name != LOG_FILES[0]:
        raise Stop('Flat Headset on the phone has no log yet; open Flat Headset once on the phone, then retry.')
    print("Flat Headset's log, copied from the phone (the phone's identifier is not shown):", folder)
    if len(kept) == 1:
        print(f'{LOG_FILES[1]}: none on the phone (it is made only when the log grows past its size).')
    for path in kept:
        lines = path.read_text(encoding='utf-8', errors='replace').splitlines()
        first = lines[0].split(' ', 1)[0] if lines else '-'
        last = lines[-1].split(' ', 1)[0] if lines else '-'
        print(f'{path.name}: {len(lines)} lines, {path.stat().st_size} bytes, from {first} to {last}')
    lines = kept[0].read_text(encoding='utf-8', errors='replace').splitlines()
    print(f'The last {min(LOG_TAIL, len(lines))} lines of {LOG_FILES[0]}, with addresses and identifiers masked:')
    for line in lines[-LOG_TAIL:]:
        print(mask(line, known))
    return kept


def signing_flags(team, uid, entitlements):
    if not re.fullmatch('[A-Z0-9]{10}', team):
        raise Stop('The Personal Team ID is missing or invalid; copy its ten-character ID from Xcode, not an account name.')
    return ['-destination', f'platform=iOS,id={uid}', '-allowProvisioningUpdates',
            '-allowProvisioningDeviceRegistration', 'CODE_SIGN_STYLE=Automatic',
            'CODE_SIGNING_ALLOWED=YES', 'CODE_SIGNING_REQUIRED=YES',
            'CODE_SIGN_IDENTITY=Apple Development', f'DEVELOPMENT_TEAM={team}',
            f'CODE_SIGN_ENTITLEMENTS={entitlements}']


def verify_profile(profile, entitlements, bundle, team, uid, now):
    if team not in profile.get('TeamIdentifier', []) or uid not in profile.get('ProvisionedDevices', []):
        raise Stop('The signing profile does not authorize this team and phone; repair automatic signing in Xcode.')
    expiry = profile.get('ExpirationDate')
    if not expiry or expiry.replace(tzinfo=timezone.utc) <= now:
        raise Stop('The signing profile has expired; let Xcode renew it before installing.')
    prefixes = profile.get('ApplicationIdentifierPrefix', [])
    if len(prefixes) != 1:
        raise Stop('The profile has no unique application prefix; inspect automatic signing in Xcode.')
    prefix = prefixes[0] + '.'
    allowed = profile.get('Entitlements', {})
    if entitlements.get('application-identifier') != prefix + bundle or not fnmatch.fnmatchcase(prefix + bundle, allowed.get('application-identifier', '')):
        raise Stop('The signed application identifier does not match its profile; inspect the Xcode signing settings.')
    groups = entitlements.get('keychain-access-groups', [])
    needed = [prefix + bundle]
    if bundle.endswith('.flatheadset'):
        needed.append(prefix + 'org.sparkyos.kdeconnect')
    if bundle.endswith('.cardboard'):
        needed = groups  # Cardboard needs no shared keychain entitlement.
    if groups != needed or any(not any(fnmatch.fnmatchcase(g, p) for p in allowed.get('keychain-access-groups', [])) for g in groups):
        raise Stop('This profile does not permit the shared KDE Connect pairing groups; stop before installing and have the team capabilities reviewed.')
    return prefix


# Where Xcode 26.3 keeps the profiles automatic signing fetched. While one there is still valid, a build signs with it and its end.
PROFILES = Path('~/Library/Developer/Xcode/UserData/Provisioning Profiles')
BUNDLES = ('org.sparkyos.kdeconnect', 'org.sparkyos.cardboard', 'org.sparkyos.flatheadset')


def profile_at(path):
    return plistlib.loads(run(['security', 'cms', '-D', '-i', path], failure=f'{Path(path).name} could not be read as a signing profile.').encode())


def profile_bundle(profile):
    """The one app a profile is for, or '' (a profile for many apps names a pattern, and is nobody's)."""
    named = profile.get('Entitlements', {}).get('application-identifier', '')
    return next((named[len(p) + 1:] for p in profile.get('ApplicationIdentifierPrefix', []) if named.startswith(p + '.')), '')


MOVED = []  # The folder the profiles were moved to and the one they came from, until apps signed with new ones are verified.


def put_back(folder, cache):
    """One command for the Mac's shell; a profile Xcode fetched since under the same name stays."""
    return f'mv -n {shlex.quote(str(folder))}/*.mobileprovision {shlex.quote(str(cache))}/'


def move_profiles(cache, root, now):
    """Moves the cached profiles of our three apps, and no other, into a new dated folder of ROOT, so that Xcode fetches new
    ones. Nothing is deleted. Returns the end each app's newest moved profile had."""
    ends, ours = {}, []
    for path in sorted(cache.glob('*.mobileprovision')) if cache.is_dir() else []:
        try:
            profile = profile_at(path)
        except (Stop, ValueError):
            print(f'{path.name}: not readable as a signing profile; left where it is.')
            continue
        bundle, end = profile_bundle(profile), profile.get('ExpirationDate')
        if bundle in BUNDLES:
            ours.append((path, bundle, end))
            if end and (bundle not in ends or end > ends[bundle]):
                ends[bundle] = end
    if not ours:
        print('Xcode keeps no signing profile of our three apps; the build fetches new ones.')
        return ends
    base, number = f'profiles-moved-{now:%Y%m%d}', 1
    while True:
        folder = root / (base if number == 1 else f'{base}-{number}')
        try:
            folder.mkdir()
            break
        except FileExistsError:
            number += 1
    MOVED.append((folder, cache))
    for path, bundle, end in ours:
        shutil.move(path, folder / path.name)
        print(f'{bundle}: profile until {end.isoformat() if end else "an unknown time"} UTC moved.')
    print('The moved profiles are kept in', folder)
    return ends


def tell_ends(built, before):
    """The end of each app's profile as signed now, beside the end it had."""
    for title, suffix, app in built:
        bundle = 'org.sparkyos.' + suffix
        end, old = profile_at(app / 'embedded.mobileprovision')['ExpirationDate'], before.get(bundle)
        print(f'{title}: works until {end.isoformat()} UTC' + (f' (before: {old.isoformat()} UTC).' if old else '.'))
        if old and end <= old:
            print(f'NOT RENEWED: {title} was signed with a profile that ends no later than the one moved away; check automatic signing in Xcode.')


def verify_signed(app, bundle, team, uid):
    profile = profile_at(app / 'embedded.mobileprovision')
    entitlements = plistlib.loads(run(['codesign', '-d', '--entitlements', ':-', app]).encode())
    run(['codesign', '--verify', '--strict', app], failure='The signed app failed signature verification; inspect its signing log before installing.')
    prefix = verify_profile(profile, entitlements, bundle, team, uid, datetime.now(timezone.utc))
    print(f'PASS: {bundle} profile expires {profile["ExpirationDate"].isoformat()} UTC.')
    return prefix


def build_apps(repos, work, team=None, uid=None):
    flat, kde, card = (repos[n] for n in ('flat-headset', 'kdeconnect-ios', 'cardboard'))
    core = work / 'core'
    run([sys.executable, flat / 'ios/Tools/fetch_core_sources.py', work / 'core-sources'], log=work / 'core-fetch.log')
    run(['bash', flat / 'ios/Tools/build_core.sh', 'ios', work / 'core-sources', core], log=work / 'core-build.log',
        failure='The iPhone core build failed; inspect core-build.log and keep the selected Xcode 26.3.')
    run([sys.executable, kde / 'Sparky/fetch_openssl.py', work / 'kde-sources'])
    run(['bash', kde / 'Sparky/build_openssl.sh', 'ios', work / 'kde-sources/openssl', work / 'kde-openssl'], log=work / 'kde-openssl.log')
    apps = [
        ('KDE Connect', kde / 'KDE Connect.xcodeproj', 'KDE Connect', 'kdeconnect',
         kde / 'Sparky/Sideload.entitlements', [f'KDE_OPENSSL_PREFIX={work / "kde-openssl/install"}',
         '-clonedSourcePackagesDirPath', str(work / 'packages'), '-onlyUsePackageVersionsFromResolvedFile']),
        ('Cardboard', card / 'profile-ios/CardboardProfile.xcodeproj', 'CardboardProfile', 'cardboard', '', []),
        ('Flat Headset', flat / 'ios/FlatHeadset.xcodeproj', 'FlatHeadset', 'flatheadset',
         flat / 'ios/FlatHeadset.entitlements', [f'FH_CORE_PREFIX={core / "install"}']),
    ]
    built = []
    for title, project, scheme, suffix, entitlements, extras in apps:
        folder = work / suffix
        flags = signing_flags(team, uid, entitlements) if team else [
            '-destination', 'generic/platform=iOS', 'CODE_SIGNING_ALLOWED=NO',
            'CODE_SIGNING_REQUIRED=NO', 'CODE_SIGN_IDENTITY=', 'DEVELOPMENT_TEAM=']
        run(['xcodebuild', '-project', project, '-scheme', scheme, '-configuration', 'Release',
             '-sdk', 'iphoneos', '-derivedDataPath', folder, '-jobs', '4',
             f'PRODUCT_BUNDLE_IDENTIFIER=org.sparkyos.{suffix}', 'IPHONEOS_DEPLOYMENT_TARGET=16.0',
             *flags, *extras, 'build'], log=None if team else work / f'{suffix}-build.log', quiet=bool(team),
            failure=f'{title} did not build. ' + ('Check automatic signing in Xcode and let the person unlock/authorize the login keychain at the Mac; then retry. Signing output is not recorded.' if team else f'Inspect {suffix}-build.log and retry.'))
        app = folder / 'Build/Products/Release-iphoneos' / (scheme + '.app')
        if not app.is_dir():
            raise Stop(f'{title} app was not produced; inspect {suffix}-build.log.')
        if any(p.suffix in ('.dylib', '.framework', '.appex') for p in app.rglob('*')):
            raise Stop(f'{title} contains unexpected embedded code; inspect the build before packaging or installing.')
        plist = plistlib.loads((app / 'Info.plist').read_bytes())
        if plist['CFBundleIdentifier'] != 'org.sparkyos.' + suffix:
            raise Stop(f'{title} has an unexpected bundle identifier; stop before installing.')
        run(['xcrun', 'lipo', app / plist['CFBundleExecutable'], '-verify_arch', 'arm64'])
        built.append((title, suffix, app))
        print(f'PASS: {title} built for arm64 iPhone.')
    return built


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--unsigned', action='store_true', help='build only, no account, signing or device access')
    parser.add_argument('--team', help='non-secret ten-character Personal Team ID from Xcode')
    parser.add_argument('--fresh-profiles', action='store_true', help="with --team: move Xcode's cached signing profiles of our three apps into a dated folder of --work first, so the build gets new ones")
    parser.add_argument('--check-host', action='store_true')
    parser.add_argument('--logs', action='store_true', help="copy Flat Headset's two log files from the phone over its cable, with the USB tool a session built in --work; nothing is fetched, built or installed")
    args = parser.parse_args()
    os.umask(0o077)
    if args.logs:
        # Only what a copy needs (round 11, settled point 6): the tool a session built here, the phone on its cable and room
        # for two logs; no Xcode or build check, no download, no compiler.
        if args.unsigned or args.team or args.fresh_profiles:
            raise Stop('Copying the log builds and signs nothing; remove --unsigned, --team and --fresh-profiles.')
        root = args.work.expanduser().resolve()
        if not root.is_dir():
            raise Stop(f'{root} is not a session directory; pass the --work the session used.')
        installer = built_tool(root)
        # Each log is at most SessionLog::open's limit, 256 KiB, and one line (Session/SessionLog.hpp).
        if shutil.disk_usage(root).free < 4 * 1024**2:
            raise Stop('Less than 4 MiB is free for the copy; free space on the Mac before retrying.')
        work = Path(tempfile.mkdtemp(prefix='logs-', dir=root))
        fetch_logs(installer, work)
        return
    if args.fresh_profiles and (args.check_host or not args.team):
        raise Stop('New signing profiles come only with a signed build; pass --team with --fresh-profiles.')
    host_check()
    if args.check_host:
        return
    if not args.unsigned and not args.team:
        raise Stop('No Personal Team ID was supplied; add the account in Xcode yourself, then pass only its team ID with --team.')
    if args.unsigned and args.team:
        raise Stop('An unsigned proof must not select a team; remove --team.')
    if args.team:
        signing_flags(args.team, 'validation-only', '')
    root = args.work.expanduser().resolve()
    root.mkdir(parents=True, exist_ok=True)
    if shutil.disk_usage(root).free < 10 * 1024**3:
        raise Stop('Less than 10 GiB is free for this build; free space on the Mac before retrying.')
    lock = json.loads(LOCK.read_text())
    repos = {name: fetch_repository(root / 'sources', name, pin) for name, pin in lock['repositories'].items()}
    work = Path(tempfile.mkdtemp(prefix='session-', dir=root))
    print('Private build logs:', work)
    installer = build_installer(lock, work)
    uid = None if args.unsigned else check_phone(installer)
    before = move_profiles(PROFILES.expanduser(), root, datetime.now(timezone.utc)) if args.fresh_profiles else {}
    built = build_apps(repos, work, args.team, uid)
    if args.unsigned:
        for title, suffix, app in built:
            output = run(['xcrun', 'otool', '-l', app / plistlib.loads((app / 'Info.plist').read_bytes())['CFBundleExecutable']])
            if 'LC_CODE_SIGNATURE' in output or (app / 'embedded.mobileprovision').exists():
                raise Stop(f'{title} unexpectedly contains signing material; inspect the unsigned build settings.')
            payload = work / f'{suffix}-ipa/Payload'
            payload.mkdir(parents=True)
            shutil.copytree(app, payload / app.name)
            ipa = work / f'{suffix}-unsigned.ipa'
            run(['ditto', '-c', '-k', '--sequesterRsrc', '--keepParent', payload, ipa])
            digest = hashlib.file_digest(ipa.open('rb'), 'sha256').hexdigest()
            ipa.with_suffix('.sha256').write_text(f'{digest}  {ipa.name}\n')
            print(f'{title}: unsigned build verified; nothing installed.')
        return
    # Validate all three before the first install, including the receiver's shared group.
    prefixes = [verify_signed(app, 'org.sparkyos.' + suffix, args.team, uid) for _, suffix, app in built]
    if len(set(prefixes)) != 1:
        raise Stop('The three profiles use different application prefixes; stop and review the signing team.')
    MOVED.clear()
    if args.fresh_profiles:
        tell_ends(built, before)
    for title, suffix, app in built:
        run([installer, '--id', uid, '--no-wifi', '--timeout', '30', '--bundle', app],
            log=work / f'{suffix}-install.log', failure=f'{title} was not installed; inspect {suffix}-install.log and check USB trust. Keep the apps installed and retry; do not uninstall them.')
        print(f'{title}: installed; open it on the phone to check its first screen.')


def session():
    """main(), told in plain sentences; the exit status. Whatever ended a build after its profiles were moved, the last lines say
    how to have them back."""
    MOVED.clear()
    try:
        main()
        return 0
    except Stop as error:
        print('STOP:', error, file=sys.stderr)
        return 1
    except (OSError, ValueError, KeyError, tarfile.TarError):
        print('STOP: A session file or tool response could not be read or written; check directory permissions, the reviewed source manifest and the private build logs before retrying.', file=sys.stderr)
        return 1
    finally:
        for folder, cache in MOVED:
            print(f'\nThe new build did not finish. The signing profiles moved for it are in {folder}. Nothing is deleted, and the apps on the phone work as before.\n'
                  f'To put the profiles back, run:\n{put_back(folder, cache)}', file=sys.stderr)


if __name__ == '__main__':
    sys.exit(session())
