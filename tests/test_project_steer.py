"""Grant lifetime is independent of model text and editor/file modification time."""
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from uuid import uuid4

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'backend'))
from project_files import ProjectFiles


class ProjectSteerTests(unittest.TestCase):
    def setUp(self):
        directory=TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        root=Path(directory.name).resolve()
        self.store=ProjectFiles(root/'state')
        self.folder=root/'sample'
        self.folder.mkdir()
        self.doc=self.folder/'main.tex'
        self.doc.write_text('Sample.',encoding='utf8')
        self.files=[dict(op='write',path='refs.bib',content='Test.')]
        self.sender='请新建 refs.bib'
        self.begin()

    def begin(self,prompt=None):
        self.client=str(uuid4())
        doc=str(self.doc)
        self.thread,self.turn='example',str(uuid4())
        request=dict(threadId=self.thread, bindEditorPlan=True, clientMessageId=self.client,
                     projectMain=doc,projectFilesVersion=1,text=prompt or self.sender,
                     context=dict(file=doc,text='Sample.',scope='document'))
        receipt=dict(threadId=self.thread,turnId=self.turn)
        self.store.begin(request)
        self.store.bind(request,receipt)
        self.policy=receipt['projectPolicy']
        self.commit=dict(threadId=self.thread,turnId=self.turn,clientMessageId=self.client,document=doc,main=doc,files=self.files)

    def correction(self,text,**other):
        return dict(threadId=self.thread,turnId=self.turn,clientMessageId=str(uuid4()),
                    projectClient=self.client,projectFilesVersion=2,text=text)|other

    def reply(self,text,delivery='accepted'):
        request=self.correction(text)
        mode=self.store.prepare_steer(request)
        return self.store.finish_steer(request,mode,delivery)

    def denied(self):
        with self.assertRaises(ValueError):self.store.commit(self.commit)

    def test_pending_and_late_reply_after_interrupt(self):
        request=self.correction('标题再简洁一点。')
        mode=self.store.prepare_steer(request)
        self.denied()
        with self.assertRaises(ValueError):self.store.prepare_steer(self.correction('标题保留原文。'))
        self.store.cancel(request)
        self.assertEqual(self.store.finish_steer(request,mode,'accepted')['projectSteer'],'uncertain')
        self.denied()

    def test_only_matching_origin_unlocks_original_target(self):
        for bad in (dict(projectClient=str(uuid4())),dict(threadId='foreign'),dict(turnId='wrong'),
                    dict(clientMessageId=self.client)):
            with self.assertRaises(ValueError):
                self.store.prepare_steer(self.correction('图注缩短。',**bad))
        for text in ('图注缩短。','先别编译，标题简短一点。','请调整 refs.bib 的作者格式。'):
            state=self.reply(text)
            self.assertEqual(state['projectSteer'],'kept')
            self.assertEqual(state['projectPolicy'],self.policy)
        self.store.commit(self.commit)
        self.denied()

    def test_cancellation_and_renaming_are_terminal_even_on_rejection(self):
        for text in ('先别改，只解释原因。','暂不生成。','取消本轮修改','请不要写入文件','Only explain.',
                     '改为生成 new.bib','另存到外部目录','新增 next.py', '改为 other.pdf'):
            self.begin()
            self.assertIn(self.reply(text,delivery='rejected')['projectSteer'],('changed','cancelled'),text)
            self.denied()
            self.assertEqual(self.reply('确认继续。')['projectSteer'],'none')
            self.denied()

    def test_rejection_keeps_old_baseline_and_no_new_targets(self):
        self.begin('不要修改正文，只新建 refs.bib。')
        self.assertTrue(self.policy['filesOnly'])
        for status in ['accepted','rejected']:
            self.assertEqual(self.reply('简化标题。',status)['projectPolicy'],self.policy)
        self.commit['files']=[dict(op='write',path='new.bib',content='bad')]
        self.denied()
        self.assertFalse((self.folder/'new.bib').exists())

    def test_later_user_file_change_not_adopted_as_baseline(self):
        file=self.folder/'refs.bib'
        file.write_text('Independent change.',encoding='utf8')
        self.reply('标题简洁。')
        self.denied()
        self.assertEqual(file.read_text(),'Independent change.')

    def test_explicit_file_only_narrows_and_cannot_restore_body_access(self):
        self.begin('请生成 figures/group.pdf 并插入正文。')
        self.assertFalse(self.policy['filesOnly'])
        self.assertTrue(self.reply('不要改正文，只调整图题。')['projectPolicy']['filesOnly'])
        self.assertTrue(self.reply('还要插入正文。')['projectPolicy']['filesOnly'])
        self.assertEqual(self.reply('不要修改正文。')['projectSteer'],'cancelled')
        self.denied()

    def test_dual_threads_are_independent(self):
        older=self.commit
        self.begin()
        self.reply('标题简洁。','uncertain')
        self.denied()
        self.store.commit(older)
        self.assertEqual((self.folder/'refs.bib').read_text(),'Test.')

    def test_old_client_never_extends_a_grant(self):
        old=self.correction('标题简洁。')
        for field in ('projectClient','projectFilesVersion'):old.pop(field)
        self.assertEqual(self.store.prepare_steer(old),'none')
        self.denied()


if __name__=='__main__':
    unittest.main()
