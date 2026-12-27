import json
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory
from threading import Event
import unittest
from unittest.mock import Mock, call, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'backend'))
from appserver import (AppServer, Conversations, DIRECT_EDIT_SCHEMA, QUIET_COMPLETION_FOOTER, RpcError, RpcRejected,
                       SteerRejected, UnconfirmedDelivery, add_skill_references, build_context, history_messages,
                       queue_completion_note)
from desktop_ipc import DesktopUnavailable
from main import editor_binding


def turn(turn_id, text):
    return {'id': turn_id, 'items': [{'id': 'reply', 'type': 'agentMessage', 'text': text}]}


class HistorySyncTest(unittest.TestCase):
    def test_local_editor_binding_is_not_disclosed_to_model_or_desktop(self):
        params = {'bindEditorPlan': True, 'editorEditToken': 'private-binding'}
        source = {'scope': 'document', 'file': 'paper.tex', 'text': 'Example text.'}
        binding = editor_binding(params)
        context = build_context(source, editor_token=binding, structured_edits=True)
        self.assertNotIn(params['editorEditToken'], json.dumps(context))
        self.assertIn('Omit token', context['texstudio-edit-format']['value'])
        no_binding = editor_binding({'editorEditToken': 'private-binding'})
        self.assertNotIn('texstudio-edit-format', build_context(source, editor_token=no_binding))
        client = Conversations(lambda _: None, rpc=Mock())
        with TemporaryDirectory() as temp:
            client.relay_contexts = Path(temp)
            inputs = client._queue_inputs([{'type':'text','text':'Edit the example.'}], 'client',
                                          source, False, binding, True, True)
            data = (Path(temp)/'client.json').read_text(encoding='utf8')
            self.assertNotIn(params['editorEditToken'], data + json.dumps(inputs))
            self.assertIn('Omit token', data)

    def test_bound_steering_uses_the_original_turn_and_no_echo(self):
        rpc = Mock()
        rpc.request.return_value = {'turnId': 'current'}
        client = Conversations(lambda _: None, rpc=rpc)
        client.active['same-id'] = 'current'
        binding = editor_binding({'bindEditorPlan':True, 'editorEditToken':'private-correction'})
        client.steer('Fix the second paragraph.', 'same-id', 'current', editor_token=binding)
        payload = rpc.request.call_args.args[1]
        self.assertEqual(payload['expectedTurnId'], 'current')
        self.assertNotIn('private-correction', json.dumps(payload))
        self.assertIn('Omit all token', payload['additionalContext']['texstudio-edit-correction']['value'])

    def test_started_answer_is_observed_before_any_text_can_be_reused(self):
        events = []
        client = Conversations(events.append, rpc=Mock())
        client.active['same-id'] = 'current'
        client.active_client_ids['same-id'] = 'client'
        client._notification('item/started', {'threadId':'same-id', 'turnId':'current',
                             'item':{'type':'agentMessage','phase':'final_answer','id':'reply-1'}})
        self.assertEqual(events, [{'event':'answerStarted','threadId':'same-id','turnId':'current',
                                   'itemId':'reply-1','phase':'final_answer'}])

    def test_native_skill_input_uses_enabled_catalog_without_changing_user_text(self):
        rpc = Mock()
        cwd = str(Path.cwd())
        writing = Path(cwd) / 'writing-skill' / 'SKILL.md'
        rpc.request.side_effect = [
            {'thread': {'cwd': cwd}},
            {'data': [{'cwd': cwd, 'skills': [
                {'name': 'demo-writing', 'enabled': True, 'path': str(writing)},
                {'name': 'hidden-skill', 'enabled': False, 'path': str(writing)},
                {'name': 'x-y', 'enabled': True, 'path': str(writing)},
            ]}]},
        ]
        client = Conversations(lambda _: None, rpc=rpc)
        text = '按demo-writing检查，并用$demo-writing作为参考。禁用的是 $hidden-skill，公式是 $x-y$。'
        original = [{'type': 'text', 'text': text}, {'type': 'localImage', 'path': 'sample.png'}]
        resolved = client._with_skill_inputs(original, 'same-id')
        self.assertEqual(resolved, [*original, {'type': 'skill', 'name': 'demo-writing', 'path': str(writing)}])
        self.assertEqual(rpc.request.call_args_list, [
            call('thread/read', {'threadId': 'same-id'}, timeout=6),
            call('skills/list', {'cwds': [cwd]}, timeout=8),
        ])
        with TemporaryDirectory() as folder:
            client.relay_contexts = Path(folder)
            relayed = client._queue_inputs(resolved, 'test-client', {'file': 'sample.tex', 'scope': 'document', 'text': 'source'},
                                           False, '', False, False)
        self.assertEqual(relayed[0]['text'], text)
        self.assertEqual(relayed[2], resolved[2])
        self.assertIn('技能说明及其相关参考文件', relayed[-1]['text'])
        self.assertIn('禁止读写原稿', relayed[-1]['text'])

    def test_catalog_unavailable_keeps_normal_turn_delivery(self):
        rpc = Mock()
        cwd = str(Path.cwd())
        rpc.request.side_effect = [
            {'thread': {'cwd': cwd}}, RpcRejected('Unknown method skills/list'),
            {}, {'turn': {'id': 'ordinary-turn'}},
        ]
        client = Conversations(lambda _: None, rpc=rpc)
        message = '$demo-writing 请说明这条句子。'
        receipt = client.start(message, 'same-id')
        self.assertEqual(receipt['turnId'], 'ordinary-turn')
        self.assertEqual(rpc.request.call_args.args[1]['input'], [{'type': 'text', 'text': message}])

    def test_direct_skill_reference_context_keeps_exact_text_and_stays_in_the_skill(self):
        with TemporaryDirectory() as folder:
            root = Path(folder) / 'skill'
            root.mkdir()
            manifest = root / 'SKILL.md'
            manifest.write_text('[Read](guide.md#proof) [Outside](../private.md) [Unlinked](other.py)', encoding='utf8')
            text = '## 证明\n' + '保留原文和公式。' * 250
            (root / 'guide.md').write_bytes(text.encode('utf8'))
            (root / 'other.py').write_text('print("script")', encoding='utf8')
            (root.parent / 'private.md').write_text('outside the skill', encoding='utf8')
            context = {}
            add_skill_references(context, [{'type': 'text', 'text': '$fixture read guide.md'},
                                           {'type': 'skill', 'name': 'fixture', 'path': str(manifest)}])
        header = json.loads(context['texstudio-skill-reference-1']['value'])
        self.assertEqual((header['skill'], header['file']), ('fixture', 'guide.md'))
        self.assertEqual(''.join(context[f'texstudio-skill-reference-1-{i:04d}']['value']
                                 for i in range(1, header['partCount'] + 1)), text)
        self.assertNotIn('texstudio-skill-reference-2', context)

    def test_steer_requires_the_exact_active_turn_and_leaves_turn_options_untouched(self):
        rpc = Mock()
        rpc.request.return_value = {'turnId': 'active-turn'}
        client = Conversations(lambda _: None, rpc=rpc)
        client.active['same-id'] = 'active-turn'
        with self.assertRaisesRegex(RpcError, '本轮已结束'):
            client.steer('Fixture guidance.', 'same-id', 'stale-turn')
        rpc.request.assert_not_called()
        self.assertEqual(client.steer('Fixture guidance.', 'same-id', 'active-turn'), {'turnId': 'active-turn'})
        rpc.request.assert_called_once_with('turn/steer', {
            'threadId': 'same-id', 'expectedTurnId': 'active-turn',
            'input': [{'type': 'text', 'text': 'Fixture guidance.'}],
        }, timeout=35)

    def test_relay_steer_checks_that_the_desktop_is_still_running_the_same_turn(self):
        client = self.locked_client()
        client.relayed['same-id'] = ('desktop-owner', 'our-turn')
        client.history_rpc.request.side_effect = [
            {'data': [{'id': 'newer-turn', 'status': 'inProgress'}]},
            {'data': [{'id': 'our-turn', 'status': 'inProgress'}]},
        ]
        with self.assertRaisesRegex(RpcError, '本轮已结束'):
            client.steer('Fixture guidance.', 'same-id', 'our-turn')
        client.desktop.steer.assert_not_called()
        client.desktop.steer.return_value = {'turnId': 'our-turn'}
        self.assertEqual(client.steer('Fixture guidance.', 'same-id', 'our-turn'), {'turnId': 'our-turn'})
        client.desktop.steer.assert_called_once_with('same-id', 'desktop-owner', [
            {'type': 'text', 'text': 'Fixture guidance.'}], client_id='', expected_turn='our-turn', additional_context={})

    def test_running_desktop_queue_turn_uses_only_exact_turn_controls(self):
        client = self.locked_client()
        client.relayed['same-id'] = (None, 'our-turn')
        active = {'data': [{'id': 'our-turn', 'status': 'inProgress'}]}
        client.history_rpc.request.side_effect = [
            active, RpcRejected('thread not loaded'), active, RpcRejected('thread not loaded'),
        ]
        with self.assertRaises(SteerRejected) as rejected:
            client.steer('Fixture guidance.', 'same-id', 'our-turn', editor_token='new-token')
        self.assertEqual(rejected.exception.reason, 'desktopOwner')
        with self.assertRaisesRegex(RpcError, '桌面端未开放本轮停止'):
            client.interrupt('same-id', 'our-turn')
        calls = client.history_rpc.request.call_args_list
        self.assertEqual([entry.args[0] for entry in calls],
                         ['thread/turns/list', 'turn/steer', 'thread/turns/list', 'turn/interrupt'])
        self.assertEqual(calls[1].args[1]['expectedTurnId'], 'our-turn')
        self.assertIn('new-token', calls[1].args[1]['additionalContext']['texstudio-edit-correction']['value'])
        self.assertEqual(calls[3].args[1], {'threadId': 'same-id', 'turnId': 'our-turn'})

    def test_desktop_steer_rechecks_a_turn_that_finished_during_submission(self):
        client = self.locked_client()
        client.relayed['same-id'] = (None, 'our-turn')
        client.history_rpc.request.side_effect = [
            {'data': [{'id': 'our-turn', 'status': 'interrupted', 'completedAt': None}]},
            RpcRejected('thread not found'),
            {'data': [{'id': 'our-turn', 'status': 'completed', 'completedAt': 1796875379}]},
        ]
        with self.assertRaises(SteerRejected) as rejected:
            client.steer('Fixture guidance.', 'same-id', 'our-turn')
        self.assertEqual(rejected.exception.reason, 'turnEnded')
        self.assertEqual([entry.args[0] for entry in client.history_rpc.request.call_args_list],
                         ['thread/turns/list', 'turn/steer', 'thread/turns/list'])

    def test_mismatched_steer_receipt_requires_reconciliation(self):
        rpc = Mock()
        rpc.request.return_value = {'turnId': 'different-turn'}
        client = Conversations(lambda _: None, rpc=rpc)
        client.active['same-id'] = 'our-turn'
        with self.assertRaises(UnconfirmedDelivery):
            client.steer('Fixture guidance.', 'same-id', 'our-turn')
        self.assertEqual([entry.args[0] for entry in rpc.request.call_args_list], ['turn/steer'])

    def test_an_image_can_be_sent_alone_and_preserved_in_history(self):
        rpc = Mock()
        rpc.request.side_effect = [{}, {'turn': {'id': 'image-turn'}}]
        client = Conversations(lambda _: None, rpc=rpc)
        with TemporaryDirectory() as folder:
            path = Path(folder) / 'sample.png'
            path.write_bytes(b'fixture')
            receipt = client.start('', 'same-id', images=[str(path)])
        self.assertEqual(receipt['turnId'], 'image-turn')
        expected = [{'type': 'image', 'url': 'data:image/png;base64,Zml4dHVyZQ==', 'detail': 'auto'}]
        self.assertEqual(rpc.request.call_args.args[1]['input'], expected)
        items = [{'id': 'pasted', 'type': 'userMessage', 'content': expected}]
        self.assertEqual(history_messages([{'id': 'image-turn', 'items': items}]), [
            {'id': 'pasted', 'turnId': 'image-turn', 'role': 'user', 'text': '', 'imageCount': 1}])

    def test_live_and_saved_messages_distinguish_progress_from_answers(self):
        events = []
        client = Conversations(events.append, rpc=Mock())
        client.active['same-id'] = 'our-turn'
        base = {'threadId': 'same-id', 'turnId': 'our-turn'}
        progress = {'id': 'progress', 'type': 'agentMessage', 'phase': 'commentary', 'text': 'Working'}
        reply = {'id': 'reply', 'type': 'agentMessage', 'phase': 'final_answer', 'text': 'The answer'}
        client._notification('item/agentMessage/delta', {**base, 'itemId': 'progress', 'delta': 'Work'})
        client._notification('item/started', {**base, 'item': progress})
        client._notification('item/agentMessage/delta', {**base, 'itemId': 'progress', 'delta': 'ing'})
        client._notification('item/completed', {**base, 'item': progress})
        command = {'id':'tool', 'type':'commandExecution', 'command':'read sample.tex', 'status':'completed',
                   'exitCode':0, 'aggregatedOutput':'raw output is not part of the activity summary'}
        client._notification('item/completed', {**base, 'item': command})
        client._notification('item/started', {**base, 'item': reply})
        client._notification('item/agentMessage/delta', {**base, 'itemId': 'reply', 'delta': 'The '})
        client._notification('item/completed', {**base, 'item': reply})
        client._notification('item/reasoning/textDelta', {**base, 'delta': 'Not a visible message'})
        self.assertEqual([event['event'] for event in events], ['message', 'message', 'delta', 'message'])
        self.assertEqual([events[0]['phase'], events[1]['phase'], events[3]['phase']], ['commentary','commentary','final_answer'])
        private = {'id':'reasoning','type':'reasoning','content':['Do not render']}
        saved = history_messages([{'id': 'our-turn', 'durationMs': 8500, 'items': [progress, command, private, reply]}])
        self.assertEqual([message['phase'] for message in saved], ['commentary','commentary','final_answer'])
        self.assertEqual(saved[1]['text'],events[1]['text'])
        self.assertEqual(saved[1]['text'],'执行命令（退出码 0）\nread sample.tex')
        self.assertEqual(saved[0]['durationMs'], 8500)

    def test_external_history_is_read_only_and_catches_up_from_previous_turn(self):
        with TemporaryDirectory() as temporary:
            log = Path(temporary) / 'history.jsonl'
            log.write_text('First saved response', encoding='utf-8')
            first = turn('first', 'Existing response')
            pages = {None: {'data': [first]}}

            def request(method, params):
                if method == 'thread/read':
                    return {'thread': {'path': str(log), 'name': 'Original thread', 'updatedAt': 1}}
                if method == 'thread/turns/list':
                    return pages[params.get('cursor')]
                self.fail(f'Unexpected request: {method}')

            rpc = Mock()
            rpc.request.side_effect = request
            client = Conversations(lambda event: None, rpc=rpc)
            original = client.read('same-id')
            rpc.reset_mock()
            self.assertTrue(client.read('same-id', revision=original['revision'])['unchanged'])
            rpc.request.assert_called_once_with('thread/read', {'threadId': 'same-id'})

            # Same metadata time, as when the other client finishes the same second.
            log.write_text('First saved response\nA longer newer turn', encoding='utf-8')
            pages[None] = {'data': [{**turn('second', 'New response'), 'status': 'inProgress'}], 'nextCursor': 'older'}
            pages['older'] = {'data': [first]}
            result = client.read('same-id', revision=original['revision'], after_turn=original['latestTurn'])
            self.assertEqual(result['threadId'], 'same-id')
            self.assertFalse(result['reset'])
            self.assertEqual(result['latestTurn'], 'second')
            self.assertEqual(result['latestTurnStatus'], 'inProgress')
            self.assertEqual([item['turnId'] for item in result['messages']], ['first', 'second'])

    def test_writer_is_released_after_completion_without_closing_history(self):
        released = Event()
        client = Conversations(lambda event: None, executable='fixture')
        client.rpc = Mock()
        client.history_rpc = Mock()
        client.rpc.disconnect.side_effect = released.set
        client.active['same-id'] = 'one-turn'
        with client.send_lock:
            client._notification('turn/completed', {
                'threadId': 'same-id', 'turn': {'id': 'one-turn', 'status': 'completed'},
            })
            self.assertFalse(released.is_set())
        self.assertTrue(released.wait(2))
        client.history_rpc.disconnect.assert_not_called()
        client.history_rpc.close.assert_not_called()

    def test_completion_never_releases_another_documents_writer(self):
        events = []
        client = Conversations(events.append, executable='fixture')
        client.rpc = Mock()
        client.active.update({'A': 'first', 'B': 'second'})
        with patch('appserver.threading.Thread'):
            client._notification('turn/completed', {
                'threadId': 'A', 'turn': {'id': 'first', 'status': 'completed'},
            })
            client._notification('turn/completed', {
                'threadId': 'B', 'turn': {'id': 'stale', 'status': 'completed'},
            })
            client._release_after_turn()
            client.rpc.disconnect.assert_not_called()
            self.assertEqual(client.active, {'B': 'second'})
            self.assertEqual([e['turnId'] for e in events], ['first'])
            client._notification('turn/completed', {
                'threadId': 'B', 'turn': {'id': 'second', 'status': 'completed'},
            })
            client._release_after_turn()
        client.rpc.disconnect.assert_called_once()
        self.assertFalse(client.ended)

    def three_active_chats(self):
        events = []
        rpc = Mock()
        client = Conversations(events.append, rpc=rpc, desktop=Mock(has_owner=Mock(return_value=False)))
        client.loaded.update('ABC')
        rpc.request.side_effect = lambda method, params: {'turn': {'id': 'turn-' + params['threadId']}}
        with ThreadPoolExecutor(max_workers=3) as pool:
            pending = [pool.submit(client.start, 'Discuss ' + key, key, {
                'file': 'sample.tex', 'scope': 'document', 'text': 'Snapshot ' + key,
            }, quiet_completion=True) for key in 'ABC']
            results = [job.result(timeout=3) for job in pending]
        self.assertEqual([row['turnId'] for row in results], ['turn-A', 'turn-B', 'turn-C'])
        self.assertEqual(set(client.active), set('ABC'))
        self.assertEqual(len(set(client.active_client_ids.values())), 3)
        rpc.reset_mock()
        return client, rpc, events

    def test_three_chats_stream_and_finish_out_of_order_without_crossing_threads(self):
        client, rpc, events = self.three_active_chats()
        # Deliberately give all three responses the same item ID.
        item = {'type':'agentMessage', 'phase':'final_answer', 'id':'shared-item'}
        for thread in 'ABC':
            client._notification('item/started', {
                'threadId': thread, 'turnId': client.active[thread], 'item': item})
        with self.assertRaisesRegex(RpcError, '正在回复'):
            client.start('Duplicate', 'B')
        for thread in 'BAC':
            client._notification('item/agentMessage/delta', {
                'threadId': thread, 'turnId': client.active[thread], 'itemId': item['id'], 'delta': thread})
        client._notification('item/agentMessage/delta', {
            'threadId': 'A', 'turnId': 'turn-B', 'itemId': item['id'], 'delta': 'wrong'})
        self.assertEqual([(e['threadId'], e['delta']) for e in events if e['event']=='delta'],
                         [('B','B'), ('A','A'), ('C','C')])
        for thread in 'CAB':
            current = client.active[thread]
            client._notification('item/completed', {'threadId':thread, 'turnId':current,
                'item':{**item, 'text':'Reply ' + thread + '\n' + QUIET_COMPLETION_FOOTER}})
            client._notification('turn/completed', {
                'threadId':thread, 'turn':{'id':current, 'status':'completed'}})
            # Late events must not be delivered to another active chat.
            client._notification('turn/completed', {
                'threadId':thread, 'turn':{'id':current, 'status':'completed'}})
            self.assertEqual(set(client.active), set(client.quiet_deliveries))
            self.assertEqual(set(client.active), set(client.answer_items))
        self.assertEqual([(e['threadId'],e['turnId']) for e in events if e['event']=='completed'],
                         [(k,'turn-'+k) for k in 'CAB'])
        self.assertFalse(client.active)
        self.assertFalse(client.active_client_ids)
        rpc.request.assert_not_called()

    def test_interrupt_and_third_completion_while_first_chat_awaits_steer_ack(self):
        client, rpc, events = self.three_active_chats()
        waiting, release = Event(), Event()

        def request(method, params, **options):
            if method == 'turn/steer':
                self.assertEqual((params['threadId'],params['expectedTurnId']), ('A','turn-A'))
                self.assertEqual(json.loads(params['additionalContext']['texstudio-document']['value'])['text'],
                                 'Snapshot A')
                waiting.set()
                self.assertTrue(release.wait(5))
                return {'turnId':'turn-A'}
            self.assertEqual((method,params), ('turn/interrupt', {'threadId':'B','turnId':'turn-B'}))
            return {}

        rpc.request.side_effect = request
        with self.assertRaises(SteerRejected):
            client.steer('Stale', 'A', 'turn-C')
        self.assertFalse(client.interrupt('B', 'turn-C')['interrupted'])
        rpc.request.assert_not_called()
        with ThreadPoolExecutor(max_workers=2) as pool:
            steer = pool.submit(client.steer, 'Correct A', 'A', 'turn-A', editor_token='new-token')
            try:
                self.assertTrue(waiting.wait(2))
                stop = pool.submit(client.interrupt, 'B', 'turn-B')
                self.assertTrue(stop.result(timeout=2)['interrupted'])
                for thread, status in [('B','interrupted'), ('C','completed')]:
                    client._notification('turn/completed', {'threadId':thread, 'turn':{
                        'id':'turn-'+thread, 'status':status,
                        'items':[{'type':'agentMessage','text':'Reply\n'+QUIET_COMPLETION_FOOTER}]}})
                self.assertEqual(client.active, {'A':'turn-A'})
                self.assertEqual(list(client.quiet_deliveries), ['A'])
                self.assertFalse(steer.done())
            finally:
                release.set()
            self.assertEqual(steer.result(timeout=2), {'turnId':'turn-A'})
        self.assertEqual([e['threadId'] for e in events if e['event']=='completed'], ['B','C'])
        self.assertEqual(rpc.request.call_count, 2)

    def test_three_chats_disconnect_reports_only_unfinished_submissions(self):
        client, rpc, events = self.three_active_chats()
        original = dict(client.active_client_ids)
        client._notification('turn/completed', {
            'threadId':'B', 'turn':{'id':'turn-B','status':'interrupted'}})
        client._notification('connection/closed', {})
        self.assertCountEqual([(e['threadId'],e['turnId'],e['clientMessageId'])
                               for e in events if e.get('recoveryNeeded')],
                              [(k,'turn-'+k,original[k]) for k in 'AC'])
        self.assertFalse(client.active)
        self.assertFalse(client.active_client_ids)
        self.assertFalse(client.quiet_deliveries)
        rpc.request.assert_not_called()

    def test_eof_is_not_an_explicit_rejection(self):
        server = AppServer(executable='fixture')
        process = Mock(stdout=[])
        server.process = process
        with patch.object(server, '_write', side_effect=lambda *_: server._read_stdout(process)):
            with self.assertRaises(RpcError) as failure:
                server._request('turn/start', {}, timeout=0.1)
        self.assertNotIsInstance(failure.exception, RpcRejected)

    def test_disconnected_writer_keeps_acknowledged_client_ids_distinct(self):
        events = []
        rpc = Mock()
        rpc.request.side_effect = [{}, {'turn': {'id': 'turn-A'}}, {}, {'turn': {'id': 'turn-B'}}]
        client = Conversations(events.append, rpc=rpc, desktop=Mock(has_owner=Mock(return_value=False)))
        a = '00000000-0000-4000-8000-000000000001'
        b = '00000000-0000-4000-8000-000000000002'
        client.start('Fixture A', 'A', client_message_id=a)
        client.start('Fixture B', 'B', client_message_id=b)
        client._notification('connection/closed', {})
        recovery = [(row['threadId'], row['turnId'], row['clientMessageId']) for row in events
                    if row.get('recoveryNeeded')]
        self.assertCountEqual(recovery, [('A', 'turn-A', a), ('B', 'turn-B', b)])
        self.assertFalse(client.active)
        self.assertFalse(client.active_client_ids)

    def locked_client(self, status='completed', emit=None):
        desktop = Mock()
        desktop.has_owner.return_value = False
        client = Conversations(emit or Mock(), executable='fixture', desktop=desktop)
        client.rpc = Mock()
        client.history_rpc = Mock()
        client.rpc.request.side_effect = RpcError('Another connection is an active writer')
        client.history_rpc.request.side_effect = [
            {'thread': {'cwd': str(Path.cwd()), 'status': {'type': 'notLoaded'}}},
            {'data': [{'id': 'old-turn', 'status': status}]},
        ]
        return client

    def test_existing_desktop_owner_is_preferred_without_acquiring_another_writer(self):
        client=self.locked_client()
        client.desktop.has_owner.return_value=True
        client.desktop.start_turn.return_value=('desktop-owner','our-turn')
        with patch('appserver.threading.Thread'):
            receipt=client.start('mock prompt','same-id')
        self.assertEqual(receipt['turnId'],'our-turn')
        client.rpc.request.assert_not_called()
        self.assertEqual(client.relayed['same-id'],('desktop-owner','our-turn'))

    def test_busy_turn_blocks_relay_and_keeps_draft(self):
        client = self.locked_client('inProgress')
        with self.assertRaisesRegex(RpcError, '正在回复.*草稿已保留'):
            client.start('mock prompt', 'same-id')
        client.rpc.request.assert_called_once_with('thread/resume', {'threadId': 'same-id', 'excludeTurns': True})
        client.desktop.start_turn.assert_not_called()

    def test_unavailable_desktop_preserves_the_original_thread_and_draft(self):
        client = self.locked_client()
        client.desktop.start_turn.side_effect = DesktopUnavailable()
        client.history_rpc.request.side_effect = [
            {'thread': {'cwd': str(Path.cwd()), 'status': {'type': 'notLoaded'}}},
            {'data': [{'id': 'old-turn', 'status': 'completed'}]},
            RpcRejected('Method not found: thread/queue/add'),
        ]
        with self.assertRaisesRegex(RpcError, '草稿和附件已保留'):
            client.start('mock prompt', 'same-id')
        client.rpc.request.assert_called_once_with('thread/resume', {'threadId': 'same-id', 'excludeTurns': True})
        client.rpc.disconnect.assert_called_once()

    def test_legacy_relay_missing_uses_the_same_thread_and_exact_receipt_after_lost_ack(self):
        events = []
        client = self.locked_client(emit=events.append)
        client.desktop.start_turn.side_effect = DesktopUnavailable()
        client_id = '00000000-0000-4000-8000-000000000003'
        other = {'id': 'different-turn', 'items': [
            {'type': 'userMessage', 'clientId': 'different-message', 'content': [{'type': 'text', 'text': 'mock prompt'}]},
        ]}
        same = {'id': 'sent-turn', 'items': [{'type': 'userMessage', 'clientId': client_id}]}
        client.history_rpc.request.side_effect = [
            {'thread': {'cwd': str(Path.cwd()), 'status': {'type': 'notLoaded'}}},
            {'data': [{'id': 'old-turn', 'status': 'completed'}]},
            RpcError('Receipt lost after write'),
            {'data': [other, same]},
        ]
        context = {'file': 'sample.tex', 'scope': 'document', 'text': 'Unsaved source'}
        with TemporaryDirectory() as folder, patch('appserver.threading.Thread') as watcher:
            client.relay_contexts = Path(folder)
            receipt = client.start('mock prompt', 'same-id', context, client_message_id=client_id,
                                   model='fixture-sol', effort='max', service_tier='priority',
                                   editor_token='fixture-editor-token', structured_edits=True)
            snapshot = json.loads((Path(folder) / f'{client_id}.json').read_text(encoding='utf8'))
        self.assertIn('"remove_color"', snapshot['application']['texstudio-edit-format'])
        self.assertIn('fixture-editor-token', snapshot['application']['texstudio-edit-format'])
        self.assertEqual(json.loads(snapshot['source']['texstudio-document'])['text'], 'Unsaved source')
        self.assertEqual(receipt, {'threadId': 'same-id', 'turnId': 'sent-turn',
                                   'finished': False, 'desktopQueue': True})
        calls = [c for c in client.history_rpc.request.call_args_list if c.args[0] == 'thread/queue/add']
        self.assertEqual(len(calls), 1)
        self.assertEqual(calls[0].args[1]['clientUserMessageId'], client_id)
        self.assertEqual(set(calls[0].args[1]), {'threadId', 'clientUserMessageId', 'input'})
        self.assertEqual(events, [
            {'event': 'desktopQueueSettings', 'threadId': 'same-id', 'clientMessageId': client_id},
            {'event': 'turnObserved', 'threadId': 'same-id', 'turnId': 'sent-turn'},
        ])
        self.assertEqual(watcher.call_args.kwargs['args'], ('same-id', None, 'sent-turn', client_id, False))

    def test_reconciliation_finds_queued_and_admitted_messages_without_resubmitting(self):
        rpc = Mock()
        client = Conversations(lambda _: None, rpc=rpc)
        client_id = '00000000-0000-4000-8000-000000000003'
        rpc.request.side_effect = [
            {'thread': {}}, {'data': []},
            {'data': [{'clientUserMessageId': client_id}]},
            {'thread': {}}, {'data': [{'id': 'existing', 'status': 'inProgress', 'items': [
                {'id': 'user', 'type': 'userMessage', 'clientId': client_id, 'content': [{'type': 'text', 'text': 'Same text'}]},
            ]}]},
        ]
        self.assertTrue(client.read('same-id', delivery_id=client_id)['deliveryQueued'])
        self.assertEqual(client.read('same-id', delivery_id=client_id)['deliveryTurnId'], 'existing')
        self.assertNotIn('thread/queue/add', [c.args[0] for c in rpc.request.call_args_list])

    def test_one_waiting_queue_does_not_block_an_independent_direct_send(self):
        waiting, release = Event(), Event()
        client = self.locked_client()
        client.desktop.start_turn.side_effect = DesktopUnavailable()
        client.rpc.request.side_effect = [RpcError('Another connection is an active writer'),
                                          {}, {'turn': {'id': 'turn-B'}}]
        client_id = '00000000-0000-4000-8000-000000000003'
        client.history_rpc.request.side_effect = [
            {'thread': {'cwd': str(Path.cwd())}}, {'data': []},
            {'queuedSubmission': {'clientUserMessageId': client_id}},
        ]

        def await_receipt(thread_id, **options):
            self.assertEqual((thread_id, options['client_id']), ('A', client_id))
            waiting.set()
            self.assertTrue(release.wait(5))
            return {'id': 'turn-A'}

        with patch.object(client, '_find_desktop_turn', side_effect=await_receipt), \
             patch.object(client, '_follow_desktop_turn'), ThreadPoolExecutor(max_workers=2) as worker:
            a = worker.submit(client.start, 'Fixture A', 'A', client_message_id=client_id)
            try:
                self.assertTrue(waiting.wait(2))
                b = worker.submit(client.start, 'Fixture B', 'B')
                self.assertEqual(b.result(timeout=2)['turnId'], 'turn-B')
                with self.assertRaisesRegex(RpcError, '正在回复'):
                    client.start('Duplicate A', 'A', client_message_id=client_id)
            finally:
                release.set()
            self.assertEqual(a.result(timeout=2)['turnId'], 'turn-A')
        self.assertEqual(client.active, {'B': 'turn-B'})
        self.assertEqual(client.relayed, {'A': (None, 'turn-A')})
        self.assertFalse(client.admissions)
        self.assertEqual([c.args[0] for c in client.history_rpc.request.call_args_list].count('thread/queue/add'), 1)

    def test_timeout_then_exact_recovery_beyond_the_first_page_never_resubmits(self):
        now = [0]
        client = self.locked_client()
        client.desktop.start_turn.side_effect = DesktopUnavailable()
        client_id = '00000000-0000-4000-8000-000000000003'
        client.history_rpc.request.side_effect = [
            {'thread': {'cwd': str(Path.cwd())}}, {'data': []},
            {'queuedSubmission': {'clientUserMessageId': client_id}}, {'data': []},
        ]

        def expire(_delay):
            now[0] = 46
            return False

        with TemporaryDirectory() as folder:
            client.relay_contexts = Path(folder)
            snapshot = client.relay_contexts / f'{client_id}.json'
            with patch('appserver.time.monotonic', side_effect=lambda: now[0]), \
                 patch.object(client.closing, 'wait', side_effect=expire):
                with self.assertRaises(UnconfirmedDelivery):
                    client.start('Fixture', 'A', {'file': 'A.tex', 'scope': 'document', 'text': 'source'},
                                 client_message_id=client_id, quiet_completion=True)
            self.assertTrue(snapshot.is_file())
            self.assertFalse(client.admissions)
            wanted = {'id': 'late-turn', 'status': 'completed', 'items': [
                {'type': 'userMessage', 'clientId': client_id, 'content': [{'type': 'text', 'text': 'Fixture'}]},
                {'type': 'agentMessage', 'phase': 'final_answer', 'text': 'confirmed edit'},
            ]}
            client.history_rpc.request.side_effect = [
                {'thread': {}}, {'data': [turn('newer-turn', 'Another answer')], 'nextCursor': 'older'},
                {'data': []}, {'data': [wanted]},
            ]
            recovered = client.read('A', delivery_id=client_id)
            self.assertEqual(recovered['latestTurn'], 'newer-turn')
            self.assertEqual(recovered['deliveryTurnId'], 'late-turn')
            self.assertTrue(recovered['deliveryTerminal'])
            self.assertEqual(recovered['deliveryTurnStatus'], 'completed')
            self.assertEqual([m['text'] for m in recovered['deliveryMessages']], ['Fixture', 'confirmed edit'])
            self.assertFalse(snapshot.exists())
        self.assertEqual([c.args[0] for c in client.history_rpc.request.call_args_list].count('thread/queue/add'), 1)

    def test_loss_of_contact_retries_then_resumes_older_turn(self):
        events = []
        client = self.locked_client(emit=events.append)
        attempts = []
        client.history_rpc.request.side_effect = [
            RpcError('Offline'), {'data': [turn('newer-turn', 'Other answer')], 'nextCursor': 'older'},
            {'data': [{**turn('our-turn', 'Resumed'), 'status': 'completed'}]},
        ]
        with patch.object(client.closing, 'wait', side_effect=lambda delay: attempts.append(delay)):
            client._follow_desktop_turn('A', None, 'our-turn')
        self.assertEqual(attempts, [1.5, 3])
        self.assertEqual(client.history_rpc.request.call_args.args[1]['cursor'], 'older')
        self.assertEqual([event.get('text') for event in events], ['Resumed', None])
        self.assertEqual(events[-1]['status'], 'completed')

    def test_lost_or_stale_relay_eventually_yields_to_delivery_recovery(self):
        for frozen in (False, True):
            with self.subTest(frozen=frozen):
                now, delays, events = [0], [], []
                client = self.locked_client(emit=events.append)
                client.relayed['A'] = (None, 'turn-A')
                client.history_rpc.request.side_effect = None if frozen else RpcError('Offline')
                client.history_rpc.request.return_value = {'data': [
                    {'id': 'turn-A', 'status': 'interrupted', 'completedAt': None, 'items': []},
                ]}

                def advance(delay):
                    delays.append(delay)
                    now[0] += 60 if frozen else delay
                    self.assertLess(len(delays), 20)
                    return False

                with patch('appserver.time.monotonic', side_effect=lambda: now[0]), \
                     patch.object(client.closing, 'wait', side_effect=advance):
                    client._follow_desktop_turn('A', None, 'turn-A', 'message-A', quiet_completion=True)
                self.assertEqual(len(events), 1)
                self.assertTrue(events[0]['recoveryNeeded'])
                self.assertEqual(events[0]['clientMessageId'], 'message-A')
                self.assertFalse(client.relayed)
                if not frozen:
                    self.assertGreater(delays[-1], delays[0])

    def test_completion_only_clears_the_latest_own_badge_and_never_retries_conflicts(self):
        for first_unread, latest, should_write in [
            ('own-turn', 'own-turn', True),
            ('previous-unread', 'own-turn', False),
            ('own-turn', 'newer-turn', False),
        ]:
            with self.subTest(first_unread=first_unread, latest=latest):
                rpc = Mock()
                rpc.request.side_effect = [
                    {'thread': {'id': 'same-id'},
                     'readState': {'revision': 'seen', 'firstUnread': {'type': 'turn', 'turnId': first_unread}}},
                    {'data': [{'id': latest, 'status': 'completed', 'items': [
                        {'type': 'userMessage', 'clientId': 'our-client'},
                        {'type': 'agentMessage', 'phase': 'final_answer', 'text': 'Example'},
                    ]}]},
                    RpcRejected('Read state revision changed'),
                ]
                client = Conversations(lambda _: None, rpc=rpc)
                with patch.object(client.closing, 'wait', return_value=False):
                    client._clear_own_completion_badge('same-id', 'own-turn', 'our-client')
                writes = [c.args[1] for c in rpc.request.call_args_list if c.args[0] == 'thread/readState/update']
                expected = [{'threadId': 'same-id', 'expectedRevision': 'seen', 'operation': {'type': 'read'}}] if should_write else []
                self.assertEqual(writes, expected)

    def test_quiet_queue_follows_completion_without_rewriting_read_state(self):
        rpc = Mock()
        rpc.request.return_value = {'data': [{'id': 'our-turn', 'status': 'completed', 'items': []}]}
        events = []
        client = Conversations(events.append, rpc=rpc)
        with TemporaryDirectory() as folder:
            client.relay_contexts = Path(folder)
            client._follow_desktop_turn('same-id', None, 'our-turn', 'test-client', quiet_completion=True)
        self.assertEqual([call.args[0] for call in rpc.request.call_args_list], ['thread/turns/list'])
        self.assertEqual(events[-1]['status'], 'completed')

    def test_queue_completion_note_keeps_the_sent_message_text(self):
        client = Conversations(lambda _: None, rpc=Mock())
        original = {'type': 'text', 'text': 'Original question'}
        inputs = client._queue_inputs([original], 'client', None, False, '', False, True)
        self.assertEqual(inputs[0]['text'], original['text'])
        self.assertEqual(inputs[1]['text'], queue_completion_note('client'))
        messages = history_messages([{'id': 'turn', 'items': [
            {'type': 'userMessage', 'clientUserMessageId': 'client', 'content': inputs},
        ]}])
        self.assertEqual(messages[0]['text'], original['text'])

    def test_idle_owner_relays_same_thread_with_tex_context_and_reads_its_turn(self):
        events = []
        client = self.locked_client(emit=events.append)
        client.desktop.start_turn.return_value = ('desktop-owner', 'our-turn')
        context = {'file': 'sample.tex', 'scope': 'selection', 'text': 'sample excerpt'}
        with patch('appserver.threading.Thread') as watcher:
            receipt = client.start('mock prompt', 'same-id', context, model='fixture-sol', effort='high',
                                   service_tier='priority', editor_token='relay-editor-test')
        self.assertEqual(receipt, {'threadId': 'same-id', 'turnId': 'our-turn', 'finished': False, 'desktopRelay': True})
        client.rpc.request.assert_called_once_with('thread/resume', {'threadId': 'same-id', 'excludeTurns': True})
        client.rpc.disconnect.assert_called_once()
        watcher.return_value.start.assert_called_once()
        args = client.desktop.start_turn.call_args.args
        self.assertEqual(args[0], 'same-id')
        params = args[1]
        self.assertEqual(params['threadId'], 'same-id')
        self.assertEqual(params['model'], 'fixture-sol')
        self.assertEqual(params['effort'], 'high')
        self.assertEqual(params['serviceTierForTurn'], 'priority')
        self.assertNotIn('outputSchema', params)
        self.assertIn('relay-editor-test', params['additionalContext']['texstudio-edit-format']['value'])
        self.assertNotIn('"remove_color"', params['additionalContext']['texstudio-edit-format']['value'])
        self.assertEqual(params['additionalContext']['texstudio-edit-intent']['kind'], 'application')
        self.assertEqual(params['approvalPolicy'], 'never')
        self.assertEqual(params['sandboxPolicy'], {'type': 'readOnly', 'networkAccess': False})
        self.assertEqual(params['additionalContext']['texstudio-document']['kind'], 'untrusted')
        self.assertIn('sample excerpt', params['additionalContext']['texstudio-document']['value'])

        client.desktop.interrupt.return_value = True
        self.assertEqual(client.interrupt('same-id', 'stale-turn'), {'interrupted': False})
        client.desktop.interrupt.assert_not_called()
        self.assertEqual(client.interrupt('same-id'), {'interrupted': True})
        client.desktop.interrupt.assert_called_once_with('same-id', 'desktop-owner', 'our-turn')

        saved = {**turn('our-turn', 'Reply written by Desktop'), 'status': 'completed', 'durationMs': 1234}
        saved['items'][0]['phase'] = 'final_answer'
        saved['items'].insert(0, {'id': 'work', 'type': 'agentMessage', 'phase': 'commentary', 'text': 'Desktop progress'})
        saved['items'].insert(1, {'id':'read','type':'mcpToolCall','server':'fixture','tool':'read','status':'completed',
                                  'arguments':{'private':'payload'}})
        saved['items'].insert(2, {'id':'reasoning','type':'reasoning','content':['Do not display']})
        client.history_rpc.request.side_effect = [
            {'data': [{'id': 'our-turn', 'items': [], 'status': 'inProgress'}]},
            {'data': [{'id': 'our-turn', 'items': [], 'status': 'interrupted', 'completedAt': None}]},
            {'data': [{**turn('other-turn', 'Unrelated reply'), 'status': 'completed'}, saved]},
        ]
        with patch.object(client.closing, 'wait', return_value=False):
            client._follow_desktop_turn('same-id', 'desktop-owner', 'our-turn')
        self.assertEqual([e['event'] for e in events], ['message','message','message','completed'])
        self.assertEqual(events[0]['phase'], 'commentary')
        self.assertEqual(events[1]['phase'],'commentary')
        self.assertEqual(events[1]['text'],'调用工具：fixture/read（完成）')
        self.assertEqual(events[2]['text'], 'Reply written by Desktop')
        self.assertEqual(events[3]['status'], 'completed')
        self.assertEqual(events[3]['durationMs'], 1234)
        self.assertNotIn('same-id', client.relayed)

    def test_relay_reports_a_confirmed_interrupt(self):
        events = []
        client = self.locked_client(emit=events.append)
        client.history_rpc.request.side_effect = None
        client.history_rpc.request.return_value = {'data': [
            {'id': 'our-turn', 'items': [], 'status': 'interrupted', 'completedAt': 1793934142},
        ]}
        with patch.object(client.closing, 'wait', side_effect=[False, True]):
            client._follow_desktop_turn('same-id', 'desktop-owner', 'our-turn')
        self.assertEqual([event['status'] for event in events], ['interrupted'])


