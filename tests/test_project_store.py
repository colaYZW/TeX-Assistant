"""Project file transactions use disposable directories, never a manuscript."""
from hashlib import sha256
import copy
import json
import os
from pathlib import Path
import stat
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'backend'))
import project_store as store
from project_store import ProjectStore, ProjectFileError


class ProjectStoreTest(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.work=Path(tmp.name).resolve()
        self.root=self.work/'样例项目 A'
        self.root.mkdir()
        self.state=self.work/'private-state'
        self.source=self.root/'main.tex'
        self.source.write_bytes(b'test author text')
        self.assets=ProjectStore(self.root,self.state,[self.source])

    def test_path_lexical_and_system_rejections(self):
        for path in ('','../out.pdf','./test.pdf',r'..\out.pdf','/out.pdf',r'C:\out.pdf',
                     'C:folder/out.png',r'\\host\share\out.png','//x/y.png',r'\\?\GLOBALROOT\out.png',
                     'figures///a.tex','a.png:label.tex','a/../b.tex','not.txt .','test . /book.bib',
                     'figures/../escape.png','a./file.txt','\x00.txt','con.txt','COM1.py','AUX .bib',
                     'com².pdf','LpT1.png','PRN.doc.tex','nul.csv','clock$.txt','folder/conin$.pdf',
                     'data?.tex','\nabc.png','out.tex/', '.git/start.py','assets/.test.tex',
                     '.codex/prefs.tex','__pycache__/demo.py','node_modules/a.js','Startup/a.py',
                     'appdata/a.py','sitecustomize.py','__INIT__.PY','startup.m','finish.M',
                     'startup.jl','script.cmd','a.bat','run.ps1','evil.exe','run.js','x.jar','a.lnk'):
            with self.subTest(path=path), self.assertRaises(ProjectFileError):
                self.assets.canonical(path,write=True)

    def test_protected_document_can_be_read_but_not_written(self):
        self.assertEqual(self.assets.read('main.tex'),b'test author text')
        with self.assertRaises(ProjectFileError):
            self.assets.commit({'main.tex':b'oops'},{'main.tex':self.assets.fingerprint('main.tex')})
        self.assertEqual(self.source.read_bytes(),b'test author text')
        if os.name=='nt':
            with self.assertRaises(ProjectFileError):
                self.assets.canonical('MAIN.TEX',write=True)

    def test_no_drive_root_or_unc(self):
        for path in ('relative', self.root.anchor,r'\\host\share\root'):
            with self.subTest(path=path), self.assertRaises(ProjectFileError):
                ProjectStore(path,self.state)

    def test_private_state_inside_project_is_not_an_asset(self):
        state=self.root/'local state'
        state.mkdir()
        (state/'secret.txt').write_bytes(b'private')
        client=ProjectStore(self.root,state)
        with self.assertRaises(ProjectFileError):
            client.read('local state/secret.txt')
        with self.assertRaises(ProjectFileError):
            client.commit({'local state/x.py':b'nope'},{'local state/x.py':None})
        receipt=client.commit({'notes.txt':b'kept'},{'notes.txt':None})
        self.assertTrue((self.root/'notes.txt').exists())
        client.undo(receipt)
        self.assertFalse((self.root/'notes.txt').exists())
        self.assertEqual((state/'secret.txt').read_bytes(),b'private')

    def test_typical_research_extensions_and_read_only_inputs(self):
        for ext in ('.pdf','.PNG','.tex','.bib','.py','.m','.R','.jl','.gp','.gnuplot',
                    '.asy','.tikz','.pgf','.svg','.csv','.dat','.txt','.sty'):
            path='docs/图 01'+ext
            self.assertEqual(self.assets.canonical(path,write=True),path)
        for ext in ('.jpeg','.jpg','.cls','.bst'):
            name='paper'+ext
            self.assertEqual(self.assets.canonical(name),name)
            with self.assertRaises(ProjectFileError):
                self.assets.canonical(name,write=True)

    def test_hard_links_never_read_write_or_restore(self):
        secret=self.work/'outside.tex'
        secret.write_bytes(b'sensitive')
        dest=self.root/'copy.tex'
        os.link(secret,dest)
        with self.assertRaises(ProjectFileError):
            self.assets.read('copy.tex')
        with self.assertRaises(ProjectFileError):
            self.assets.commit({'copy.tex':b'oops'},{'copy.tex':sha256(b'sensitive').hexdigest()})
        self.assertEqual(secret.read_bytes(),b'sensitive')
        dest.unlink()
        receipt=self.assets.commit({'copy.tex':b'ok'},{'copy.tex':None})
        later=self.work/'also.tex'
        os.link(dest,later)
        with self.assertRaises(ProjectFileError):
            self.assets.undo(receipt)
        self.assertEqual(later.read_bytes(),b'ok')

    def test_junction_or_symlink_cannot_escape_project(self):
        outside=self.work/'external'
        outside.mkdir()
        (outside/'other.tex').write_bytes(b'other draft')
        redirect=self.root/'alias'
        if os.name=='nt':
            import _winapi
            try:
                _winapi.CreateJunction(str(outside),str(redirect))
            except PermissionError:
                self.skipTest('This Windows profile cannot create a junction. Run the isolated native test separately.')
        else:
            redirect.symlink_to(outside, target_is_directory=True)
        try:
            with self.assertRaises(ProjectFileError):
                self.assets.read('alias/other.tex')
            with self.assertRaises(ProjectFileError):
                self.assets.commit({'alias/out.tex':b'new'},{'alias/out.tex':None})
            with self.assertRaises(ProjectFileError):
                ProjectStore(redirect,self.state)
            with self.assertRaises(ProjectFileError):
                ProjectStore(self.root,redirect/'state')
            self.assertFalse((outside/'out.tex').exists())
        finally:
            if os.name=='nt':
                redirect.rmdir()
            else:
                redirect.unlink()

    def test_missing_requires_explicit_absent_baseline(self):
        self.assertIsNone(self.assets.fingerprint('new.tex'))
        with self.assertRaises(ProjectFileError):
            self.assets.read('new.tex')
        with self.assertRaises(ProjectFileError):
            self.assets.commit({'new.tex':b'x'}, {})
        self.assertFalse((self.root/'new.tex').exists())

    def test_duplicate_names_no_writes(self):
        for path in ('fig/RESULT.png',r'fig\result.png'):
            change={'fig/result.png':b'a',path:b'b'}
            with self.assertRaises(ProjectFileError):
                self.assets.commit(change,dict.fromkeys(change))
            self.assertFalse((self.root/'fig').exists())

    def test_multi_file_commit_survives_restart_and_undo(self):
        bib=self.root/'refs.bib'
        original=b'\xef\xbb\xbf% retain\r\n'
        bib.write_bytes(original)
        edits={r'figures\图1.png':b'one','refs.bib':b'changed','draft.py':b'not executable'}
        expected={p:self.assets.fingerprint(p) for p in edits}
        receipt=self.assets.commit(edits, expected)
        self.assertEqual([r['path'] for r in receipt['files']],['figures/图1.png','refs.bib','draft.py'])
        self.assertFalse('retain' in json.dumps(receipt))
        for name,payload in edits.items():
            self.assertEqual(self.assets.read(name),payload)
        new=ProjectStore(self.root,self.state,[self.source])
        new.verify(receipt)
        new.undo(json.loads(json.dumps(receipt)))
        self.assertEqual(bib.read_bytes(),original)
        self.assertFalse((self.root/'figures/图1.png').exists())
        self.assertFalse((self.root/'draft.py').exists())
        self.assertFalse((self.state/'project-undo'/receipt['id']).exists())
        with self.assertRaises(ProjectFileError):
            new.undo(receipt)

    def test_one_changed_input_blocks_all_outputs(self):
        src=self.root/'photo.jpg'
        src.write_bytes(b'old')
        bases={'photo.jpg':self.assets.fingerprint('photo.jpg'),'panel.pdf':None,'refs.bib':None}
        src.write_bytes(b'new')
        with self.assertRaises(ProjectFileError):
            self.assets.commit({'panel.pdf':b'figure','refs.bib':b'book'},bases)
        self.assertFalse((self.root/'panel.pdf').exists())
        self.assertFalse((self.root/'refs.bib').exists())
        self.assertEqual(src.read_bytes(),b'new')

    def test_changed_target_and_late_creation_are_not_replaced(self):
        path=self.root/'chart.py'
        for initial in (None,b'first draft'):
            if initial is not None:
                path.write_bytes(initial)
            before=self.assets.fingerprint('chart.py')
            path.write_bytes(b'my newer draft')
            with self.assertRaises(ProjectFileError):
                self.assets.commit({'chart.py':b'revision'}, {'chart.py':before})
            self.assertEqual(path.read_bytes(),b'my newer draft')

    def test_duplicate_delivery_rejected(self):
        change={'chart.py':b'plot()'}
        self.assets.commit(change,{'chart.py':None})
        with self.assertRaises(ProjectFileError):
            self.assets.commit(change,{'chart.py':None})
        before=self.assets.fingerprint('chart.py')
        same=self.assets.commit(change,{'chart.py':before})
        self.assertEqual(same,dict(id='',files=[]))
        self.assets.verify(same)
        self.assets.undo(same)
        self.assertEqual(self.assets.read('chart.py'),b'plot()')

    def test_invalid_root_identity_after_recreation(self):
        previous=self.work/'old-project'
        self.root.rename(previous)
        self.root.mkdir()
        with self.assertRaises(ProjectFileError):
            self.assets.commit({'analysis.R':b'x'}, {'analysis.R':None})
        self.assertFalse((self.root/'analysis.R').exists())

    def test_verified_undo_protects_newly_open_files(self):
        edits={'file1.tex':b'one','file2.tex':b'two'}
        receipt=self.assets.commit(edits,dict.fromkeys(edits))
        guarded=ProjectStore(self.root,self.state,[self.root/'file2.tex'])
        for operation in (guarded.verify,guarded.undo):
            with self.assertRaises(ProjectFileError):
                operation(receipt)
        for name,payload in edits.items():
            self.assertEqual(self.assets.read(name),payload)

    def test_independent_receipts_and_overlapping_later_edits(self):
        first=self.assets.commit({'a.tex':b'A'},{'a.tex':None})
        second=self.assets.commit({'b.bib':b'B'},{'b.bib':None})
        self.assets.undo(first)
        self.assertEqual(self.assets.read('b.bib'),b'B')
        (self.root/'b.bib').write_bytes(b'author')
        with self.assertRaises(ProjectFileError):
            self.assets.undo(second)
        self.assertEqual(self.assets.read('b.bib'),b'author')

    def test_receipt_cannot_migrate_to_another_project_or_be_forged(self):
        receipt=self.assets.commit({'a.tex':b'A'},{'a.tex':None})
        other=self.work/'other'
        other.mkdir()
        (other/'a.tex').write_bytes(b'A')
        with self.assertRaises(ProjectFileError):
            ProjectStore(other,self.state).undo(receipt)
        for broken in ({'id':'../escape'}, {}, {'id':'f'*32,'files':[]},None):
            with self.assertRaises(ProjectFileError):
                self.assets.undo(broken)
        forged=copy.deepcopy(receipt)
        forged['files'][0]['path']='other.tex'
        with self.assertRaises(ProjectFileError):
            self.assets.undo(forged)
        self.assertEqual((other/'a.tex').read_bytes(),b'A')
        self.assertEqual(self.assets.read('a.tex'),b'A')

    def test_damaged_backup_cancels_whole_undo(self):
        (self.root/'a.tex').write_bytes(b'old')
        receipt=self.assets.commit({'b.tex':b'changed','a.tex':b'new'},
                                   {'a.tex':self.assets.fingerprint('a.tex'),'b.tex':None})
        (self.state/'project-undo'/receipt['id']/'1').write_bytes(b'corruption')
        with self.assertRaises(ProjectFileError):
            self.assets.undo(receipt)
        self.assertEqual(self.assets.read('a.tex'),b'new')
        self.assertEqual(self.assets.read('b.tex'),b'changed')

    def test_midway_write_failure_reverses_previous_writes(self):
        (self.root/'old.bib').write_bytes(b'old')
        changes={'old.bib':b'new','figs/new.png':b'bytes','third.tex':b'third'}
        bases={k:self.assets.fingerprint(k) for k in changes}
        actual=store._change_file
        def break_third(path,value,current):
            if path.name=='third.tex':
                raise PermissionError()
            actual(path,value,current)
        with patch.object(store,'_change_file',side_effect=break_third), self.assertRaises(ProjectFileError):
            self.assets.commit(changes,bases)
        self.assertEqual((self.root/'old.bib').read_bytes(),b'old')
        self.assertFalse((self.root/'figs').exists())
        self.assertFalse((self.root/'third.tex').exists())
        self.assertFalse(list((self.state/'project-undo').iterdir()))

    def test_an_input_changed_during_commit_blocks_publication(self):
        photo=self.root/'photo.jpg'
        photo.write_bytes(b'photo')
        actual=store._change_file
        def edit_input(path, value, current):
            actual(path,value,current)
            if value:
                photo.write_bytes(b'updated')
        expected={'photo.jpg':self.assets.fingerprint('photo.jpg'),'panel.pdf':None}
        with patch.object(store,'_change_file',side_effect=edit_input),self.assertRaises(ProjectFileError):
            self.assets.commit({'panel.pdf':b'payload'},expected)
        self.assertFalse((self.root/'panel.pdf').exists())
        self.assertEqual(photo.read_bytes(),b'updated')

    def test_racing_author_changes_are_preserved_on_rollback(self):
        changes={'chart.py':b'plot()','doc.tex':b'data'}
        actual=store._change_file
        def writer(path,value,current):
            if path.name=='doc.tex':
                (self.root/'chart.py').write_bytes(b'author revision')
                raise PermissionError()
            actual(path,value,current)
        with patch.object(store,'_change_file',side_effect=writer),self.assertRaisesRegex(ProjectFileError,'chart.py'):
            self.assets.commit(changes,dict.fromkeys(changes))
        self.assertEqual(self.assets.read('chart.py'),b'author revision')
        self.assertFalse((self.root/'doc.tex').exists())

    def test_archive_creation_failure_leaves_no_output_or_dangling_file(self):
        doc=self.root/'doc.tex'
        doc.write_bytes(b'old')
        with patch.object(store,'_save',side_effect=PermissionError()),self.assertRaises(ProjectFileError):
            self.assets.commit({'doc.tex':b'new'},{'doc.tex':self.assets.fingerprint('doc.tex')})
        self.assertFalse(list((self.state/'project-undo').iterdir()))
        self.assertEqual(doc.read_bytes(),b'old')

    def test_work_directory_swap_cannot_hijack_a_write(self):
        expected={'paper.tex':None}
        actual=self.assets._archive
        def swap(*args):
            actual(*args)
            self.root.rename(self.work/'previous')
            self.root.mkdir()
        with patch.object(self.assets,'_archive',side_effect=swap),self.assertRaises(ProjectFileError):
            self.assets.commit({'paper.tex':b'new'},expected)
        self.assertFalse((self.root/'paper.tex').exists())

    def test_regular_cloud_reparse_points_are_not_junctions(self):
        from types import SimpleNamespace
        store._check_type(SimpleNamespace(st_mode=stat.S_IFREG,st_nlink=1,st_reparse_tag=0x9000001a),False)
        store._check_type(SimpleNamespace(st_mode=stat.S_IFDIR,st_reparse_tag=0x9000101a),True)
        for tag in (0xA0000003,0xA000000C):
            with self.assertRaises(ProjectFileError):
                store._check_type(SimpleNamespace(st_mode=stat.S_IFDIR,st_reparse_tag=tag),True)

    @unittest.skipUnless(os.name=='nt','Windows sharing and directory handles')
    def test_locked_pdf_and_pinned_parent(self):
        target=self.root/'figures'/'charts.pdf'
        target.parent.mkdir()
        target.write_bytes(b'published')
        expected={'figures/charts.pdf':self.assets.fingerprint('figures/charts.pdf')}
        handle=store._win.CreateFileW(str(target),0x80000000,0,None,3,0,None)
        self.assertNotEqual(handle,store.ctypes.c_void_p(-1).value)
        try:
            with self.assertRaises(ProjectFileError):
                self.assets.commit({'figures/charts.pdf':b'updated'},expected)
        finally:
            store._win.CloseHandle(handle)
        self.assertEqual(target.read_bytes(),b'published')
        with store.ExitStack() as pins:
            store._pin(target.parent,pins)
            with self.assertRaises(OSError):
                target.parent.rename(self.root/'renamed')
        self.assertTrue(target.exists())

    def test_midway_undo_failure_reverses_previous_restores(self):
        changes={'a.tex':b'new','b.bib':b'B'}
        receipt=self.assets.commit(changes,dict.fromkeys(changes))
        actual=store._change_file
        def break_second(path,value,current):
            if path.name=='b.bib':
                raise PermissionError()
            actual(path,value,current)
        with patch.object(store,'_change_file',side_effect=break_second),self.assertRaises(ProjectFileError):
            self.assets.undo(receipt)
        self.assertEqual(self.assets.read('a.tex'),b'new')
        self.assertEqual(self.assets.read('b.bib'),b'B')
        self.assets.verify(receipt)

    def test_read_only_output_and_size_limits(self):
        output=self.root/'existing.pdf'
        output.write_bytes(b'test')
        if os.name=='nt':
            output.chmod(stat.S_IREAD)
            try:
                with self.assertRaises(ProjectFileError):
                    self.assets.commit({'existing.pdf':b'data'},{'existing.pdf':self.assets.fingerprint('existing.pdf')})
            finally:
                output.chmod(stat.S_IWRITE)
        with patch.object(store,'MAX_FILE_BYTES',3),self.assertRaises(ProjectFileError):
            self.assets.commit({'new.tex':b'long'},{'new.tex':None})
        with patch.object(store,'MAX_TOTAL_BYTES',3),self.assertRaises(ProjectFileError):
            self.assets.commit({'new.tex':b'xy','a.bib':b'xy'},{'new.tex':None,'a.bib':None})
        self.assertFalse((self.root/'new.tex').exists())


if __name__=='__main__':
    unittest.main()
