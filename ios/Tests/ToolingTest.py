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
# Every decision about the computer last linked is ComputersScreen's, which
# last-computer-test runs; Tools/run_glue_test.sh runs Computers.mm itself, where Clang is. This holds the shape: Computers.mm
# reports each event once, from the method where it happens (a refused link from its two refusals: the keychain's and the
# viewer's); catchPressed is mainPressed's own, public for last-computer-test. Every report that is not so is said, not only the first.
computers=(ROOT/'Sources/Computers.mm').read_text()
methods={}
for part in re.split(r'\n(?=- \()',computers[computers.index('\n@implementation FHComputersController'):]):
    signature=part.split('{',1)[0]
    methods[''.join(re.findall(r'(\w+:)\(',signature)) or re.sub(r'^- \([^)]*\)','',signature).strip()]=part
events={'opened':'viewDidLoad','cameIntoView':'viewDidAppear:','covered':'viewWillDisappear:','left':'leftApp','active':'becameActive','closed':'disconnect',
        'stopped':'leftLinkClosed','disconnected':'disconnectPressed','identityHeld':'readIdentity','noIdentity':'readIdentity','searchFailed':'netServiceBrowser:didNotSearch:',
        'found':'netServiceDidResolveAddress:','lost':'netServiceBrowser:didRemoveService:moreComing:','tapped':'tableView:didSelectRowAtIndexPath:',
        'linkBegan':'link:at:','linkMade':'link:at:','linkRefused':'link:at:','linkFailed':'link:at:','mainPressed':'footPressed','refreshed':'pulled','sessionChanged':'link:at:','viewerPressed':'tableView:didSelectRowAtIndexPath:','tick':'tickIn:'}
wrong=[]
for event,name in events.items():
    call='_screen->'+event+'(';times=computers.count(call);due=2 if event=='linkRefused' else 1
    if times!=due or call not in methods.get(name,''):
        wrong.append(event);print(f'FAIL: the Computers screen reports "{event}" {due} time(s), from "{name}": {times} times, '+(', '.join(n for n,m in methods.items() if call in m) or 'nowhere'))
public=re.search(r'class ComputersScreen \{\npublic:\n(.*?)\nprivate:',(ROOT/'Sources/LastComputer.hpp').read_text(),re.S)
unlisted=set(re.findall(r'^    (?:void|bool|SessionView) (\w+)\(',public.group(1),re.M))^set(events)^{'catchPressed'} if public else {'ComputersScreen'}
if unlisted:wrong.append('events');print('FAIL: the events of ComputersScreen are the ones held here: '+', '.join(sorted(unlisted)))
kept=re.search(r'class LastComputerSettings.*?\n};',computers,re.S).group(0)
assert set(re.findall(r'"(computer[a-z.]*)"',kept))=={'computer.last.id','computer.last.name','computer.name.'},kept
assert not wrong,'reported otherwise: '+', '.join(wrong)
print('PASS: the Computers screen reports each event from the method where it happens, and keeps the last computer\'s identity and each computer\'s name alone')
# The project links by name; a framework imported and not linked fails only at the build on the Mac.
project=(ROOT/'FlatHeadset.xcodeproj/project.pbxproj').read_text()
linked=[set(re.findall(r'"-framework",(\w+)',flags)) for flags in re.findall(r'OTHER_LDFLAGS = \((.*?),\);',project)]
built=set(re.findall(r'name = (\w+)\.framework',project))
imported=set().union(*(re.findall(r'#import <(\w+)/',p.read_text()) for f in ('Sources','Session','Pairing') for p in (ROOT/f).rglob('*') if p.suffix in ('.mm','.h')))
missing=[sorted(imported-built-flags) for flags in linked if imported-built-flags]
assert len(linked)==2 and not missing,f'imported and not linked: {missing}'
print('PASS: every framework the sources import is linked in both configurations ('+', '.join(sorted(imported))+')')
# Desktop.mm runs in no test on Linux, so these are TEXT ROWS: each reads that a method of it still makes
# its call to the volume, in order. What the call then does is run: volume-watch-test, volume-keeper-test and the volume's glue test.
desktop=re.sub(r'//.*','',(ROOT/'Sources/Desktop.mm').read_text()) # A line put behind // calls nothing.
def body(method):
    parts=desktop.split('\n- (void)'+method);assert len(parts)==2,method;return parts[1].split('\n- (',1)[0]