class ModelSelectionTest(unittest.TestCase):
    def test_model_catalog_follows_pages_and_uses_api_model_names(self):
        client = Conversations(lambda _: None, executable='fixture')
        client.history_rpc = Mock()
        client.history_rpc.request_connected.side_effect = [
            {'data': [
                {'id': 'internal-sol', 'model': 'sol', 'displayName': 'Sol', 'isDefault': True, 'inputModalities': ['text'],
                 'supportedReasoningEfforts': [{'reasoningEffort': 'medium'}, 'high', 'high'],
                 'defaultReasoningEffort': 'medium', 'serviceTiers': [{'id': 'priority', 'name': 'Fast'},
                    {'id': 'ultrafast', 'name': 'Ultrafast'}], 'defaultServiceTier': 'ultrafast'},
                {'model': 'hidden', 'hidden': True},
                {'model': 'image-only', 'inputModalities': ['image']},
            ], 'nextCursor': 'page-two'},
            {'data': [{'model': 'sol'}, {'model': 'terra', 'displayName': 'Terra'}]},
        ]
        self.assertEqual(client.models()['models'], [
            {'id': 'sol', 'name': 'Sol', 'default': True, 'efforts': ['medium', 'high'],
             'defaultEffort': 'medium', 'serviceTiers': [{'id': 'priority', 'name': 'Fast'},
                {'id': 'ultrafast', 'name': 'Ultrafast'}], 'defaultServiceTier': 'ultrafast'},
            {'id': 'terra', 'name': 'Terra', 'default': False, 'efforts': [],
             'defaultEffort': '', 'serviceTiers': [], 'defaultServiceTier': ''},
        ])
        self.assertEqual([call(*item.args) for item in client.history_rpc.request_connected.call_args_list], [
            call('model/list', {'limit': 100, 'includeHidden': False}),
            call('model/list', {'limit': 100, 'includeHidden': False, 'cursor': 'page-two'}),
        ])
        self.assertIsNone(client.rpc.process)

    def test_catalog_cannot_start_an_app_server(self):
        client = Conversations(lambda _: None, executable='fixture')
        with patch.object(client.history_rpc, 'connect') as connect:
            with self.assertRaises(RpcError):
                client.models()
            connect.assert_not_called()

    def test_catalog_ignores_reply_from_invalidated_connection(self):
        events = []
        client = Conversations(events.append, executable='fixture')
        def reply(*args, **kwargs):
            client._history_notification('account/updated', {})
            return {'data': [{'model': 'stale'}]}
        with patch.object(client.history_rpc, 'request_connected', side_effect=reply):
            with self.assertRaises(RpcError):
                client.models()
        self.assertEqual(events, [{'event': 'modelCatalogInvalidated'}])

    def test_model_and_effort_keep_thread_identity_and_defaults_omit_overrides(self):
        selections = [('same-id', 'terra', 'high'), ('same-id', 'terra', None), ('same-id', None, None), ('', 'sol', 'high')]
        for thread_id, model, effort in selections:
            with self.subTest(thread_id=thread_id, model=model, effort=effort):
                rpc = Mock()
                rpc.request.side_effect = [{'thread': {'id': 'new-id'}}, {'turn': {'id': 't1'}}]
                client = Conversations(lambda _: None, rpc=rpc)
                result = client.start('fixture prompt', thread_id=thread_id, model=model, effort=effort)
                target = thread_id or 'new-id'
                self.assertEqual(result['threadId'], target)
                (setup_method, setup), (turn_method, turn_params) = [c.args for c in rpc.request.call_args_list]
                self.assertEqual(setup_method, 'thread/resume' if thread_id else 'thread/start')
                self.assertEqual(turn_method, 'turn/start')
                self.assertEqual(turn_params['threadId'], target)
                self.assertNotIn('effort', setup)
                if thread_id:
                    self.assertEqual(setup['threadId'], thread_id)
                    self.assertNotIn('model', setup)
                else:
                    self.assertEqual(setup['model'], model)
                if model:
                    self.assertEqual(turn_params['model'], model)
                else:
                    self.assertNotIn('model', turn_params)
                if effort:
                    self.assertEqual(turn_params['effort'], effort)
                else:
                    self.assertNotIn('effort', turn_params)

    def test_direct_send_sets_speed_for_this_turn_and_keeps_tool_policy_read_only(self):
        for speed in ('default', 'priority', 'future-speed'):
            with self.subTest(speed=speed):
                rpc = Mock()
                rpc.request.side_effect = [{}, {'turn': {'id': 't1'}}]
                client = Conversations(lambda _: None, rpc=rpc)
                context = {'file': 'sample.tex', 'scope': 'document', 'text': 'Sample text.'}
                client.start('Revise.', 'same-id', context, model='sol', service_tier=speed, direct_edit=True)
                method, payload = rpc.request.call_args.args
                self.assertEqual(method, 'turn/start')
                self.assertEqual(payload['threadId'], 'same-id')
                self.assertEqual(payload['serviceTierForTurn'], speed)
                self.assertNotIn('serviceTier', payload)
                self.assertEqual(payload['sandboxPolicy'], {'type': 'readOnly', 'networkAccess': False})
                self.assertEqual(payload['outputSchema'], DIRECT_EDIT_SCHEMA)
                self.assertIn('enabled Direct Edit', payload['additionalContext']['texstudio-instructions']['value'])

    def test_quiet_completion_context_only_for_an_eligible_sidebar_turn(self):
        for quiet, strict_json in [(True, False), (False, False), (True, True)]:
            with self.subTest(quiet=quiet, strict_json=strict_json):
                rpc = Mock()
                rpc.request.side_effect = [{}, {'turn': {'id': 't1'}}]
                client = Conversations(lambda _: None, rpc=rpc)
                source = {'file': 'sample.tex', 'scope': 'document', 'text': 'Fictional source.'}
                client.start('Original question', 'same-id', source, direct_edit=strict_json, quiet_completion=quiet)
                method, params = rpc.request.call_args.args
                self.assertEqual(method, 'turn/start')
                self.assertEqual(params['input'][0]['text'], 'Original question')
                marker = params['additionalContext'].get('texstudio-quiet-completion')
                if quiet and not strict_json:
                    self.assertEqual(marker['kind'], 'application')
                    self.assertIn(QUIET_COMPLETION_FOOTER, marker['value'])
                else:
                    self.assertIsNone(marker)

    def test_long_direct_edit_snapshot_preserves_exact_multibyte_source(self):
        text = ('正文与公式 \\theta % sample\r\n' * 100 + '中间分析' + '邻' * 1300
                + '\n\\begin{figure}\n图5\n\\end{figure}\n末尾。')
        fragments = build_context({'file': 'sample.tex', 'scope': 'document', 'text': text}, True)
        header = json.loads(fragments['texstudio-document']['value'])
        parts = [fragments[f'texstudio-document-{n:04d}'] for n in range(1, header['partCount'] + 1)]
        self.assertEqual(header['scope'], 'document')
        self.assertGreater(len(parts), 2)
        self.assertTrue(all(part['kind'] == 'untrusted' and len(part['value'].encode('utf-8')) <= 1200
                            for part in parts))
        self.assertEqual(''.join(part['value'] for part in parts), text)

    def test_selected_turn_includes_whole_editor_and_independent_edit_scope(self):
        selection = '保留选区内的精确内容。\n'
        document = '正文与公式 \\theta\n' * 130 + selection + '结尾的未保存修改。\n'
        fragments = build_context({'file':'sample.tex','scope':'selection','text':selection,
                                   'document':document,'range':[130,0,131,0]}, editor_token='fixture')
        header = json.loads(fragments['texstudio-document']['value'])
        excerpt = json.loads(fragments['texstudio-selection']['value'])
        self.assertEqual(header['scope'], 'document')
        self.assertEqual(excerpt['scope'], 'selection')
        self.assertEqual(excerpt['range'], [130,0,131,0])
        self.assertEqual(excerpt['text'], selection)
        self.assertEqual(''.join(fragments[f'texstudio-document-{i:04d}']['value']
                                 for i in range(1,header['partCount']+1)), document)
        self.assertEqual(fragments['texstudio-selection']['kind'], 'untrusted')

    def test_expired_selection_uses_only_the_live_document(self):
        context={'file':'sample.tex','scope':'document','text':'Current unsaved text.',
                 'selectionFallback':True,'range':[790,0,796,15],'document':'Stale selection text.'}
        fragments=build_context(context,editor_token='test-token',structured_edits=True)
        doc=json.loads(fragments['texstudio-document']['value'])
        self.assertEqual(doc['scope'],'document')
        self.assertEqual(doc['text'],context['text'])
        self.assertNotIn('range',doc)
        self.assertNotIn('texstudio-selection',fragments)
        self.assertNotIn('Stale selection text.',str(fragments))
        rules=fragments['texstudio-snapshot-instructions']['value']
        self.assertIn('complete current texstudio-document',rules)
        self.assertIn('scope "document"',rules)

    def test_selection_is_reference_only_with_an_editable_live_document(self):
        context = {'file': 'sample.tex', 'scope': 'selection', 'text': 'Same text.',
                   'range': [1, 0, 1, 10], 'document': 'Other location.\nSame text.',
                   'editDocument': True}
        fragments = build_context(context, editor_token='fixture')
        self.assertIn('live editing source', fragments['texstudio-snapshot-instructions']['value'])
        self.assertIn('preserve the selected text', fragments['texstudio-edit-format']['value'])
        self.assertEqual(json.loads(fragments['texstudio-document']['value'])['text'], context['document'])
        for restricted in ({**context, 'editDocument': False}, {**context, 'document': ''}):
            fragments = build_context(restricted, editor_token='fixture')
            self.assertIn('use it as the editing scope', fragments['texstudio-snapshot-instructions']['value'])
            self.assertNotIn('preserve the selected text', fragments['texstudio-edit-format']['value'])

    def test_reads_effective_config_and_thread_effort_without_resuming(self):
        rpc = Mock()
        rpc.request.side_effect = [
            {'config': {'model':'config-sol','model_reasoning_effort':'medium','service_tier':'priority',
                        'models': {'new_thread': {'model':'new-sol','model_reasoning_effort':'high'}}}},
            {'thread': {'model':'existing-sol','reasoningEffort':'max'}},
            {'data': []},
        ]
        client = Conversations(lambda _:None, rpc=rpc)
        self.assertEqual(client.model_defaults(str(Path.cwd())),
                         {'model':'new-sol','effort':'high','provider':'','serviceTier':'priority'})
        result = client.read('original-thread')
        self.assertEqual((result['model'],result['effort']), ('existing-sol','max'))
        self.assertNotIn('serviceTier', result)
        self.assertEqual([request.args[0] for request in rpc.request.call_args_list],
                         ['config/read','thread/read','thread/turns/list'])

    def test_direct_edit_requires_tex_source_before_starting_a_thread(self):
        rpc = Mock()
        client = Conversations(lambda _: None, rpc=rpc)
        for context in (None, {'file': 'sample.txt', 'scope': 'document', 'text': 'Text.'},
                        {'file': 'sample.tex', 'scope': 'document', 'text': ''}):
            with self.assertRaisesRegex(RpcError, r'\.tex'):
                client.start('Revise.', context=context, direct_edit=True)
        rpc.request.assert_not_called()


if __name__ == '__main__':
    unittest.main()
