"""Real AppServer reader/writer against a memory-only protocol peer."""
from concurrent.futures import ThreadPoolExecutor
from io import BytesIO
import json
from pathlib import Path
import queue
import sys
from tempfile import TemporaryDirectory
import threading
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'backend'))
from appserver import (AppServer, Conversations, DESKTOP_QUESTION_RULES, QUIET_COMPLETION_FOOTER,
                       history_messages, is_queue_completion_note)


class Wire:
    def __init__(self):
        self.incoming = queue.Queue()
        self.stdin = BytesIO()
        self.stdout = iter(self.incoming.get, None)

    def poll(self):
        return None

    def push(self, value):
        self.incoming.put((json.dumps(value, ensure_ascii=False) + '\n').encode('utf8'))

    def read(self):
        return [json.loads(line) for line in self.stdin.getvalue().splitlines()]


def ask(thread='chat', turn='one', rpc_id=7, blocking=True):
    return {'method': 'item/tool/requestUserInput', 'id': rpc_id, 'params': {
        'threadId': thread, 'turnId': turn, 'itemId': 'item-1', 'isBlocking': blocking,
        'questions': [{'id': 'mode', 'header': '确认操作', 'question': '下一步怎么做？',
                       'isOther': True, 'isSecret': False,
                       'options': [{'label': '只解释', 'description': '保留原文'}]},
                      {'id': 'detail', 'header': '说明', 'question': '补充限制',
                       'isOther': False, 'isSecret': True, 'options': None}],
    }}


def reply(request, **overrides):
    return {'requestId': request['requestId'], 'threadId': request['threadId'], 'turnId': request['turnId'],
            'answers': {'mode': '只解释', 'detail': 'sample-only'}, **overrides}


