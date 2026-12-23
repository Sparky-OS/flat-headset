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
import os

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

    def test_fresh_profiles_move_after_the_phone_check_and_before_the_build(self):
        apps=[('Flat Headset','flatheadset',Path('/fixture/flat.app'))]
        for fresh in (False,True):
            with self.subTest(fresh=fresh), tempfile.TemporaryDirectory() as tmp, ExitStack() as stack:
                order=[]
                def step(name,value=None): return lambda *a, **k: (order.append(name),value)[1]
                stack.enter_context(patch.object(m.sys,'argv',['session.py','--work',tmp,'--team','TESTTEAM01']+['--fresh-profiles']*fresh))
                stack.enter_context(patch.object(m,'host_check'))
                stack.enter_context(patch.object(m,'fetch_repository',return_value=Path('/fixture/source')))
                stack.enter_context(patch.object(m,'build_installer',return_value=Path('/fixture/installer')))
                for name,value in [('check_phone','fixture-device'),('move_profiles',{}),('build_apps',apps),('verify_signed','P1.'),('tell_ends',None),('run','')]:
                    stack.enter_context(patch.object(m,name,side_effect=step(name,value)))
                m.main()
                self.assertEqual(order,['check_phone','move_profiles','build_apps','verify_signed','tell_ends','run'] if fresh else ['check_phone','build_apps','verify_signed','run'])

    def test_a_build_that_fails_says_how_to_put_the_moved_profiles_back(self):
        import datetime, plistlib
        def profile(path):
            return plistlib.loads(Path(path).read_bytes())
        apps=[('Flat Headset','flatheadset',Path('/fixture/flat.app'))]
        # How it ends: the build stops, a tool cannot be started, a person stops it, the new profile is refused; then the good end.
        for at, error in [('build_apps',m.Stop('The core did not build.')),('build_apps',FileNotFoundError('xcodebuild')),('build_apps',KeyboardInterrupt()),('verify_signed',m.Stop('refused profile')),(None,None)]:
            with self.subTest(at=at,error=error), tempfile.TemporaryDirectory(prefix='fh mac ') as tmp, ExitStack() as stack:
                cache=Path(tmp)/'Xcode/UserData/Provisioning Profiles';cache.mkdir(parents=True);work=Path(tmp)/'work'
                end=datetime.datetime(2026,12,30,12)
                for n, bundle in enumerate(m.BUNDLES+('org.example.other',)):
                    (cache/f'{n}.mobileprovision').write_bytes(plistlib.dumps({'ExpirationDate':end,'ApplicationIdentifierPrefix':['P1'],'Entitlements':{'application-identifier':'P1.'+bundle}}))
                stack.enter_context(patch.object(m.sys,'argv',['session.py','--work',str(work),'--team','TESTTEAM01','--fresh-profiles']))
                stack.enter_context(patch.object(m,'PROFILES',cache));stack.enter_context(patch.object(m,'profile_at',side_effect=profile))
                for name,value in [('host_check',None),('fetch_repository',Path('/fixture/source')),('build_installer',Path('/fixture/installer')),('check_phone','fixture-device'),('build_apps',apps),('verify_signed','P1.'),('tell_ends',None),('run','')]:
                    stack.enter_context(patch.object(m,name,side_effect=error) if name==at else patch.object(m,name,return_value=value))
                heard=stack.enter_context(patch.object(m.sys,'stderr',new=io.StringIO()));stack.enter_context(patch.object(m.sys,'stdout',new=heard))
                if isinstance(error,KeyboardInterrupt):
                    with self.assertRaises(KeyboardInterrupt): m.session()
                else: self.assertEqual(m.session(),1 if error else 0)
                lines=heard.getvalue().rstrip().split('\n')
                self.assertEqual([p.name for p in sorted(cache.iterdir())],['3.mobileprovision'])
                if not error:
                    self.assertNotIn('put the profiles back',heard.getvalue());continue
                self.assertIn('The new build did not finish.',lines[-3]);self.assertEqual(lines[-2],'To put the profiles back, run:')
                (moved,)=(work.glob('profiles-moved-*'));self.assertIn(str(moved),lines[-3])
                # The line as it stands, in a shell: all four are where Xcode looks for them again, and one fetched meanwhile stays.
                (cache/'1.mobileprovision').write_bytes(b'fetched since')
                subprocess.run(['sh','-c',lines[-1]]) # Its status for a file it leaves alone is the shell tool's own; what it did is read below.
                self.assertEqual([p.name for p in sorted(cache.iterdir())],['0.mobileprovision','1.mobileprovision','2.mobileprovision','3.mobileprovision'])
                self.assertEqual((cache/'1.mobileprovision').read_bytes(),b'fetched since')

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
                       '_12345678_90ab_cdef_1234_567890abcdef_','192.168.1.20','fe80::1c2b:3a4d:5e6f:7a8b','AA:BB:CC:DD:EE:FF','person@example.org',
                       'fe80::1','::1','fe80::1%en0','2001:db8::7']:
            with self.subTest(secret=secret):
                masked=m.mask(f'2026-12-19T21:37:58Z link to {secret} at 21:37:26')
                self.assertNotIn(secret,masked)
                self.assertIn('21:37:26',masked)
        self.assertEqual(m.mask('phone fixture-device here',('fixture-device',)),'phone [the phone] here')
        self.assertEqual(m.mask(f"'{self.NAME}' on the cable",('fixture-device',self.NAME)),"'[the phone]' on the cable")
        for kept in ('flatheadset::osd::Menu at 21:38:28','osd::Menu::tick','std::string'):
            self.assertEqual(m.mask(kept),kept,'code names and clock times are not addresses')

    NAME="Daniel's iPhone fixture"

    def fetch(self, tmp, files, fail=False, extra=None):
        """The real run() over a mocked process that does what the pinned ios-deploy does (ios-deploy.m at ed7de779, read in
        row 762i's continuation 12): download_tree makes the path's folder under --to (mkdirp of its parent) and read_dir
        copies the one file the path names, printing its path; for a path the phone lacks, AFCFileInfoOpen fails, read_dir
        returns, nothing is copied and nothing printed, and handle_device ends with exit(0). It also prints a line with the
        phone's identifier, name and an address."""
        work=Path(tmp)/'logs-fixture';work.mkdir()
        commands=[]
        def execute(argv, **kwargs):
            argv=[str(x) for x in argv];commands.append(argv)
            if '--detect' in argv:
                return subprocess.CompletedProcess(argv,0,json.dumps({'Event':'DeviceDetected','Interface':'USB','Device':{'DeviceIdentifier':'fixture-device','DeviceName':self.NAME}}).encode(),b'')
            said=f"[....] Using fixture-device (iPhone 8 Plus) a.k.a. '{self.NAME}', link fe80::1%en5 and ::1\n".encode()
            if fail: return subprocess.CompletedProcess(argv,1,said,b'copy refused')
            path=next(a for a in argv if a.startswith('--download='))[len('--download='):]
            target=Path(argv[argv.index('--to')+1])
            name=path.rsplit('/',1)[-1]
            (target/'Documents').mkdir(parents=True,exist_ok=True) # mkdirp([targetPath stringByDeletingLastPathComponent])
            if name in files:
                (target/'Documents'/name).write_text(files[name]);said+=f'{path}\n'.encode()
            if extra: (target/'Documents').mkdir(parents=True,exist_ok=True);(target/'Documents'/extra).write_text('{}')
            return subprocess.CompletedProcess(argv,0,said,b'')
        output=io.StringIO()
        with patch.object(m.subprocess,'run',side_effect=execute), redirect_stdout(output):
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
            self.assertFalse((work/'phone-logs-staging').exists())
            copies=commands[1:]
            self.assertEqual([c[c.index('--bundle_id')+1:] for c in copies],
                             [['org.sparkyos.flatheadset','--download=/Documents/flat-headset.log','--to',str(work/'phone-logs-staging')],
                              ['org.sparkyos.flatheadset','--download=/Documents/flat-headset.previous.log','--to',str(work/'phone-logs-staging')]],
                             'one fetch per log file, by its own path; never the Documents folder')
            for copy in copies:
                for flag in ('--no-wifi','--id','fixture-device'): self.assertIn(flag,copy)
                for flag in ('--upload','--uninstall','--bundle','--debug','--justlaunch','--download=/Documents'): self.assertNotIn(flag,copy)
            self.assertNotIn('fixture-device',printed)
            self.assertNotIn('192.168.1.20',printed)
            self.assertIn('linked [the phone] at [address]',printed)
            self.assertIn('flat-headset.log: 5 lines',printed)
            raw=(work/'phone-logs-copy.log').read_text()
            for secret in ('fixture-device',self.NAME,'fe80::1','::1'):
                self.assertNotIn(secret,raw,'the tool\'s output kept on the Mac is masked')
            self.assertIn("a.k.a. '[the phone]'",raw)
            self.assertIn('/Documents/flat-headset.previous.log',raw)

    def test_fetch_logs_without_previous_or_without_log(self):
        with tempfile.TemporaryDirectory() as tmp:
            work,_,printed,kept=self.fetch(tmp,{'flat-headset.log':self.LOG_LINES[0]+'\n'})
            self.assertEqual([p.name for p in kept],['flat-headset.log'])
            self.assertIn('flat-headset.previous.log: none on the phone',printed)
        for files, fail in [({'.catch-settings.json':'{}'}, False), ({}, True)]:
            with self.subTest(fail=fail), tempfile.TemporaryDirectory() as tmp:
                work,_,_,kept=self.fetch(tmp,files,fail)
                self.assertIsInstance(kept,m.Stop)
                self.assertRegex(str(kept),'could not be copied' if fail else 'no log yet')
                self.assertFalse((work/'phone-logs-staging').exists())
                self.assertNotIn('fixture-device',(work/'phone-logs-copy.log').read_text())

    def test_fetch_logs_said_when_the_phone_has_no_previous_log(self):
        """Continuation 12, settled point 7: the pinned tool exits 0 and copies nothing for a path the phone lacks; the copy
        goes on with the log it has, says the previous log is not on the phone, and keeps no empty folder."""
        with tempfile.TemporaryDirectory() as tmp:
            work,commands,printed,kept=self.fetch(tmp,{'flat-headset.log':'\n'.join(self.LOG_LINES)+'\n'})
            self.assertNotIsInstance(kept,m.Stop,'a missing previous log is said, not failed')
            self.assertEqual([p.name for p in kept],['flat-headset.log'])
            self.assertEqual(len(commands),3,'the previous log was asked for by its own path')
            self.assertIn('flat-headset.previous.log: none on the phone',printed)
            self.assertEqual(sorted(p.name for p in (work/'phone-logs').iterdir()),['flat-headset.log'])
            self.assertFalse((work/'phone-logs-staging').exists())

    def test_readme_says_the_copy_was_never_run_on_a_mac(self):
        """Continuation 12, settled point 7: the README claims no run it has not had."""
        text=(Path(__file__).resolve().parents[1]/'README.md').read_text()
        self.assertNotIn('and works with the phone locked',text)
        self.assertIn('meant to work with the phone locked',text)
        self.assertIn('never run on a Mac',text)

    def test_fetch_logs_refuses_anything_else(self):
        with tempfile.TemporaryDirectory() as tmp:
            work,_,_,kept=self.fetch(tmp,{'flat-headset.log':self.LOG_LINES[0]+'\n'},extra='viewer-profiles.json')
            self.assertIsInstance(kept,m.Stop)
            self.assertRegex(str(kept),'more than its log')
            self.assertFalse((work/'phone-logs-staging').exists())

    def tool(self, folder, runs=True, checked=True, age=0):
        folder.mkdir(parents=True);tool=folder/'ios-deploy'
        tool.write_bytes(b'fixture ' + (b'--check-developer-mode' if checked else b'') + (b' runs' if runs else b' broken'))
        tool.chmod(0o700);os.utime(tool,(1000+age,1000+age));return tool

    def test_built_tool_is_the_sessions_own(self):
        def execute(argv, **kwargs):
            return subprocess.CompletedProcess(argv,0 if b'runs' in Path(argv[0]).read_bytes() else 1,b'',b'')
        with tempfile.TemporaryDirectory() as tmp, patch.object(m.subprocess,'run',side_effect=execute):
            root=Path(tmp)
            with self.assertRaisesRegex(m.Stop,'not in .*run the session once with this same --work'): m.built_tool(root)
            old=self.tool(root/'session-old',age=0)
            self.tool(root/'session-broken',runs=False,age=10)
            self.tool(root/'session-unchecked',checked=False,age=20)
            self.assertEqual(m.built_tool(root),old,'the newest tool that runs and carries its Developer Mode check')
            new=self.tool(root/'session-new',age=30)
            self.assertEqual(m.built_tool(root),new)

    def test_logs_option_fetches_and_builds_nothing(self):
        with tempfile.TemporaryDirectory() as tmp, ExitStack() as stack:
            stack.enter_context(patch.object(m.sys,'argv',['session.py','--work',tmp,'--logs']))
            host=stack.enter_context(patch.object(m,'host_check'))
            installer=stack.enter_context(patch.object(m,'build_installer'))
            tool=stack.enter_context(patch.object(m,'built_tool',return_value=Path('/fixture/session-1/ios-deploy')))
            logs=stack.enter_context(patch.object(m,'fetch_logs'))
            others=[stack.enter_context(patch.object(m,name)) for name in ('fetch_repository','check_phone','build_apps','verify_signed')]
            m.main()
            tool.assert_called_once();logs.assert_called_once()
            self.assertEqual(logs.call_args.args[0],Path('/fixture/session-1/ios-deploy'))
            self.assertTrue(logs.call_args.args[1].name.startswith('logs-'))
            for other in [host,installer,*others]: other.assert_not_called()
        for extra in (['--team','TESTTEAM01'],['--unsigned']):
            with self.subTest(extra=extra), tempfile.TemporaryDirectory() as tmp, ExitStack() as stack:
                stack.enter_context(patch.object(m.sys,'argv',['session.py','--work',tmp,'--logs',*extra]))
                stack.enter_context(patch.object(m,'host_check'))
                with self.assertRaisesRegex(m.Stop,'builds and signs nothing'): m.main()
        with tempfile.TemporaryDirectory() as tmp, patch.object(m.sys,'argv',['session.py','--work',str(Path(tmp)/'none'),'--logs']):
            with self.assertRaisesRegex(m.Stop,'not a session directory'): m.main()

if __name__ == '__main__':
    print('Authored fixtures only: installation messages below are mocked; no Mac, account or phone is used.', flush=True)
    unittest.main(verbosity=2)