main=re.sub(r'//.*','',(ROOT/'Sources/Main.mm').read_text())
assert re.search(r'makeKeyAndVisible\];\s*self\.volume = \[\[FHVolumeHome alloc\] initIn:self\.window\];',main) and '@property(nonatomic, strong) FHVolumeHome *volume;' in main,'Main.mm no longer starts the part that gives an output its own volume back on every page'
print('PASS: text row, Main.mm: the volume of every page is watched from the start of the app, in its window, and held')
calls=[('the desktop opens: the volume is read','addBand {',['_volume.visible=_visible;','[_volume opened];']),
       ('the app is left: his own volume back','appWasLeft',['_menu.giveBack("the app was left");','[_volume appLeft];']),
       ("the menu's clock runs the volume's",'pollMenu',['[_volume tick:t];']),
       ('the band is told whether the volume is kept, and where it was raised to','pollMenu',['_bandLabels->setVolumeKept(_volume.kept,_volume.raised);']),
       ('the screen goes or its session ended: his own volume back','endMenu:',['_menu.suspend(osd::Cause::Ended,why);','[_volume closed:why];']),
       ('the screen is the one shown','viewDidAppear:',['_visible=_volume.visible=YES;']),
       ('the screen is no longer the one shown, then its volume is closed','viewWillDisappear:',['_visible=_volume.visible=NO;','[self endMenu:']),
       ('the end screen hears the buttons, after the session closed the volume','ended:',['[self endMenu:','[_volume endScreen];'])]
silent=[]
for what,method,order in calls:
    text=body(method);at=[text.find(c) for c in order]
    if -1 in at or at!=sorted(at):silent.append(what);print(f'FAIL: text row, Desktop.mm {method.strip(chr(32)+chr(123))}: {what}: '+' then '.join(order))
    else:print(f'PASS: text row, Desktop.mm {method.strip(chr(32)+chr(123))}: {what}')
assert not silent,'Desktop.mm no longer calls the volume: '+', '.join(silent)
# The look: every text of it stands at 4.5:1 or more on what is under it, light and dark, from the asset
# catalog itself (UIKit's own grounds: white and F2F2F7, 1C1C1E and black); and every colour, mark and in-viewer pair the sources
# name is there.
def shade(name):
    if re.fullmatch('[0-9A-F]{6}/[0-9A-F]{6}',name):return name.split('/')
    sets=json.loads((ROOT/f'Resources/Assets.xcassets/{name}.colorset/Contents.json').read_text())['colors']
    assert len(sets)==2 and 'appearances' not in sets[0] and sets[1]['appearances'][0]['value']=='dark',name
    return [''.join(s['color']['components'][c][2:] for c in ('red','green','blue')) for s in sets]
def contrast(a,b):
    def light(h):
        v=[int(h[i:i+2],16)/255 for i in (0,2,4)];v=[c/12.92 if c<=0.03928 else ((c+0.055)/1.055)**2.4 for c in v];return 0.2126*v[0]+0.7152*v[1]+0.0722*v[2]
    a,b=sorted((light(a),light(b)),reverse=True);return (a+0.05)/(b+0.05)
cell,ground,white='FFFFFF/1C1C1E','F2F2F7/000000','FFFFFF/FFFFFF'
pairs=[('AccentColor',cell),('AccentColor',ground),('AccentColor','AccentSurface'),('SecondaryText',cell),('SecondaryText',ground),('ErrorText','ErrorSurface'),('WarningText','WarningSurface'),
       ('OnAccent','AccentColor'),(white,'VRHeroTop'),(white,'VRHeroBottom'),('000000/FFFFFF','ErrorSurface'),('SecondaryText','ErrorSurface'),('LinkedMark',cell)]
theme=(ROOT/'Sources/Theme.h').read_text();inside={n:v for n,v in re.findall(r'(\w+)=0x([0-9A-F]{6})',theme)}
pairs+=[(f'{inside[a]}/{inside[a]}',f'{inside[b]}/{inside[b]}') for a,b in (('Text','Card'),('Second','Card'),('Accent','Card'),('OnAccent','Accent'),('Text','Row'),('Error','ErrorCard'),('Text','ErrorCard'),('Warning','WarningCard'),('Text','WarningCard'))]
low=[(a,b,round(contrast(x,y),2)) for a,b in pairs for x,y in zip(shade(a),shade(b)) if contrast(x,y)<4.5]
assert not low,f'under 4.5:1: {low}'
sources=''.join(p.read_text() for p in (ROOT/'Sources').glob('*') if p.suffix in ('.mm','.h'))
for kind,name in {('colorset',n) for n in re.findall(r'FHColor\(@"(\w+)"\)',sources)}|{('imageset',n) for n in re.findall(r'imageNamed:@"(\w+)"',sources)}:
    assert (ROOT/f'Resources/Assets.xcassets/{name}.{kind}/Contents.json').is_file(),f'{name}.{kind} is not in the catalog'
print(f'PASS: {len(pairs)} pairs of text and ground of the look stand at 4.5:1 or more; every colour and mark the sources name is in the catalog')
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
    # A sentence still in English only is read through FHText, never NSLocalizedString (which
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
    # --android FILE reads the Android arm's own strings and fails on a drift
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
    # stereopose_reconnect differs on purpose; it names this phone's own button.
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
    # And this mode's own entry; a plain start is the Flat Headset mode.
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

