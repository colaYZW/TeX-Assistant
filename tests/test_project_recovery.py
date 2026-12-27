"""Synthetic undo tickets, including interrupted all-or-none changes."""
import tempfile
from hashlib import sha256
from pathlib import Path
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'backend'))
from project_files import ProjectFiles
from project_store import ProjectStore, ProjectFileError
from project_recovery import guard_deletions


class RecoveryTests(unittest.TestCase):
    def setUp(self):
        work=tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        top=Path(work.name).resolve()
        self.root=top/'sample'
        self.state=top/'state'
        self.root.mkdir()
        self.file=self.root/'main.tex'
        self.file.write_bytes(b'Test manuscript.\n')
        self.fig=self.root/'figures/rendered.pdf'
        self.bib=self.root/'refs.bib'
        self.bib.write_bytes(b'Original references.')
        self.store=ProjectStore(self.root,self.state,protected=[self.file])
        self.ui=ProjectFiles(self.state)
        self.token='84'*16
        self.ticket=self.store.commit({'refs.bib':b'New references.','figures/rendered.pdf':b'Demo figure.'},
                {'refs.bib':self.store.fingerprint('refs.bib'),'figures/rendered.pdf':None},recovery_id=self.token)
        self.params={'document':str(self.file),'main':str(self.file),'projectReceipt':self.ticket,'recoverFiles':True}

    def test_partial_requires_recovery_and_never_rewrites_restored_file(self):
        self.bib.write_bytes(b'Original references.')
        before=self.bib.stat()
        with self.assertRaises(ProjectFileError):self.store.undo(self.ticket)
        self.ui.restore(self.params,True)
        self.ui.restore(self.params)
        self.assertTrue(self.bib.exists() and not self.fig.exists())
        self.assertEqual(self.bib.stat().st_mtime_ns,before.st_mtime_ns)
        self.assertEqual(self.bib.stat().st_ino,before.st_ino)

    def test_partial_with_new_file_already_removed(self):
        self.fig.unlink()
        self.ui.restore(self.params)
        self.assertFalse(self.fig.exists())
        self.assertEqual(self.bib.read_bytes(),b'Original references.')

    def test_manual_change_preserved_when_another_member_is_already_restored(self):
        self.bib.write_bytes(b'Original references.')
        self.fig.write_bytes(b'Newer by author.')
        with self.assertRaises(ProjectFileError):self.ui.restore(self.params)
        self.assertTrue((self.state/'project-undo'/self.token/'manifest.json').exists())
        self.assertEqual(self.fig.read_bytes(),b'Newer by author.')

    def test_changed_existing_asset_aborts_all(self):
        self.bib.write_bytes(b'Author revised')
        with self.assertRaises(ProjectFileError):self.ui.restore(self.params)
        self.assertEqual(self.bib.read_bytes(),b'Author revised')
        self.assertEqual(self.fig.read_bytes(),b'Demo figure.')

    def test_second_source_using_figure_without_extension_prevents_removal(self):
        sub=self.root/'parts'
        sub.mkdir()
        (sub/'source.tex').write_text(r'\includegraphics[width=4cm]{rendered}',encoding='utf8')
        with self.assertRaisesRegex(ProjectFileError,'引用'):self.ui.restore(self.params)
        self.assertEqual(self.fig.read_bytes(),b'Demo figure.')
        self.assertEqual(self.bib.read_bytes(),b'New references.')

    def test_recovery_rechecks_references_under_lock(self):
        self.ui.restore(self.params,True)
        self.file.write_text(r'\input{figures/rendered.pdf}',encoding='utf8')
        with self.assertRaisesRegex(ProjectFileError,'引用'):self.ui.restore(self.params)
        self.assertTrue(self.fig.exists())

    def test_already_restored_after_ack_loss_is_read_only(self):
        self.ui.restore(self.params)
        before=self.bib.stat().st_mtime_ns
        self.assertTrue(self.ui.restore(self.params,True)['alreadyRestored'])
        self.assertTrue(self.ui.restore(self.params)['alreadyRestored'])
        self.assertEqual(self.bib.stat().st_mtime_ns,before)
        self.bib.write_bytes(b'Another version')
        with self.assertRaises(ProjectFileError):self.ui.restore(self.params)

    def test_editor_owned_path_is_not_overwritten(self):
        self.params['opened']=[str(self.bib)]
        with self.assertRaises(ProjectFileError):self.ui.restore(self.params)
        self.assertTrue(self.fig.exists())
        self.assertEqual(self.bib.read_bytes(),b'New references.')

    def test_changed_before_member_during_partial_recovery_prevents_remaining_edits(self):
        self.bib.write_bytes(b'Original references.')
        def collision(store,desired):
            observed=guard_deletions(store,desired)
            self.bib.write_bytes(b'Edit after verification.')
            return observed
        with self.assertRaises(ProjectFileError):
            self.store.undo(self.ticket,guard=collision,recovering=True)
        self.assertEqual(self.bib.read_bytes(),b'Edit after verification.')
        self.assertTrue(self.fig.exists())

    def test_invalid_ticket_never_enters_the_backup_directory(self):
        with self.assertRaises(ProjectFileError):
            self.store.commit({'refs.bib':b'Bogus'},{'refs.bib':sha256(b'New references.').hexdigest()},recovery_id='../other')
        self.assertEqual(self.bib.read_bytes(),b'New references.')


if __name__=='__main__':
    unittest.main()
