# SPDX-License-Identifier: GPL-3.0-or-later
"""Negative controls for native localization and artifact metadata gates. No phone or signing."""
import contextlib
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('catalogs', ROOT / 'Tools/check_localizations.py')
catalogs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(catalogs)
# Row 762i, continuation 17, settled point 5: every decision about the computer last linked is ComputersScreen's, which
# last-computer-test runs; Tools/run_glue_test.sh runs Computers.mm itself, where Clang is. This holds the shape: Computers.mm
# reports each event once, from the method where it happens (a refused link from its two refusals: the keychain's and the
# viewer's). Every report that is not so is said, not only the first.
computers=(ROOT/'Sources/Computers.mm').read_text()
methods={}
for part in re.split(r'\n(?=- \()',computers[computers.index('\n@implementation FHComputersController'):]):
    signature=part.split('{',1)[0]
    methods[''.join(re.findall(r'(\w+:)\(',signature)) or re.sub(r'^- \([^)]*\)','',signature).strip()]=part
events={'opened':'viewDidLoad','cameIntoView':'viewDidAppear:','covered':'viewWillDisappear:','left':'leftApp','active':'becameActive','closed':'disconnect',
        'stopped':'leftLinkClosed','disconnected':'disconnectPressed','identityHeld':'readIdentity','noIdentity':'readIdentity','searchFailed':'netServiceBrowser:didNotSearch:',
        'found':'netServiceDidResolveAddress:','lost':'netServiceBrowser:didRemoveService:moreComing:','tapped':'tableView:didSelectRowAtIndexPath:',
        'linkBegan':'link:at:','linkMade':'link:at:','linkRefused':'link:at:','linkFailed':'link:at:','catchPressed':'catchDesktop','sessionChanged':'link:at:','viewerPressed':'viewerPressed','tick':'tickIn:'}
wrong=[]
for event,name in events.items():
    call='_screen->'+event+'(';times=computers.count(call);due=2 if event=='linkRefused' else 1
    if times!=due or call not in methods.get(name,''):
        wrong.append(event);print(f'FAIL: the Computers screen reports "{event}" {due} time(s), from "{name}": {times} times, '+(', '.join(n for n,m in methods.items() if call in m) or 'nowhere'))
public=re.search(r'class ComputersScreen \{\npublic:\n(.*?)\nprivate:',(ROOT/'Sources/LastComputer.hpp').read_text(),re.S)
unlisted=set(re.findall(r'^    (?:void|bool|SessionView) (\w+)\(',public.group(1),re.M))^set(events) if public else {'ComputersScreen'}
if unlisted:wrong.append('events');print('FAIL: the events of ComputersScreen are the ones held here: '+', '.join(sorted(unlisted)))
kept=re.search(r'class LastComputerSettings.*?\n};',computers,re.S).group(0)
assert set(re.findall(r'"(computer[a-z.]*)"',kept))=={'computer.last.id','computer.last.name','computer.name.'},kept
assert not wrong,'reported otherwise: '+', '.join(wrong)
print('PASS: the Computers screen reports each event from the method where it happens, and keeps the last computer\'s identity and each computer\'s name alone')
# Continuation 19: the project links by name; a framework imported and not linked fails only at the build on the Mac.
project=(ROOT/'FlatHeadset.xcodeproj/project.pbxproj').read_text()
linked=[set(re.findall(r'"-framework",(\w+)',flags)) for flags in re.findall(r'OTHER_LDFLAGS = \((.*?),\);',project)]
built=set(re.findall(r'name = (\w+)\.framework',project))
imported=set().union(*(re.findall(r'#import <(\w+)/',p.read_text()) for f in ('Sources','Session','Pairing') for p in (ROOT/f).rglob('*') if p.suffix in ('.mm','.h')))
missing=[sorted(imported-built-flags) for flags in linked if imported-built-flags]
assert len(linked)==2 and not missing,f'imported and not linked: {missing}'
print('PASS: every framework the sources import is linked in both configurations ('+', '.join(sorted(imported))+')')
# Continuation 19: Desktop.mm hands every volume to VolumeKeeper, and each way of leaving gives his own back (what iOS does with it only a phone shows).
desktop=(ROOT/'Sources/Desktop.mm').read_text()
assert set(re.findall(r'_volumeKeys->(\w+)',desktop))<={'paused'},re.findall(r'_volumeKeys->(\w+)',desktop)
for method,call in {'resignedActive':'pause','audioInterrupted:':'pause','appWasLeft':'giveBack','endMenu:':'giveBack','observeVolume:':'start','audioRouteChanged:':'start','observeValueForKeyPath:':'changed','pollMenu':'tick'}.items():
    body=desktop.split('\n- (void)'+method,1)[1].split('\n- (',1)[0]
    assert '_volumeKeeper->'+call+'(' in body,f'{method} does not {call} the volume'
    if method in ('appWasLeft','endMenu:'):assert body.index('giveBack(why)' if method=='endMenu:' else 'giveBack("the app was left")')<body.index('stopObservingVolume')
