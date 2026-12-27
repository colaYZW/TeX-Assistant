from pathlib import Path
from argparse import Namespace
import json
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import install
from tools import update_dll


def binary(machine=0x8664):
    import struct
    return b'MZ'+bytes(58)+struct.pack('<I',64)+b'PE\0\0'+struct.pack('<H',machine)+bytes(18)+b'\x0b\x02'


class InstallTests(unittest.TestCase):
    def setUp(self):
        folder=tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root=Path(folder.name).resolve()
        self.tex=root/'editor'
        self.package=root/'package'
        self.profile=self.tex/'config'
        self.macros=self.profile/'macro'
        self.macros.mkdir(parents=True)
        for name in ('texstudio.exe','Qt6Core.dll','Qt6Widgets.dll','Qt6Gui.dll','libstdc++-6.dll','libgcc_s_seh-1.dll'):
            (self.tex/name).write_bytes(binary())
        for name in ('backend/main.py','backend/appserver.py','native/codexstyle.json','native/host_bridge.js'):
            dest=self.package/name
            dest.parent.mkdir(exist_ok=True,parents=True)
            dest.write_bytes((ROOT/name).read_bytes())
        self.plugin=self.package/'plugin.dll'
        self.plugin.write_bytes(binary())
        self.dll=self.tex/'styles/codexsidebar.dll'
        self.config=self.tex/'codex-sidebar.json'
        self.inventory=self.package/'state/installation.json'
        self.ini=self.profile/'texstudio.ini'
        self.raw=b'\xef\xbb\xbf[texmaker]\r\nEditor\\TabStop=4\r\nX11\\Style=Fusion\r\nAIchat\\Provider=3\r\n[other]\r\nX11\\Style=other\r\n'
        self.ini.write_bytes(self.raw)
        self.user=self.macros/'Macro_0.txsMacro'
        self.user.write_text(json.dumps({'name':'Custom','abbrev':'my-custom','tag':['x();']}),encoding='utf8')
        self.host=self.macros/'Macro_1.txsMacro'
        self.history=self.profile/'ai_conversation/keep.json'
        self.history.parent.mkdir()
        self.history.write_bytes(b'{"history":"keep"}')
        self.before={file:file.read_bytes() for file in (self.user,self.history,self.ini)}
        for name, options in [('ROOT',{'new':self.package}),
                              ('qt_version',{'return_value':(6,11,2,0)}),
                              ('editor_processes',{'return_value':(None,[])})]:
            self.enterContext(patch.object(install,name,**options))
        self.enterContext(patch.object(sys,'platform','win32'))

    def run_install(self,**kw):
        return install.install(self.tex,self.profile,plugin=self.plugin,**kw)

    def assert_untouched(self):
        self.assertTrue(all(f.read_bytes()==data for f,data in self.before.items()))
        for path in (self.dll,self.config,self.inventory,self.host):
            self.assertFalse(path.exists(),str(path))

    def test_compatible_versions_check_only_and_no_writes(self):
        for version in [(6,11,2,0),(6,12,0,0)]:
            install.qt_version.return_value=version
            self.assertEqual(self.run_install(check=True)['status'],'compatible')
            self.assert_untouched()
            self.assertFalse(self.inventory.parent.exists())

    def test_wrong_architecture_or_qt_or_mixed_version_is_blocked(self):
        install.qt_version.return_value=(6,11,1,0)
        with self.assertRaisesRegex(RuntimeError,'Supported Qt'):
            self.run_install()
        install.qt_version.side_effect=[(6,11,2),(6,12,0),(6,12,0)]
        with self.assertRaisesRegex(RuntimeError,'Supported Qt'):
            self.run_install()
        (self.tex/'texstudio.exe').write_bytes(binary(0x14c))
        with self.assertRaisesRegex(RuntimeError,'x64'):
            self.run_install()
        self.assert_untouched()

    def test_backup_no_duplicate_macro_and_reversible(self):
        result=self.run_install()
        self.assertEqual(self.run_install(),result)
        self.assertTrue(result['styleOnlyChanged'])
        self.assertEqual(self.ini.read_bytes(),self.raw.replace(b'X11\\Style=Fusion',b'X11\\Style=codexsidebar',1))
        self.assertEqual((Path(result['backup'])/'texstudio.ini').read_bytes(),self.raw)
        self.assertEqual(len(list(self.macros.glob('*.txsMacro'))),2)
        self.assertEqual(json.loads(self.config.read_bytes())['baseStyle'],'Fusion')
        self.assertEqual(self.run_install(uninstall=True)['status'],'uninstalled')
        self.assertFalse(self.dll.exists() or self.host.exists() or self.config.exists())
        self.assertTrue(all(f.read_bytes()==data for f,data in self.before.items()))
        self.assertEqual(self.run_install()['status'],'installed')

    def test_missing_original_style_is_not_replaced_by_a_fabricated_value(self):
        raw=b'[texmaker]\nEditor\\Test=1\n'
        self.ini.write_bytes(raw)
        self.run_install()
        self.run_install(uninstall=True)
        self.assertEqual(self.ini.read_bytes(),raw)

    def test_user_changes_after_install_and_macro_numbering_survive(self):
        self.run_install()
        extra=self.macros/'Macro_2.txsMacro'
        extra.write_bytes(b'{"name":"After","abbrev":"after","tag":[]}')
        deferred=extra.read_bytes()
        self.user.write_bytes(b'{"name":"Changed","tag":["short"]}')
        change=self.user.read_bytes()
        changed=install.update_style(self.ini.read_bytes(),b'X11\\Style=windowsvista')+b'Extra=1\r\n'
        self.ini.write_bytes(changed)
        drafts=self.package/'state/ui/drafts.json'
        drafts.parent.mkdir(parents=True)
        drafts.write_bytes(b'local draft')
        self.run_install(uninstall=True)
        self.assertEqual(self.host.read_bytes(),deferred)
        self.assertFalse(extra.exists())
        self.assertEqual(self.user.read_bytes(),change)
        self.assertEqual(self.ini.read_bytes(),changed)
        self.assertEqual(drafts.read_bytes(),b'local draft')

    def test_foreign_installations_and_directory_switch_are_blocked(self):
        for payload in [{},{'installer':'texstudio-codex-sidebar-v1'},{'installer':install.INSTALLER}]:
            self.config.write_bytes(install.as_json(payload))
            for remove in (False,True):
                with self.assertRaises(RuntimeError):self.run_install(uninstall=remove)
                self.assertEqual(json.loads(self.config.read_bytes()),payload)
        self.config.unlink()
        self.dll.parent.mkdir()
        self.dll.write_bytes(binary())
        with self.assertRaises(RuntimeError):self.run_install()
        self.dll.unlink()
        self.host.write_bytes(install.as_json(install.macro()))
        with self.assertRaises(RuntimeError):self.run_install()
        with self.assertRaises(RuntimeError):install.install(self.tex,self.package,plugin=self.plugin)

    def test_running_or_reopened_editor_stops_before_writing(self):
        class Kernel:
            def CloseHandle(self,handle):pass
        for events in [[(Kernel(),[(123,456)])],[(None,[]),(Kernel(),[(123,456)])],
                       [(None,[]),(None,[]),(Kernel(),[(123,456)])]]:
            install.editor_processes.side_effect=events
            with self.assertRaisesRegex(RuntimeError,'close the selected'):
                self.run_install()
            self.assert_untouched()

    def test_modified_dll_or_bridge_rejected(self):
        self.run_install()
        for victim in (self.dll,self.host):
            saved=victim.read_bytes()
            victim.write_bytes(b'{}')
            for remove in (False,True):
                with self.assertRaises(RuntimeError):self.run_install(uninstall=remove)
                self.assertEqual(victim.read_bytes(),b'{}')
            victim.write_bytes(saved)

    def test_rollback_install_and_uninstall_on_record_write_failure(self):
        real=install.atomic_write
        def denied(path,data):
            if path == self.inventory:raise OSError('simulated write denial')
            real(path,data)
        with patch.object(install,'atomic_write',side_effect=denied):
            with self.assertRaises(OSError):self.run_install()
        self.assert_untouched()
        self.run_install()
        expected={f:f.read_bytes() for f in [self.dll,self.host,self.user,self.ini,self.config,self.inventory]}
        with patch.object(install,'atomic_write',side_effect=denied):
            with self.assertRaises(OSError):self.run_install(uninstall=True)
        self.assertTrue(all(f.read_bytes()==d for f,d in expected.items()))

    def test_retry_waits_and_updates_only_the_managed_files(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            target=root/'texstudio'
            exe=target/'texstudio.exe'
            profile=target/'config'
            host=profile/'macro/Macro_1.txsMacro'
            dll=target/'styles/codexsidebar.dll'
            state=root/'state'
            drafts=state/'ui/sidebar.ini'
            old=b'MZ installed fixture'
            new=b'MZ verified fixture'
            candidate=root/'build/candidate.dll'
            acceptance=root/'build/acceptance.json'
            config=target/'codex-sidebar.json'
            exe_data=b'MZ fixture'
            qt_data=b'MZ Qt fixture'
            old_macro={'name':install.NAME,'abbrev':install.ABBREVIATION,'tag':['previous bridge'],'checkState':2}
            release={'passed':True,'candidateSha256':update_dll.digest(new),'sidebarVersion':'1.1.7',
                     'previousHostScriptSha256':update_dll.digest(install.as_json(old_macro['tag'])),
                     'hostScriptSha256':update_dll.digest(install.as_json(install.macro()['tag'])),
                     'testedRuntime':{'qtVersion':[6,12,0],'texstudioSha256':update_dll.digest(exe_data),
                                      'qtCoreSha256':update_dll.digest(qt_data)}}
            inventory={'installId':'sample','status':'installed','texstudio':str(exe),'profile':str(profile),'dll':str(dll),
                       'internalMacro':str(host),'sha256':update_dll.digest(old)}
            for file,data in {
                exe:exe_data,target/'Qt6Core.dll':qt_data,dll:old,host:install.as_json(old_macro),
                profile/'texstudio.ini':b'[texmaker]\nX11\\Style=codexsidebar\n',
                drafts:b'[composer]\ndraft=fixture\n',candidate:new,acceptance:install.as_json(release),
                state/'installation.json':install.as_json(inventory),
                config:install.as_json({'installId':'sample','applicationRoot':str(root),'installer':install.INSTALLER,
                                        'hostMacroName':install.NAME,'stateDirectory':str(drafts.parent)}),
            }.items():
                file.parent.mkdir(parents=True,exist_ok=True)
                file.write_bytes(data)
            status=state/'update-status.json'
            status.write_bytes(install.as_json({'texstudio':str(exe),'status':'failed','candidate':str(candidate),
                                               'acceptance':str(acceptance),'updateHostMacro':True}))

            phases=[]
            class Kernel:
                def WaitForSingleObject(self,handle,timeout):
                    self_test.assertEqual(dll.read_bytes(),old)
                    self_test.assertEqual(json.loads(host.read_bytes()),old_macro)
                    return 0

                def CloseHandle(self,handle):
                    pass

            self_test=self
            kernel=Kernel()
            args=Namespace(retry=True)
            protected={p:p.read_bytes() for p in (config,drafts,profile/'texstudio.ini')}
            with patch.object(install,'ROOT',root), patch.object(update_dll,'require_x64'), patch.object(update_dll,'ROOT',root),patch.object(update_dll,'PLUGIN',root/'build/default.dll'), \
                 patch.object(update_dll,'qt_version',return_value=(6,12,0,0)), \
                 patch.object(update_dll,'editor_processes',side_effect=[(kernel,[(1,1)]),(kernel,[]),(kernel,[])]):
                update_dll.update_arguments(args)
                self.assertTrue(args.wait_for_close and args.update_host_macro)
                result=update_dll.update(args.candidate,args.acceptance,args.wait_for_close,args.update_host_macro,
                                         lambda _exe,phase:phases.append(phase))
            self.assertEqual(phases,['waitingForNormalExit','preparing'])
            self.assertEqual(result['version'],'1.1.7')
            self.assertEqual(dll.read_bytes(),new)
            self.assertEqual(json.loads(host.read_bytes())['tag'],install.macro()['tag'])
            self.assertTrue(all(file.read_bytes()==data for file,data in protected.items()))


if __name__=='__main__':unittest.main(verbosity=2)
