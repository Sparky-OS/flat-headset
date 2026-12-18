# SPDX-License-Identifier: GPL-3.0-or-later
"""Negative controls for native localization and artifact metadata gates. No phone or signing."""
import contextlib
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('catalogs', ROOT / 'Tools/check_localizations.py')
catalogs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(catalogs)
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