print('PASS: the desktop screen hands every volume to VolumeKeeper, and gives his own back on each way out')
with tempfile.TemporaryDirectory() as scratch:
    root = Path(scratch)
    shutil.copytree(ROOT / 'Resources', root / 'Resources')
    shutil.copytree(ROOT / 'Sources', root / 'Sources')
    with contextlib.redirect_stdout(io.StringIO()):
        catalogs.check(root)
    missing = root / 'Resources/es.lproj/Localizable.strings'
    missing.write_text(missing.read_text().replace('"renderer_failed" = "Flat Headset no pudo crear la imagen.";\n', ''))
    try:
        catalogs.check(root)
    except ValueError as error:
        assert 'renderer_failed' in str(error)
    else:
        raise AssertionError('Missing Spanish key was accepted')
    print('PASS: removing one Spanish key fails the localization gate')
    # Row 762i, continuation 3: a sentence still in English only is read through FHText, never NSLocalizedString (which
    # would show the key's name in the nine other languages), and is moved to KEYS when its translations come.
    shutil.rmtree(root / 'Resources'); shutil.copytree(ROOT / 'Resources', root / 'Resources')
    page = root / 'Sources/CustomViewerPage.mm'
    page.write_text(page.read_text().replace('FHText(@"custom_save")', 'NSLocalizedString(@"custom_save",nil)'))
    try:
        catalogs.check(root)
    except ValueError as error:
        assert 'custom_save' in str(error) and 'FHText' in str(error)
    else:
        raise AssertionError('An English-only key read with NSLocalizedString was accepted')
    shutil.rmtree(root / 'Sources'); shutil.copytree(ROOT / 'Sources', root / 'Sources')
    german = root / 'Resources/de.lproj/Localizable.strings'
    german.write_text(german.read_text() + '"custom_save" = "Profil speichern";\n')
    try:
        catalogs.check(root)
    except ValueError as error:
        assert 'custom_save' in str(error)
    else:
        raise AssertionError('A translated key still listed as English only was accepted')
    shutil.rmtree(root / 'Resources'); shutil.copytree(ROOT / 'Resources', root / 'Resources')
    print('PASS: an English-only sentence must be read through FHText and leaves the list when it is translated')
    # Row 762i, continuation 12, settled point 10: --android FILE reads the Android arm's own strings and fails on a drift
    # of a shared sentence; without it the check says that it compared nothing with Android. The fixture is the Android
    # arm's file shape (res/values, \' escaped), written here with the shared sentences.
    android = root / 'stereopose_strings.xml'
    def write_android(values):
        lines = ''.join(f'    <string name="{key}">{value}</string>\n' for key, value in values.items())
        android.write_text('<?xml version="1.0" encoding="utf-8"?>\n<resources>\n' + lines
                           + '    <string name="stereopose_other">It\\\'s another, not shared</string>\n</resources>\n')
    write_android(catalogs.SHARED_WITH_ANDROID)
    said = io.StringIO()
    with contextlib.redirect_stdout(said):
        catalogs.check(root, android=android)
    assert 'the 6 sentences shared with the Android arm are the same' in said.getvalue(), said.getvalue()
    said = io.StringIO()
    with contextlib.redirect_stdout(said):
        catalogs.check(root)
    assert 'compared nothing with Android' in said.getvalue(), said.getvalue()
    drifted = dict(catalogs.SHARED_WITH_ANDROID, stereopose_stopped='Head tracking has stopped')
    write_android(drifted)
    try:
        catalogs.check(root, android=android)
    except ValueError as error:
        assert 'stereopose_stopped' in str(error) and 'Head tracking has stopped' in str(error), error
    else:
        raise AssertionError('A shared sentence drifted on the Android arm was accepted')
    # Continuation 14, settled point 7: stereopose_reconnect differs on purpose; it names this phone's own button.
    write_android(dict(catalogs.SHARED_WITH_ANDROID, stereopose_reconnect='Connect again to get head tracking back.'))
    with contextlib.redirect_stdout(io.StringIO()):
        catalogs.check(root, android=android)
    english = root / 'Resources/en.lproj/Localizable.strings'
    english.write_text(english.read_text().replace('press Catch.";', 'connect again.";'))
    try:
        catalogs.check(root)
    except ValueError as error:
        assert 'stereopose_reconnect' in str(error) and 'Catch' in str(error), error
    else:
        raise AssertionError('A reconnect sentence that names no button of this phone was accepted')
    # Continuation 15, settled point 2: and this mode's own entry; a plain start is the Flat Headset mode.
    shutil.rmtree(root / 'Resources'); shutil.copytree(ROOT / 'Resources', root / 'Resources')
    english.write_text(english.read_text().replace('press and hold its icon, choose iStereoVR and press Catch.";', 'open it again and press Catch.";'))
    try:
        catalogs.check(root)
    except ValueError as error:
        assert 'stereopose_reconnect' in str(error) and 'iStereoVR' in str(error), error
    else:
        raise AssertionError('A reconnect sentence that does not name the tracked mode\'s entry was accepted')
    shutil.rmtree(root / 'Resources'); shutil.copytree(ROOT / 'Resources', root / 'Resources')
    print('PASS: the reconnect sentence may differ from the Android arm\'s and must name this phone\'s button and the tracked mode\'s entry')
    missing_key = {key: value for key, value in catalogs.SHARED_WITH_ANDROID.items() if key != 'stereopose_pc_missing'}
    write_android(missing_key)
    try:
        catalogs.check(root, android=android)
    except ValueError as error:
        assert 'stereopose_pc_missing' in str(error), error
    else:
        raise AssertionError('An Android file without a shared key was accepted')
    print('PASS: --android FILE compares the shared sentences with the Android arm and fails on a drift; without it the check says it compared nothing')
    info = {'CFBundleDisplayName': 'Flat Headset', 'CFBundleIdentifier': 'org.sparkyos.flatheadset',
            'CFBundleExecutable': 'FlatHeadset', 'MinimumOSVersion': '16.0', 'UIFileSharingEnabled': True, 'LSSupportsOpeningDocumentsInPlace': True,
            'CFBundleIcons': {'CFBundlePrimaryIcon': {'CFBundleIconFiles': ['AppIcon60x60'], 'CFBundleIconName': 'AppIcon'}},
            'CFBundleURLTypes': [{'CFBundleURLName': 'org.sparkyos.flatheadset', 'CFBundleURLSchemes': ['flatheadset']}],
            'UIApplicationShortcutItems': [{'UIApplicationShortcutItemType': 'org.sparkyos.flatheadset.istereovr',
                                            'UIApplicationShortcutItemTitle': 'iStereoVR', 'UIApplicationShortcutItemIconSymbolName': 'eyeglasses'}]}
    ipa = root / 'FlatHeadset-unsigned.ipa'
    def package(signed=False, icon=True):
        with zipfile.ZipFile(ipa, 'w') as archive:
            archive.writestr('Payload/FlatHeadset.app/Info.plist', plistlib.dumps(info))
            archive.writestr('Payload/FlatHeadset.app/FlatHeadset', b'synthetic metadata fixture, not an executable')
            if icon:
                archive.writestr('Payload/FlatHeadset.app/AppIcon60x60@2x.png', b'synthetic icon fixture')
            if signed:
                archive.writestr('Payload/FlatHeadset.app/embedded.mobileprovision', b'synthetic rejected fixture')
    def manifest():
        return subprocess.run([sys.executable, str(ROOT / 'Tools/package_manifest.py'), str(ipa), '--commit', 'test'], capture_output=True, text=True)
    package()
    assert manifest().returncode == 0
    entry = json.loads((root / 'flat-headset-artifact.json').read_text())['apps'][0]
    assert entry['sha256'] == hashlib.sha256(ipa.read_bytes()).hexdigest()
    assert entry['path'] == ipa.name and entry['role'] == 'flat-headset'
    print('PASS: artifact manifest contains the exact IPA hash and renewal role')
    package(signed=True)
    assert manifest().returncode != 0
    print('PASS: provisioned input is rejected by unsigned-artifact gate')
    package(icon=False)
    assert 'no icon' in manifest().stderr
    del info['CFBundleIcons']
    package()
    assert 'no icon' in manifest().stderr
    info['CFBundleIcons'] = {'CFBundlePrimaryIcon': {'CFBundleIconFiles': ['AppIcon60x60']}}
    print('PASS: an app without an icon, named or present, is rejected')
    for key in ('UIFileSharingEnabled', 'LSSupportsOpeningDocumentsInPlace'):
        info[key] = False
        package()
        assert 'Files app' in manifest().stderr
        del info[key]
        package()
        assert 'Files app' in manifest().stderr
        info[key] = True
    package()
    assert manifest().returncode == 0
    print('PASS: an app whose log folder is not shown in the Files app is rejected')
    shortcuts = info.pop('UIApplicationShortcutItems')
    package()
    assert 'iStereoVR quick action' in manifest().stderr
    info['UIApplicationShortcutItems'] = shortcuts
    schemes = info.pop('CFBundleURLTypes')
    package()
    assert 'link scheme' in manifest().stderr
    info['CFBundleURLTypes'] = schemes
    package()
    assert manifest().returncode == 0
    print('PASS: an app without the iStereoVR quick action or the flatheadset link is rejected')
    info['CFBundleIdentifier'] = 'unexpected.app'
    package()
    assert manifest().returncode != 0
    print('PASS: unexpected bundle ID is rejected')
