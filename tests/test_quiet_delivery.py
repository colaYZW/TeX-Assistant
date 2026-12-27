"""Simulate sidebar-origin completions without touching any user's thread or receipt."""
import json
from pathlib import Path
import sys
import unittest
from tempfile import TemporaryDirectory
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'backend'))
from appserver import (BOUND_EDITOR, Conversations, DesktopAdmission,
                       QUIET_COMPLETION_FOOTER as FOOTER, RpcRejected, history_messages)


CLIENT = '00000000-0000-4000-8000-000000000001'
DOCUMENT = {'file': 'sample.tex', 'scope': 'document', 'text': 'Fictional source.'}
EDIT = 'Done.\n```texstudio-edit\n{"type":"texstudio-edit","edits":[]}\n```'


def completed(text=EDIT, origin=CLIENT):
    return {'id': 'turn', 'status': 'completed', 'items': [
        {'type': 'userMessage', 'clientId': origin, 'id': 'prompt'},
        {'type': 'agentMessage', 'id': 'answer', 'phase': 'final_answer', 'text': text},
    ]}


class QuietDeliveryTest(unittest.TestCase):
    def setUp(self):
        self.calls = []
        self.events = []
        self.turn = completed()
        self.state = {'firstUnread': {'type': 'turn', 'turnId': 'turn'}, 'revision': 'revision'}
        self.rpc = Mock()
        self.rpc.request.side_effect = self.request
        self.chat = Conversations(self.events.append, rpc=self.rpc, desktop=Mock())
        self.chat.loaded.add('thread')
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.chat.relay_contexts = Path(temp.name) / 'relay-contexts'
        wait = patch.object(self.chat.closing, 'wait', return_value=False)
        wait.start()
        self.addCleanup(wait.stop)
        # Execute completion jobs synchronously so the tests don't rely on sleep.
        thread = patch('appserver.threading.Thread')
        run = thread.start()
        run.side_effect = lambda *, target, args=(), daemon: Mock(start=lambda: target(*args))
        self.addCleanup(thread.stop)

    def request(self, method, params, **kwargs):
        self.calls.append((method, params))
        if method == 'turn/start':
            return {'turn': {'id': 'turn'}}
        if method == 'turn/steer':
            return {'turnId': params['expectedTurnId']}
        if method == 'thread/read':
            return {'thread': {'id': params['threadId']}, 'readState': self.state}
        if method == 'thread/turns/list':
            return {'data': [self.turn]}
        if method == 'thread/readState/update':
            raise RpcRejected('Concurrent read-state change')
        raise AssertionError(method)

    def start(self, quiet=True):
        self.chat.start('Revise', 'thread', DOCUMENT, editor_token=BOUND_EDITOR,
                        quiet_completion=quiet, client_message_id=CLIENT)

    def finish(self, turn=None):
        self.chat._notification('turn/completed', {'threadId': 'thread', 'turn': turn or self.turn})

    def writes(self):
        return [p for method, p in self.calls if method == 'thread/readState/update']

    def test_edit_and_correction_keep_delivery_instruction(self):
        self.start()
        self.chat.steer('Also fix name', 'thread', 'turn', editor_token=BOUND_EDITOR)
        first, correction = [p['additionalContext'] for _, p in self.calls]
        self.assertIn('texstudio-edit-correction', correction)
        self.assertEqual(correction.get('texstudio-quiet-completion'), first['texstudio-quiet-completion'])
        self.assertIn(FOOTER, first['texstudio-quiet-completion']['value'])
        self.assertIn('after', first['texstudio-quiet-completion']['value'].lower())
        self.assertNotIn('immediately before', first['texstudio-quiet-completion']['value'])
        self.assertEqual(correction.get('texstudio-document'), first['texstudio-document'])

    def test_queue_edit_snapshot_uses_the_same_footer_as_the_delivery_note(self):
        inputs = self.chat._queue_inputs([{'type': 'text', 'text': 'Edit.'}], CLIENT, DOCUMENT,
                                         False, BOUND_EDITOR, True, True)
        saved = json.loads((self.chat.relay_contexts / (CLIENT + '.json')).read_text(encoding='utf8'))
        self.assertIn(FOOTER, saved['application'].get('texstudio-quiet-completion', ''))
        self.assertTrue(inputs[-1]['text'].endswith(FOOTER))
        history = history_messages([{'items': [{'type': 'userMessage', 'content': inputs, 'clientId': CLIENT}]}])
        self.assertEqual(history[0]['text'], 'Edit.')

    def test_direct_missing_footer_checks_origin_and_never_retries_a_conflict(self):
        self.start()
        self.finish({'id': 'turn', 'status': 'completed'})
        self.assertEqual(self.events[-1]['status'], 'completed')
        self.assertEqual(self.writes(), [{'threadId': 'thread', 'operation': {'type': 'read'},
                                         'expectedRevision': 'revision'}])
        self.assertIn('full', [p['itemsView'] for m, p in self.calls if m == 'thread/turns/list'])

    def test_fast_completion_before_start_ack_preserves_match_and_releases_context(self):
        def reply(method, params, **kwargs):
            if method == 'turn/start':
                self.finish()
            return self.request(method, params, **kwargs)
        self.rpc.request.side_effect = reply
        self.start()
        self.assertEqual(len(self.writes()), 1)
        self.assertFalse(self.chat.quiet_deliveries)
        self.assertFalse(self.chat.active)

    def test_partial_completion_notification_does_not_recheck_a_marked_final_item(self):
        for text in [FOOTER + '\n' + EDIT, EDIT + '\n' + FOOTER]:
            self.start()
            self.chat._notification('item/completed', {'threadId': 'thread', 'turnId': 'turn',
                                                      'item': completed(text)['items'][-1]})
            self.finish({'id': 'turn', 'status': 'completed'})
        self.assertNotIn('thread/read', [m for m, _ in self.calls])

    def test_no_cleanup_for_failure_interrupt_rejection_or_disconnect(self):
        for status in ['failed', 'interrupted']:
            self.start()
            self.finish(dict(completed(), status=status))
            self.assertFalse(self.chat.quiet_deliveries)
        self.rpc.request.side_effect = RpcRejected('send rejected')
        with self.assertRaises(RpcRejected):
            self.start()
        self.assertFalse(self.chat.quiet_deliveries)
        self.rpc.request.side_effect = self.request
        self.start()
        self.chat._notification('connection/closed', {})
        self.assertFalse(self.chat.quiet_deliveries)
        self.assertNotIn('thread/read', [m for m, _ in self.calls])

    def test_no_badge_observed_has_bounded_reads_without_writes(self):
        self.state = {'firstUnread': None, 'revision': 'revision'}
        self.start()
        self.finish()
        self.assertEqual([m for m, _ in self.calls], ['turn/start', 'thread/read', 'thread/read'])

    def test_steering_on_admitted_queue_carries_the_policy_until_completion(self):
        self.turn['status'] = 'inProgress'
        with patch('appserver.threading.Thread') as watcher:
            self.chat._await_desktop_admission(DesktopAdmission('thread', CLIENT, True))
            self.chat.steer('Correction', 'thread', 'turn', editor_token=BOUND_EDITOR)
        correction = self.calls[-1][1]['additionalContext']
        self.assertIn(FOOTER, correction['texstudio-quiet-completion']['value'])
        self.turn = completed()
        watcher.call_args.kwargs['target'](*watcher.call_args.kwargs['args'])
        self.assertFalse(self.chat.quiet_deliveries)
        self.assertEqual(len(self.writes()), 1)

    def test_queue_and_relay_with_missing_footer_can_repair_own_badge(self):
        for owner in [None, 'desktop']:
            with self.subTest(owner=owner):
                self.calls.clear()
                self.chat.relayed['thread'] = (owner, 'turn')
                self.chat._follow_desktop_turn('thread', owner, 'turn', CLIENT, quiet_completion=True)
                self.assertEqual(len(self.writes()), 1)
                self.assertEqual(self.events[-1]['status'], 'completed')

    def test_preexisting_unread_unavailable_state_and_newer_activity_are_preserved(self):
        for state, latest in [
            (None, completed()),
            ({'firstUnread': self.state['firstUnread']}, completed()),
            ({'revision':'v', 'firstUnread':{'type':'turn','turnId':'prior'}}, completed()),
            ({'revision':'v', 'firstUnread':{'type':'manual'}}, completed()),
            (self.state, dict(completed(), id='newer')),
            (self.state, dict(completed(), status='inProgress')),
            (self.state, dict(completed(), status='failed')),
            (self.state, dict(completed(), items=[])),
            (self.state, completed(origin='desktop')),
            (self.state, dict(completed(), items=[{'type': 'userMessage', 'clientId':'desktop'},
                                                   *completed()['items']])),
            (self.state, completed(EDIT+'\n'+FOOTER)),
        ]:
            with self.subTest(state=state, latest=latest):
                self.calls.clear()
                self.state, self.turn = state, latest
                self.start()
                self.finish(completed())
                self.assertFalse(self.writes())

    def test_steering_on_a_desktop_turn_does_not_take_ownership(self):
        self.turn['status'] = 'inProgress'
        self.chat.steer('Clarify', 'thread', 'turn', editor_token=BOUND_EDITOR)
        self.assertNotIn('texstudio-quiet-completion', self.calls[-1][1]['additionalContext'])
        self.finish(completed())
        self.assertFalse(self.writes())

    def test_normal_quiet_completion_and_nonquiet_turn_do_not_touch_read_state(self):
        self.start()
        self.finish(completed(EDIT + '\n' + FOOTER))
        self.start(quiet=False)
        self.chat.steer('Clarify', 'thread', 'turn', editor_token=BOUND_EDITOR)
        self.assertNotIn('texstudio-quiet-completion', self.calls[-1][1]['additionalContext'])
        self.finish()
        self.assertNotIn('thread/read', [m for m, _ in self.calls])


if __name__ == '__main__':
    unittest.main()
