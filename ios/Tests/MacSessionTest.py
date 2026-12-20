#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Account-free analogue of the Mac session's decision branches and command boundary."""
import copy
from datetime import datetime, timedelta, timezone
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch
from contextlib import ExitStack, redirect_stdout
import io

spec = importlib.util.spec_from_file_location('session', Path(__file__).resolve().parents[1] / 'Tools/Mac/session.py')
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

class SessionTests(unittest.TestCase):
    def test_platform_versions(self):
        for mac in ('15.6', '15.7.2', '26.0', '26.2'):
            m.check_versions('Darwin', mac, 'Xcode 26.3')
        for values, message in [
            (('Linux','15.6','26.3'), 'macOS'),
            (('Darwin','14.7','26.3'), 'update to Sequoia'),
            (('Darwin','15.5','26.3'), 'update to Sequoia'),
            (('Darwin','26.6','27.0'), 'too new'),
            (('Darwin','26.2','26.6'), 'verified with Xcode 26.3')]:
            with self.subTest(values=values), self.assertRaisesRegex(m.Stop, message):
                m.check_versions(*values)

    def test_missing_xcode_and_metal(self):
        for missing, sentence in [('xcodebuild','Xcode is unavailable'), ('metal','Metal Toolchain is missing')]:
            def execute(argv, **kwargs):
                cmd = ' '.join(argv)
                if missing in cmd: raise FileNotFoundError(missing)
                data = b'Darwin\n' if argv[0]=='uname' else b'15.7\n' if argv[0]=='sw_vers' else b'Xcode 26.3\n' if argv[0]=='xcodebuild' else b'/Applications/Xcode.app/Contents/Developer\n'
                return subprocess.CompletedProcess(argv, 0, data, b'')
            with self.subTest(missing=missing), patch.object(m.subprocess,'run',side_effect=execute), self.assertRaisesRegex(m.Stop,sentence):
                m.host_check()

    def event(self, uid='fixture-device'):
        return {'Event':'DeviceDetected','Interface':'USB','Device':{'DeviceIdentifier':uid,'ProductVersion':'16.7.12','DeviceClass':'iPhone'}}

    def test_device_selection(self):
        self.assertEqual(m.select_phone([self.event()]), 'fixture-device')
        for events, message in [([], 'No USB phone'), ([dict(self.event(),Interface='WIFI')], 'No USB phone'),
                                ([self.event(),self.event('second')], 'More than one')]:
            with self.assertRaisesRegex(m.Stop,message): m.select_phone(events)
        for field,value in [('ProductVersion','17.0'),('DeviceClass','iPad'),('ProductVersion','')]:
            event=self.event();event['Device'][field]=value
            with self.assertRaises(m.Stop): m.select_phone([event])

    def test_untrusted_phone_and_developer_mode(self):
        for available, mode, okay in [(False,True,False),(True,False,False),(True,True,True)]:
            answers=[json.dumps(self.event()),json.dumps([{'identifier':'fixture-device','available':available}]),json.dumps({'Event':'DeveloperMode','IsEnabled':mode})]
            with patch.object(m,'run',side_effect=answers):
                if okay: self.assertEqual(m.check_phone('fixture-installer'),'fixture-device')
                else:
                    with self.assertRaisesRegex(m.Stop,'Trust|trusted'): m.check_phone('fixture-installer')

    def test_json_stream(self):
        events=[self.event(), {'Event':'DeviceDisconnected'}]
        self.assertEqual(m.json_events('\n'.join(json.dumps(e,indent=2) for e in events)),events)
        with self.assertRaisesRegex(m.Stop,'unreadable'): m.json_events('unexpected text')

    def test_profile_authorization_and_group_order(self):
        now=datetime.now(timezone.utc)
        profile={'TeamIdentifier':['TESTTEAM01'],'ProvisionedDevices':['fixture-device'],
                 'ApplicationIdentifierPrefix':['PREFIX0001'],'ExpirationDate':now+timedelta(days=7),
                 'Entitlements':{'application-identifier':'PREFIX0001.*','keychain-access-groups':['PREFIX0001.*']}}
        ent={'application-identifier':'PREFIX0001.org.sparkyos.flatheadset',
             'keychain-access-groups':['PREFIX0001.org.sparkyos.flatheadset','PREFIX0001.org.sparkyos.kdeconnect']}
        self.assertEqual(m.verify_profile(profile,ent,'org.sparkyos.flatheadset','TESTTEAM01','fixture-device',now),'PREFIX0001.')
        mutations=[('TeamIdentifier',['OTHERTEAM1']),('ProvisionedDevices',[]),('ExpirationDate',now-timedelta(seconds=1)),
                   ('Entitlements',{'application-identifier':'WRONG.*','keychain-access-groups':['PREFIX0001.*']}),
                   ('Entitlements',{'application-identifier':'PREFIX0001.*','keychain-access-groups':['PREFIX0001.org.sparkyos.flatheadset']})]
        for key,value in mutations:
            bad=copy.deepcopy(profile);bad[key]=value
            with self.subTest(key=key), self.assertRaises(m.Stop): m.verify_profile(bad,ent,'org.sparkyos.flatheadset','TESTTEAM01','fixture-device',now)
        for groups in [list(reversed(ent['keychain-access-groups'])),ent['keychain-access-groups'][:1]]:
            with self.assertRaisesRegex(m.Stop,'shared KDE Connect'): m.verify_profile(profile,dict(ent,**{'keychain-access-groups':groups}),'org.sparkyos.flatheadset','TESTTEAM01','fixture-device',now)

    def test_signing_has_no_account_or_password_argument(self):
        flags=m.signing_flags('TESTTEAM01','fixture-device','fixture.entitlements')
        self.assertIn('DEVELOPMENT_TEAM=TESTTEAM01',flags)
        self.assertIn('-allowProvisioningUpdates',flags)
        self.assertFalse(any('authenticationKey' in x or 'password' in x for x in flags))
        with self.assertRaisesRegex(m.Stop,'Team ID'): m.signing_flags('invalid','fixture','fixture')

    def test_command_errors_and_no_stdin(self):
        def failure(argv, **kwargs):
            self.assertEqual(kwargs['stdin'],subprocess.DEVNULL)
            return subprocess.CompletedProcess(argv,1,b'',b'fixture failure')
        with patch.object(m.subprocess,'run',side_effect=failure), self.assertRaisesRegex(m.Stop,'plain sentence'):
            m.run(['false'],failure='plain sentence')

    def test_repository_pin_and_dirty_tree(self):
        sha='a'*40
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);(root/'flat-headset').mkdir()
            with patch.object(m,'run',side_effect=['https://github.com/Sparky-OS/flat-headset.git\n',' M tracked\n']), self.assertRaisesRegex(m.Stop,'local changes'):
                m.fetch_repository(root,'flat-headset',sha)
            with patch.object(m,'run',side_effect=['https://github.com/Sparky-OS/flat-headset.git\n','','','','b'*40]), self.assertRaisesRegex(m.Stop,'reviewed commit'):
                m.fetch_repository(root,'flat-headset',sha)
            with patch.object(m,'run',side_effect=['https://github.com/Sparky-OS/flat-headset.git\n','','','',sha]) as commands:
                m.fetch_repository(root,'flat-headset',sha)
                self.assertIn(['git','-C',root/'flat-headset','fetch','--depth=1','origin',sha],[c.args[0] for c in commands.call_args_list])

    def test_all_profiles_checked_before_any_install(self):
        apps=[('KDE Connect','kdeconnect',Path('/fixture/kde.app')),('Cardboard','cardboard',Path('/fixture/card.app')),('Flat Headset','flatheadset',Path('/fixture/flat.app'))]
        for failed, prefixes in [(True, None),(False,['P1.','P1.','P2.']),(False,['P1.']*3)]:
            with tempfile.TemporaryDirectory() as tmp, ExitStack() as stack:
                stack.enter_context(patch.object(m.sys,'argv',['session.py','--work',tmp,'--team','TESTTEAM01']))
                stack.enter_context(patch.object(m,'host_check'))
                stack.enter_context(patch.object(m,'fetch_repository',return_value=Path('/fixture/source')))
                stack.enter_context(patch.object(m,'build_installer',return_value=Path('/fixture/installer')))
                stack.enter_context(patch.object(m,'check_phone',return_value='fixture-device'))
                stack.enter_context(patch.object(m,'build_apps',return_value=apps))
                verification=stack.enter_context(patch.object(m,'verify_signed',side_effect=m.Stop('refused profile') if failed else prefixes))
                commands=stack.enter_context(patch.object(m,'run',return_value=''))
                if failed or len(set(prefixes)) != 1:
                    with self.assertRaises(m.Stop): m.main()
                    commands.assert_not_called()
                else:
                    m.main()
                    self.assertEqual(verification.call_count,3)
                    self.assertEqual(commands.call_count,3)
                    for call, app in zip(commands.call_args_list,apps):
                        self.assertEqual(call.args[0][-2:],['--bundle',app[2]])
                        self.assertIn('--no-wifi',call.args[0])
                        self.assertNotIn('--uninstall',call.args[0])

    def test_unsigned_path_never_accesses_phone_or_signing(self):
        import plistlib
        with tempfile.TemporaryDirectory() as tmp, ExitStack() as stack:
            root=Path(tmp);app=root/'fixture.app';app.mkdir()
            (app/'Info.plist').write_bytes(plistlib.dumps({'CFBundleExecutable':'fixture'}))
            (app/'fixture').write_bytes(b'authored fixture')
            stack.enter_context(patch.object(m.sys,'argv',['session.py','--work',tmp,'--unsigned']))
            stack.enter_context(patch.object(m,'host_check'))
            stack.enter_context(patch.object(m,'fetch_repository',return_value=root))
            stack.enter_context(patch.object(m,'build_installer',return_value=root/'installer'))
            phone=stack.enter_context(patch.object(m,'check_phone'))
            signing=stack.enter_context(patch.object(m,'verify_signed'))
            stack.enter_context(patch.object(m,'build_apps',return_value=[('Fixture','fixture',app)]))
            def execute(argv, **kwargs):
                if argv[0]=='ditto': Path(argv[-1]).write_bytes(b'authored IPA fixture')
                else: self.assertEqual(argv[:3],['xcrun','otool','-l'])
                return ''
            stack.enter_context(patch.object(m,'run',side_effect=execute))
            m.main()
            phone.assert_not_called();signing.assert_not_called()

    # Copying Flat Headset's log from the phone (row 762i, continuation 10, REVIEW-c9 point 9).
    LOG_LINES=['2026-12-19T21:37:58Z status: the computer is starting the desktop',
               '2026-12-19T21:37:58Z head tracking: SELECT epoch=1 source=15 rate=60 mount=1 capabilities=3 (the computer sends menu keys)',
               '2026-12-19T21:38:41Z volume: step up, 362 ms after the last (to 0.6250, at 176772.818 s)',
               '2026-12-19T21:38:42Z the journal said 21:37:26.237 and 0.05 of 1/20']

    def test_log_phone_takes_a_locked_phone(self):
        locked={'Event':'DeviceDetected','Interface':'USB','Device':{'DeviceIdentifier':'fixture-device'}}
        self.assertEqual(m.log_phone([locked]),'fixture-device')
        for events, message in [([], 'No phone'), ([dict(self.event(),Interface='WIFI')], 'No phone'),
                                ([self.event(),self.event('second')], 'More than one')]:
            with self.subTest(events=len(events)), self.assertRaisesRegex(m.Stop,message): m.log_phone(events)

    def test_mask_keeps_the_log_and_hides_identifiers(self):
        for line in self.LOG_LINES:
            self.assertEqual(m.mask(line),line)
        for secret in ['0123456789abcdef0123456789abcdef01234567','00008030-001A2B3C4D5E802E','12345678-90ab-cdef-1234-567890abcdef',
                       '_12345678_90ab_cdef_1234_567890abcdef_','192.168.1.20','fe80::1c2b:3a4d:5e6f:7a8b','AA:BB:CC:DD:EE:FF','person@example.org']:
            with self.subTest(secret=secret):
                masked=m.mask(f'2026-12-19T21:37:58Z link to {secret} at 21:37:26')
                self.assertNotIn(secret,masked)
                self.assertIn('21:37:26',masked)
        self.assertEqual(m.mask('phone fixture-device here',('fixture-device',)),'phone [the phone] here')

    def fetch(self, tmp, files, fail=False):
        work=Path(tmp)/'logs-fixture';work.mkdir()
        commands=[]
        def execute(argv, **kwargs):
            commands.append([str(x) for x in argv])
            if '--detect' in argv: return json.dumps({'Event':'DeviceDetected','Interface':'USB','Device':{'DeviceIdentifier':'fixture-device'}})
            if fail: raise m.Stop('copy refused')
            target=Path(argv[argv.index('--to')+1])/'Documents';target.mkdir(parents=True)
            for name,text in files.items(): (target/name).write_text(text)
            return ''
        output=io.StringIO()
        with patch.object(m,'run',side_effect=execute), redirect_stdout(output):
            try: kept=m.fetch_logs(Path('/fixture/installer'),work)
            except m.Stop as error: kept=error
        return work,commands,output.getvalue(),kept

    def test_fetch_logs_copies_only_the_two_logs(self):
        log='\n'.join(self.LOG_LINES+['2026-12-19T21:40:00Z linked fixture-device at 192.168.1.20'])+'\n'
        with tempfile.TemporaryDirectory() as tmp:
            work,commands,printed,kept=self.fetch(tmp,{'flat-headset.log':log,'flat-headset.previous.log':'2026-12-19T20:00:00Z older\n','.catch-settings.json':'{}'})
            self.assertEqual([p.name for p in kept],['flat-headset.log','flat-headset.previous.log'])
            self.assertEqual(sorted(p.name for p in (work/'phone-logs').iterdir()),['flat-headset.log','flat-headset.previous.log'])
            self.assertEqual((work/'phone-logs/flat-headset.log').read_text(),log)
            self.assertFalse((work/'phone-documents').exists())
            copy=commands[1]
            for flag in ('--no-wifi','--bundle_id','org.sparkyos.flatheadset','--download=/Documents','--id','fixture-device'):
                self.assertIn(flag,copy)
            for flag in ('--upload','--uninstall','--bundle','--debug','--justlaunch'):
                self.assertNotIn(flag,copy)
            self.assertNotIn('fixture-device',printed)
            self.assertNotIn('192.168.1.20',printed)
            self.assertIn('linked [the phone] at [address]',printed)
            self.assertIn('flat-headset.log: 5 lines',printed)

    def test_fetch_logs_without_previous_or_without_log(self):
        with tempfile.TemporaryDirectory() as tmp:
            work,_,printed,kept=self.fetch(tmp,{'flat-headset.log':self.LOG_LINES[0]+'\n'})
            self.assertEqual([p.name for p in kept],['flat-headset.log'])
            self.assertIn('flat-headset.previous.log: none on the phone',printed)
        for files, fail in [({'.catch-settings.json':'{}'}, False), ({}, True)]:
            with self.subTest(fail=fail), tempfile.TemporaryDirectory() as tmp:
                work,_,_,kept=self.fetch(tmp,files,fail)
                self.assertIsInstance(kept,m.Stop)
                self.assertRegex(str(kept),'copy refused' if fail else 'no log yet')
                self.assertFalse((work/'phone-documents').exists())

    def test_logs_option_builds_and_installs_nothing(self):
        with tempfile.TemporaryDirectory() as tmp, ExitStack() as stack:
            stack.enter_context(patch.object(m.sys,'argv',['session.py','--work',tmp,'--logs']))
            stack.enter_context(patch.object(m,'host_check'))
            installer=stack.enter_context(patch.object(m,'build_installer',return_value=Path('/fixture/installer')))
            logs=stack.enter_context(patch.object(m,'fetch_logs'))
            others=[stack.enter_context(patch.object(m,name)) for name in ('fetch_repository','check_phone','build_apps','verify_signed')]
            m.main()
            installer.assert_called_once();logs.assert_called_once()
            self.assertTrue(logs.call_args.args[1].name.startswith('logs-'))
            for other in others: other.assert_not_called()
        for extra in (['--team','TESTTEAM01'],['--unsigned']):
            with self.subTest(extra=extra), tempfile.TemporaryDirectory() as tmp, ExitStack() as stack:
                stack.enter_context(patch.object(m.sys,'argv',['session.py','--work',tmp,'--logs',*extra]))
                stack.enter_context(patch.object(m,'host_check'))
                with self.assertRaisesRegex(m.Stop,'builds and signs nothing'): m.main()

if __name__ == '__main__':
    print('Authored fixtures only: installation messages below are mocked; no Mac, account or phone is used.', flush=True)
    unittest.main(verbosity=2)