# renew.sh --fresh-profiles, on a stand-in of Xcode's folder. The stand-in for `security` gives a file's text.
import contextlib
import io
from datetime import datetime, timezone
from unittest.mock import patch
spec = importlib.util.spec_from_file_location('session', ROOT / 'Tools/Mac/session.py')
session = importlib.util.module_from_spec(spec)
spec.loader.exec_module(session)
with tempfile.TemporaryDirectory() as temporary:
    root = Path(temporary)
    cache, work = root / 'Provisioning Profiles', root / 'work'
    cache.mkdir()
    work.mkdir()
    def profile(folder, name, bundle, day):
        text = plistlib.dumps({'ApplicationIdentifierPrefix': ['TESTTEAM01'], 'Entitlements': {'application-identifier': 'TESTTEAM01.' + bundle},
                               'ExpirationDate': datetime(2026, 12, day, 9, 30)})
        (folder / name).write_bytes(text)
        return text
    def security(argv, **kwargs):
        assert argv[:4] == ['security', 'cms', '-D', '-i'], argv
        text = Path(argv[4]).read_text()
        if not text.startswith('<?xml'):
            raise session.Stop('not a profile')
        return text
    ours = {f'{suffix}.mobileprovision': profile(cache, f'{suffix}.mobileprovision', 'org.sparkyos.' + suffix, 24) for suffix in ('kdeconnect', 'cardboard', 'flatheadset')}
    others = {'fourth.mobileprovision': profile(cache, 'fourth.mobileprovision', 'org.example.fourth', 24),
              'near.mobileprovision': profile(cache, 'near.mobileprovision', 'org.sparkyos.flatheadset.other', 24),
              'all.mobileprovision': profile(cache, 'all.mobileprovision', '*', 24)}
    (cache / 'broken.mobileprovision').write_text('no profile')
    held = lambda folder: {p.name: p.read_bytes() for p in folder.iterdir()}
    now, said = datetime(2026, 12, 23, 4, 0, tzinfo=timezone.utc), io.StringIO()
    with patch.object(session, 'run', side_effect=security), contextlib.redirect_stdout(said):
        before = session.move_profiles(cache, work, now)
        first = work / 'profiles-moved-20261223'
        assert held(first) == ours, sorted(held(first))
        assert held(cache) == {**others, 'broken.mobileprovision': b'no profile'}, sorted(held(cache))
        assert 'broken.mobileprovision: not readable' in said.getvalue() and str(first) in said.getvalue()
        assert set(before) == set(session.BUNDLES) and set(before.values()) == {datetime(2026, 12, 24, 9, 30)}
        profile(cache, 'flatheadset.mobileprovision', 'org.sparkyos.flatheadset', 30)
        session.move_profiles(cache, work, now)
        assert held(first) == ours, 'the second run changed the first folder'
        assert list(held(work / 'profiles-moved-20261223-2')) == ['flatheadset.mobileprovision']
        session.move_profiles(cache, work, now)
        assert 'keeps no signing profile of our three apps' in said.getvalue() and len(list(work.iterdir())) == 2
        session.move_profiles(root / 'none', work, now)
        built = []
        for title, suffix, day in (('KDE Connect', 'kdeconnect', 30), ('Cardboard', 'cardboard', 30), ('Flat Headset', 'flatheadset', 24)):
            app = root / suffix
            app.mkdir()
            profile(app, 'embedded.mobileprovision', 'org.sparkyos.' + suffix, day)
            built.append((title, suffix, app))
        session.tell_ends(built, before)
    text = said.getvalue()
    assert text.count('works until 2026-12-30T09:30:00 UTC (before: 2026-12-24T09:30:00 UTC).') == 2, text
    assert text.count('NOT RENEWED') == 1 and 'NOT RENEWED: Flat Headset' in text, text
    print("PASS: --fresh-profiles moves the profiles of our three apps only; a fourth app's, one for every app and an unreadable file stay")
    print('PASS: --fresh-profiles a second time the same day leaves the first folder as it was, and with nothing to move makes none')
    print('PASS: the new end of each app is told beside the old one, and one that did not get a later end is named')
    for words in (['--fresh-profiles'], ['--fresh-profiles', '--unsigned'], ['--fresh-profiles', '--team', 'TESTTEAM01', '--check-host'], ['--fresh-profiles', '--logs']):
        answer = subprocess.run(['bash', str(ROOT / 'Tools/Mac/renew.sh'), '--work', str(work), *words], capture_output=True, text=True)
        assert answer.returncode == 1 and '--fresh-profiles' in answer.stderr, (words, answer.stderr)
    print('PASS: --fresh-profiles without a signed build is refused, through renew.sh itself')
