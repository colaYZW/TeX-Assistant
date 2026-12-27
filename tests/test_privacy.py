"""Transport and least-privilege tests. No real user credentials, chats or documents."""
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch
from uuid import uuid4

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'backend'))
from appserver import (BOUND_EDITOR, Conversations, DesktopUnavailable, RpcError,
                       build_context, history_messages)
from main import prepare_submission
from project_files import ProjectFiles


class PrivacyTest(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.home = Path(folder.name).resolve()
        self.project = self.home/'personal-folder'
        self.project.mkdir()
        self.doc = self.project/'paper.tex'
        self.doc.write_text('Saved.', encoding='utf8')
        self.context = {'scope':'document','text':'Unsaved.','file':str(self.doc)}
        self.image = self.home/'private-cache.png'
        self.image.write_bytes(b'fixture')
        self.rpc = Mock()
        self.client = Conversations(Mock(),rpc=self.rpc,desktop=Mock(),state_directory=self.home/'app-state')
        self.client.desktop.has_owner.return_value = False

    def test_snapshot_preserves_source_and_user_text_but_only_includes_filename(self):
        # Windows paths must be recognized even by the cross-platform test runner.
        text = r'Keep this verbatim: C:\synthetic\quoted.tex'
        for path in [r'C:\personal-folder\paper.tex', '/personal-folder/paper.tex',
                     r'\\example\personal-folder\paper.tex']:
            ctx = {'scope':'selection','file':path,'text':text,'range':[0,0,0,len(text)],
                   'document':text+'\nend', 'editDocument':True}
            fragments = build_context(ctx,editor_token=BOUND_EDITOR)
            self.assertNotIn('personal-folder',str(fragments))
            self.assertEqual(ctx['file'],path)
            for source in ('selection','document'):
                row = json.loads(fragments['texstudio-'+source]['value'])
                self.assertEqual(row['file'],'paper.tex')
                self.assertEqual(row['text'],text if source=='selection' else ctx['document'])

    def test_start_keeps_real_project_binding_on_local_server(self):
        self.rpc.request.side_effect = [
            {'thread':{'id':'doc','cwd':str(self.project),'projectId':'project'}},
            {'turn':{'id':'first'}}]
        self.client.start('Keep this prompt.',context=self.context,images=[str(self.image)],
                          project_id='project',project_cwd=str(self.project),editor_token=BOUND_EDITOR)
        init,turn = (c.args[1] for c in self.rpc.request.call_args_list)
        self.assertEqual((init['cwd'],init['projectId']),(str(self.project),'project'))
        self.assertEqual(turn['input'][0]['text'],'Keep this prompt.')
        self.assertEqual(turn['input'][1]['url'],'data:image/png;base64,Zml4dHVyZQ==')
        self.assertEqual(turn['environments'],[])
        self.assertIn('texstudio-edit-format',turn['additionalContext'])
        self.assertNotIn('personal-folder',str(turn))
        self.assertNotIn('private-cache',str(turn))

    def test_only_a_bound_snapshot_can_supply_edit_instructions(self):
        source={'context':dict(self.context),'text':'Edit this paragraph.',
                'editorEditToken':'local-token','bindEditorPlan':True,'clientMessageId':str(uuid4())}
        for changed in [{'bindEditorPlan':False},{'editorEditToken':''},{'editorEditToken':True},
                        {'clientMessageId':''},{'context':{}},{'text':' '},{'context':{**self.context,'text':''}}]:
            params={**source,'directEdit':True,**changed}
            self.assertFalse(prepare_submission(params))
        source['context']['_projectFiles']={'stale':True}
        self.assertIs(prepare_submission(source),BOUND_EDITOR)
        self.assertEqual(source['context'],self.context)
        correction={**source,'threadId':'same','turnId':'active'}
        correction.pop('context')
        self.assertIs(prepare_submission(correction,correction=True),BOUND_EDITOR)
        correction.pop('turnId')
        self.assertFalse(prepare_submission(correction,correction=True))

    def test_project_grants_require_a_specific_request_and_matching_turn(self):
        projects=ProjectFiles(self.home/'state')
        ids=[]
        for thread,task in [('one','Create demo.bib'), ('two','Create note.tex'), ('question','Explain the paper.')]:
            cid=str(uuid4())
            ids.append(cid)
            p={'threadId':thread,'context':dict(self.context),'projectFilesVersion':1,
               'editorEditToken':'local-token','clientMessageId':cid,'bindEditorPlan':True,'text':task}
            self.assertIs(prepare_submission(p),BOUND_EDITOR)
            projects.begin(p)
            projects.bind(p,{'threadId':thread,'turnId':'active'})
        self.assertEqual(set(projects.grants),set(ids[:2]))
        projects.cancel({'threadId':'one','turnId':'active'})
        self.assertEqual(list(projects.grants),ids[1:2])
        for thread,client in [('one',ids[0]),('question',ids[2]),('foreign',ids[1])]:
            with self.assertRaises(ValueError):
                projects.commit({'threadId':thread,'turnId':'active','clientMessageId':client,
                                 'document':str(self.doc),'files':[{'op':'write','path':'note.tex','content':'bad'}]})
        self.assertFalse((self.project/'note.tex').exists())

    def test_same_turn_correction_preserves_source_without_cache_or_manuscript_paths(self):
        self.rpc.request.side_effect=[{}, {'turn':{'id':'active'}}, {'turnId':'active'}]
        self.client.start('Edit.', 'doc', self.context,editor_token=BOUND_EDITOR,quiet_completion=True)
        self.client.steer('Shorten the first sentence.', 'doc','active',
                          images=[str(self.image)],editor_token=BOUND_EDITOR)
        turn=self.rpc.request.call_args.args[1]
        fragments=turn['additionalContext']
        self.assertEqual(turn['expectedTurnId'],'active')
        self.assertIn('texstudio-edit-correction',fragments)
        self.assertIn('texstudio-quiet-completion',fragments)
        self.assertIn('Unsaved.',fragments['texstudio-document']['value'])
        self.assertEqual(turn['input'][1]['url'],'data:image/png;base64,Zml4dHVyZQ==')
        self.assertNotIn('personal-folder',str(turn))
        self.assertNotIn('private-cache',str(turn))

    def test_question_does_not_inherit_a_completed_edit(self):
        self.rpc.request.side_effect=[{}, {'turn':{'id':'active'}}, {'turn':{'id':'next'}}]
        ctx={**self.context,'_projectFiles':{'rules':'Edit grant','inventory':{'targets':['demo.bib']}}}
        self.client.start('Edit.', 'doc', ctx,editor_token=BOUND_EDITOR)
        self.assertIn('texstudio-edit-format',self.rpc.request.call_args.args[1]['additionalContext'])
        self.client._notification('turn/completed',{'threadId':'doc','turn':{'id':'active','status':'completed'}})
        self.client.start('Discuss.', 'doc', self.context)
        turn=self.rpc.request.call_args.args[1]
        self.assertEqual(turn['sandboxPolicy'],{'type':'readOnly','networkAccess':False})
        self.assertNotIn('outputSchema',turn)
        self.assertNotIn('texstudio-edit-',str(turn))
        self.assertNotIn('texstudio-project-',str(turn))

    def test_queue_preserves_identity_without_exposing_the_document_folder(self):
        cid=str(uuid4())
        self.client.desktop.start_turn.side_effect=DesktopUnavailable()
        self.rpc.request.side_effect=[RpcError('Another connection is an active writer'),
            {'thread':{'cwd':str(self.project)}},{'data':[]},{'queuedSubmission':{'clientUserMessageId':cid}},
            {'data':[{'id':'active','items':[{'type':'userMessage','clientId':cid}]}]}]
        with patch('appserver.threading.Thread'), patch.object(Path,'home',return_value=self.home):
            receipt=self.client.start('Edit my sample.', 'doc', self.context, editor_token=BOUND_EDITOR,
                                      client_message_id=cid,images=[str(self.image)])
        self.assertTrue(receipt['desktopQueue'])
        self.assertEqual((receipt['threadId'],receipt['turnId']),('doc','active'))
        sent=[call.args[1] for call in self.rpc.request.call_args_list if call.args[0]=='thread/queue/add']
        self.assertEqual(len(sent),1)
        self.assertEqual(sent[0]['clientUserMessageId'],cid)
        self.assertNotIn('personal-folder',str(sent))
        self.assertNotIn('private-cache',str(sent))
        self.assertNotIn('Unsaved.',str(sent))

    def test_supported_desktop_relay_keeps_explicit_tool_sandbox(self):
        self.client.desktop.has_owner.return_value=True
        self.client.desktop.start_turn.return_value=('owner','turn')
        self.rpc.request.side_effect=[{'thread':{'cwd':str(self.project)}},{'data':[]}]
        with patch('appserver.threading.Thread'):
            self.client.start('Discuss.', 'doc', self.context)
        p=self.client.desktop.start_turn.call_args.args[1]
        self.assertEqual(p['sandboxPolicy'],{'type':'readOnly','networkAccess':False})
        self.assertEqual(p['environments'],[])
        self.assertNotIn('personal-folder',str(p['additionalContext']))
        self.assertNotIn('texstudio-edit-',str(p))

    def test_queue_note_is_home_relative_and_snapshot_omits_manuscript_path(self):
        cid=str(uuid4())
        with patch.object(Path,'home',return_value=self.home):
            inputs=self.client._queue_inputs([{'type':'text','text':'Edit.'}],cid,self.context,
                                             False,BOUND_EDITOR,True,True)
        self.assertIn('./app-state/relay-contexts/'+cid+'.json',inputs[-1]['text'])
        self.assertNotIn(self.home.as_posix(),str(inputs))
        data=(self.client.relay_contexts/(cid+'.json')).read_text(encoding='utf8')
        self.assertIn('paper.tex',data)
        self.assertNotIn('personal-folder',data)
        items=[{'type':'userMessage','content':inputs,'clientId':cid}]
        self.assertEqual(history_messages([{'items':items}])[0]['text'],'Edit.')


if __name__=='__main__':
    unittest.main()