class UserInputTest(unittest.TestCase):
    def setUp(self):
        self.events = []
        self.wire = Wire()
        self.rpc = AppServer('unused')
        self.rpc.process = self.wire
        self.rpc.generation = 4
        self.client = Conversations(self.events.append, rpc=self.rpc)
        self.rpc.on_event = self.client._notification
        self.client.active.update({'chat': 'one', 'second': 'two'})
        self.client.enable_user_input()

    def test_question_does_not_block_other_turn_or_auto_answer(self):
        delivered = threading.Event()

        def collect(event):
            self.events.append(event)
            if event.get('threadId') == 'second':
                delivered.set()

        self.client.emit = collect
        reader = threading.Thread(target=self.rpc._read_stdout, args=(self.wire,), daemon=True)
        reader.start()
        try:
            self.wire.push(ask())
            self.wire.push({'method': 'item/completed', 'params': {'threadId': 'second', 'turnId': 'two',
                            'item': {'id': 'b', 'type': 'agentMessage', 'text': 'second answer'}}})
            self.assertTrue(delivered.wait(2))
            first, second = self.events
            self.assertEqual((first['event'], second['event']), ('userInputRequested', 'message'))
            self.assertEqual(first['questions'], ask()['params']['questions'])
            self.assertTrue(first['isBlocking'])
            self.assertEqual(self.wire.read(), [])
            self.assertEqual(self.client.answer_user_input(reply(first)), {'accepted': True})
            self.assertEqual(self.wire.read(), [{'id': 7, 'result': {'answers': {
                'mode': {'answers': ['只解释']}, 'detail': {'answers': ['sample-only']}}}}])
            self.assertEqual(self.events[-1]['reason'], 'answered')
            self.assertNotIn('sample-only', repr(self.events))
            self.assertNotIn('sample-only', repr(self.client.user_input._pending))
        finally:
            self.wire.incoming.put(None)
            reader.join(2)
        self.assertFalse(reader.is_alive())

    def test_multiple_requests_are_bound_to_exact_thread_turn_and_request(self):
        self.rpc._server_request(ask())
        self.rpc._server_request(ask())
        self.rpc._server_request(ask('second', 'two', '7', False))
        a, b = self.events
        self.assertNotEqual(a['requestId'], b['requestId'])
        self.assertFalse(b['isBlocking'])
        for bad in (reply(a, turnId='two'), reply(a, threadId='second'), reply(b, requestId=a['requestId']),
                    reply(a, answers={'mode': 'only'}), reply(a, answers={'mode': 'first', 'detail': ' '})):
            with self.assertRaises(ValueError):
                self.client.answer_user_input(bad)
        self.assertEqual(self.wire.read(), [])
        self.client.answer_user_input(reply(b, cancel=True))
        self.assertEqual(self.wire.read(), [{'id': '7', 'result': {'answers': {}}}])
        self.assertEqual(self.events[-1]['reason'], 'cancelled')
        self.client.answer_user_input(reply(a))
        self.assertEqual(self.wire.read()[1]['id'], 7)

    def test_one_submission_wins_double_click(self):
        self.rpc._server_request(ask())
        params = reply(self.events[0])
        with ThreadPoolExecutor(2) as executor:
            results = [executor.submit(self.client.answer_user_input, params) for _ in range(2)]
        self.assertEqual(sum(isinstance(f.exception(), ValueError) for f in results), 1)
        self.assertEqual(len(self.wire.read()), 1)
        self.assertEqual(len(self.events), 2)

    def test_thread_changed_before_answer(self):
        self.rpc._server_request(ask())
        self.client.active['chat'] = 'new'
        with self.assertRaises(ValueError):
            self.client.answer_user_input(reply(self.events[0]))
        self.assertEqual(self.wire.read(), [])

    def test_failed_write_never_exports_answer_or_retries(self):
        self.rpc._server_request(ask())
        body = reply(self.events[0])
        with patch.object(self.rpc, '_write', side_effect=BrokenPipeError('sensitive-marker')) as write:
            with self.assertRaises(ValueError) as error:
                self.client.answer_user_input(body)
            with self.assertRaises(ValueError):
                self.client.answer_user_input(body)
        self.assertEqual(write.call_count, 1)
        self.assertEqual(self.events[-1]['reason'], 'disconnected')
        self.assertNotIn('sensitive-marker', str(error.exception))
        self.assertNotIn('sample-only', repr(self.events))

    def test_server_resolves_one_only(self):
        self.rpc._server_request(ask())
        self.rpc._server_request(ask('second', 'two', '7'))
        a, b = self.events
        self.client._notification('serverRequest/resolved', {'threadId': 'second', 'requestId': 7})
        self.assertEqual(len(self.events), 2)
        self.client._notification('serverRequest/resolved', {'threadId': 'chat', 'requestId': 7})
        self.assertEqual(self.events[-1]['requestId'], a['requestId'])
        self.assertEqual(self.events[-1]['reason'], 'resolved')
        with self.assertRaises(ValueError):
            self.client.answer_user_input(reply(a))
        self.client.answer_user_input(reply(b))
        self.assertEqual(len(self.wire.read()), 1)

    def test_completed_interrupted_and_disconnected_turns_do_not_replay(self):
        self.rpc._server_request(ask())
        a = self.events[-1]
        self.client._notification('turn/completed', {'threadId': 'chat', 'turn': {'id': 'one', 'status': 'completed'}})
        self.assertEqual(self.events[1]['reason'], 'expired')
        self.rpc._server_request(ask('second', 'two', 8))
        b = self.events[-1]
        with patch.object(self.rpc, 'request', return_value={}):
            self.client.interrupt('second', 'two')
        self.assertEqual(self.events[-1]['reason'], 'cancelled')
        self.rpc._server_request(ask('second', 'two', 9))
        c = self.events[-1]
        self.client._notification('connection/closed', {})
        for request in (a, b, c):
            with self.assertRaises(ValueError):
                self.client.answer_user_input(reply(request))
        self.assertEqual(self.wire.read(), [])

    def test_reconnect_rejects_late_answer_even_when_rpc_id_is_reused(self):
        self.rpc._server_request(ask())
        old = self.events[-1]
        self.rpc.process = replacement = Wire()
        self.rpc.generation += 1
        self.rpc._server_request(ask(), self.wire)
        self.assertEqual(len(self.events), 1)
        self.rpc._server_request(ask(), replacement)
        current = self.events[-1]
        self.wire.push({'method': 'serverRequest/resolved', 'params': {'threadId': 'chat', 'requestId': 7}})
        self.wire.incoming.put(None)
        self.rpc._read_stdout(self.wire)
        with self.assertRaises(ValueError):
            self.client.answer_user_input(reply(old))
        self.assertEqual(self.events[-1]['reason'], 'disconnected')
        self.assertEqual(replacement.read(), [])
        self.client.answer_user_input(reply(current))
        self.assertEqual(len(replacement.read()), 1)

    def test_wrong_turn_and_approvals_never_become_questions(self):
        self.rpc._server_request(ask(turn='stale'))
        self.assertIn('error', self.wire.read()[0])
        for name in ('commandExecution', 'fileChange', 'permissions'):
            self.rpc._server_request({'id': name, 'method': 'item/' + name + '/requestApproval'})
        replies = self.wire.read()
        self.assertEqual([entry['result'] for entry in replies[1:]], [
            {'decision': 'decline'}, {'decision': 'decline'}, {'permissions': {}, 'scope': 'turn'}])
        self.assertEqual(self.events, [])

    def test_legacy_dll_keeps_no_prompt_behavior(self):
        rpc = AppServer('unused')
        rpc.process = self.wire
        rpc._server_request(ask())
        self.assertEqual(self.wire.read(), [{'id': 7, 'result': {'answers': {}}}])

    def test_both_desktop_paths_ask_visibly_and_keep_quiet_footer(self):
        with TemporaryDirectory() as temp:
            self.client.relay_contexts = Path(temp) / 'relay-contexts'
            for quiet in (False, True):
                for attached in (False, True):
                    context = {'file': 'sample.tex', 'scope': 'document', 'text': 'Original.'} if attached else None
                    client_id = f'{quiet}-{attached}'
                    inputs = self.client._queue_inputs([{'type': 'text', 'text': 'Question'}], client_id,
                                                       context, False, '', True, quiet)
                    note = inputs[-1]['text']
                    self.assertIn(DESKTOP_QUESTION_RULES, note)
                    self.assertEqual(note.endswith(QUIET_COMPLETION_FOOTER), quiet)
                    if not attached:
                        self.assertTrue(is_queue_completion_note(note, client_id))
                    else:
                        snapshot = json.loads((self.client.relay_contexts / (client_id + '.json')).read_text(encoding='utf8'))
                        self.assertIn(DESKTOP_QUESTION_RULES, snapshot['application'].values())
                    msg = {'type': 'userMessage', 'clientId': client_id, 'content': inputs}
                    self.assertEqual(history_messages([{'items': [msg]}])[0]['text'], 'Question')
            self.client.desktop = Mock()
            self.client.desktop.start_turn.return_value = ('owner', 'three')
            with patch.object(self.rpc, 'request', side_effect=[{'thread': {'cwd': temp}}, {'data': []}]), \
                    patch('appserver.threading.Thread'):
                self.client._start_via_desktop('third', {'additionalContext': {'existing': 1}})
            context = self.client.desktop.start_turn.call_args.args[1]['additionalContext']
            self.assertEqual(context['existing'], 1)
            self.assertEqual(context['texstudio-desktop-questions']['value'], DESKTOP_QUESTION_RULES)


if __name__ == '__main__':
    unittest.main()
