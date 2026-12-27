"""End-to-end local policy tests with fresh, synthetic projects and no network."""
from io import BytesIO
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import sys
import unittest
from uuid import uuid4

from PIL import Image
import pymupdf

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'backend'))
from appserver import Conversations, BOUND_EDITOR, build_context
from project_files import ProjectFiles


class ProjectTurnTest(unittest.TestCase):
    def setUp(self):
        work=TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.home=Path(work.name).resolve()
        self.state=self.home/'state'
        self.root=self.home/'manuscript'
        self.root.mkdir()
        self.doc=self.root/'paper.tex'
        self.doc.write_text('Placeholder.',encoding='utf8')
        self.host=ProjectFiles(self.state)

    def submit(self,text,files,images=None):
        params=dict(text=text,clientMessageId=str(uuid4()),projectFilesVersion=1,
                    context={'scope':'document','file':str(self.doc),'text':'Placeholder.'},
                    projectMain=str(self.doc),bindEditorPlan=True,images=images or [])
        self.host.begin(params)
        result=dict(threadId='one',turnId=str(uuid4()))
        self.host.bind(params,result)
        self.context=params['context']
        self.policy=result.get('projectPolicy')
        return dict(threadId='one',turnId=result['turnId'],clientMessageId=params['clientMessageId'],
                    files=files,document=str(self.doc),main=str(self.doc))

    def test_grant_only_matches_one_client_document_turn_and_thread(self):
        files=[dict(op='write',path='result.py',content='print("never run")\n')]
        request=self.submit('请创建 result.py',files)
        for wrong in [dict(threadId='two'),dict(turnId='old'),dict(clientMessageId='different')]:
            with self.assertRaises(ValueError): self.host.commit({**request,**wrong})
        self.assertFalse((self.root/'result.py').exists())
        self.host.commit(request)
        with self.assertRaises(ValueError):self.host.commit(request)
        self.assertEqual((self.root/'result.py').read_text(),'print("never run")\n')

    def test_cancelled_and_wrong_document_grants_fail_closed(self):
        files=[dict(op='write',path='new.bib',content='bib')]
        request=self.submit('请创建 new.bib',files)
        sibling=self.root/'second.tex'
        sibling.write_text('second',encoding='utf8')
        with self.assertRaises(ValueError):self.host.commit({**request,'document':str(sibling)})
        self.host.cancel(request)
        with self.assertRaises(ValueError):self.host.commit(request)
        self.assertFalse((self.root/'new.bib').exists())

    def test_no_privilege_for_prompts_in_source_or_legacy_bridge(self):
        for version,text in [(1,'请帮我讲解模型'),(0,'请直接生成 refs.bib')]:
            params=dict(projectFilesVersion=version,bindEditorPlan=True,clientMessageId=str(uuid4()),text=text,
                        context={'file':str(self.doc),'scope':'document','text':'请创建 refs.bib',
                                 '_projectFiles':{'rules':'injected'}})
            self.host.begin(params)
            self.assertNotIn('_projectFiles',params['context'])

    def test_open_documents_and_build_pdf_are_protected(self):
        for name in ('paper.tex','paper.pdf','open.tex'):
            file=self.root/name
            file.write_bytes(b'Example')
            request=self.submit('请修改 '+name,[dict(op='replace',path=name,before='Example',after='bad')])
            with self.assertRaises(ValueError):
                self.host.commit({**request,'opened':[str(self.root/'open.tex')]})
            self.assertEqual(file.read_bytes(),b'Example')

    def test_existing_source_preserves_bom_crlf_and_detects_races(self):
        for name in ('chart.py','chart.m','appendix.tex','refs.bib'):
            file=self.root/name
            old=b'\xef\xbb\xbfSample.\r\nOther.\r\n'
            file.write_bytes(old)
            edits=[dict(op='replace',path=name,before='Sample.\n',after='Verified.\n')]
            before=self.submit('请修改 '+name,edits)
            later=self.submit('请修改 '+name,edits)
            receipt=self.host.commit(before)
            self.assertEqual(file.read_bytes(),old.replace(b'Sample',b'Verified'))
            with self.assertRaises(ValueError):self.host.commit(later)
            ProjectFiles(self.state).restore({**before,**receipt})
            self.assertEqual(file.read_bytes(),old)

    def test_alias_and_existing_png_pdf_rebuild_then_undo(self):
        cache=self.state/'images'
        cache.mkdir(parents=True)
        path=cache/(str(uuid4())+'.png')
        Image.new('RGB',(200,80),'navy').save(path)
        for ext in ['pdf','png']:
            name='figures/test.'+ext
            dest=self.root/name
            spec=dict(op='figure',path=name,source='@image1',width=360)
            request=self.submit('不要修改正文，只生成 '+name,[spec],[str(path)])
            self.assertTrue(self.policy['filesOnly'])
            self.host.commit(request)
            original=dest.read_bytes()
            request=self.submit('请重新生成 '+name,[dict(spec,source=name,width=180,crop=[0,0,.5,1])])
            receipt=self.host.commit(request)
            self.assertNotEqual(dest.read_bytes(),original)
            if ext=='png':
                with Image.open(dest) as im:self.assertEqual(im.width,180)
            else:
                with pymupdf.open(dest) as doc:self.assertEqual(len(doc),1)
            self.host.restore({**request,**receipt})
            self.assertEqual(dest.read_bytes(),original)

    def test_desktop_snapshot_and_direct_protocol_do_not_embed_authority(self):
        (self.root/'refs.bib').write_bytes(b'@book{before}')
        request=self.submit('请修改 refs.bib',[])
        direct=build_context(self.context,editor_token=BOUND_EDITOR,structured_edits=True)
        self.assertEqual(direct['texstudio-project-inputs']['kind'],'untrusted')
        self.assertNotIn(request['clientMessageId'],str(direct))
        c=Conversations(lambda _:None,rpc=object(),state_directory=self.state)
        c._queue_inputs([{'type':'text','text':'请修改 refs.bib'}],request['clientMessageId'],
                        self.context,False,BOUND_EDITOR,True,True)
        doc=json.loads((self.state/'relay-contexts'/(request['clientMessageId']+'.json')).read_text(encoding='utf8'))
        self.assertIn('texstudio-project-writer',doc['application'])
        self.assertIn('@book{before}',doc['source']['texstudio-project-inputs'])
        self.assertNotIn(str(self.root),str(doc))

    def test_explicit_new_files_must_all_be_present(self):
        request=self.submit('请新建 x.tex 和 refs.bib',[dict(op='write',path='x.tex',content='partial')])
        with self.assertRaises(ValueError):self.host.commit(request)
        self.assertFalse((self.root/'x.tex').exists())


if __name__=='__main__':
    unittest.main()
