import json
from contextlib import contextmanager
from pathlib import Path
import struct
import sys
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'backend'))
from desktop_ipc import DesktopClient, DesktopTurnError, IpcConnection, UNCONFIRMED, follow_up_mode


class FixtureRouter:
    def __init__(self):
        self.buffer = bytearray()
        self.requests = []

    def write(self, wire):
        size, = struct.unpack_from('<I', wire)
        assert size == len(wire) - 4
        request = json.loads(bytes(wire[4:]))
        self.requests.append(request)
        method = request['method']
        payload = {
            'initialize': {'clientId': 'test-client'},
            'thread-owner-discovery': {'supportsUntrustedAppInput': True},
            'thread-follower-start-turn': {'result': {'turn': {'id': 'relay-turn'}}},
            'thread-follower-steer-turn': {'result': {'turnId': 'relay-turn'}},
            'thread-follower-interrupt-turn': {'interruptedTurnId': 'relay-turn'},
        }[method]
        for value in ({'type': 'broadcast', 'method': 'unrelated'}, {
            'type': 'response', 'requestId': request['requestId'], 'resultType': 'success',
            'handledByClientId': 'desktop-owner', 'result': payload,
        }):
            frame = json.dumps(value).encode('utf-8')
            self.buffer.extend(struct.pack('<I', len(frame)) + frame)
        return len(wire)

    def read(self, size):
        size = min(size, 11)
        result = self.buffer[:size]
        del self.buffer[:size]
        return result

    @contextmanager
    def connect(self):
        yield IpcConnection(self, lambda: len(self.buffer))


class DesktopIpcTest(unittest.TestCase):
    def test_follow_up_uses_the_desktop_toml_setting(self):
        for stored, expected in [('queue', 'queue'), ('steer', 'steer'), ('interrupt', 'steer')]:
            with self.subTest(stored=stored), patch.object(Path, 'read_text', return_value=f'[desktop]\nfollowUpQueueMode="{stored}"\n'):
                self.assertEqual(follow_up_mode(), expected)
        with patch.object(Path, 'read_text', side_effect=OSError):
            self.assertEqual(follow_up_mode(), 'steer')

    def test_relay_targets_only_the_owner_and_interrupts_only_the_acknowledged_turn(self):
        router = FixtureRouter()
        desktop = DesktopClient(router.connect)
        formatted = {'type': 'text', 'text': 'reference', 'text_elements': [
            {'byteRange': {'start': 0, 'end': 9}, 'placeholder': 'reference'},
        ]}
        schema = {'type': 'object', 'properties': {'summary': {'type': 'string'}}}
        image = {'type': 'localImage', 'path': 'D:/test/shot.png', 'detail': 'auto'}
        request = {'threadId': 'same-id', 'input': [{'type': 'text', 'text': '测试草稿'}, formatted, image],
                   'serviceTierForTurn': 'priority', 'outputSchema': schema,
                   'sandboxPolicy': {'type': 'readOnly', 'networkAccess': False}}
        self.assertEqual(desktop.start_turn('same-id', request), ('desktop-owner', 'relay-turn'))
        send = router.requests[-1]
        self.assertEqual(send['sourceClientId'], 'test-client')
        self.assertEqual(send['targetClientId'], 'desktop-owner')
        self.assertEqual(send['version'], 2)
        self.assertEqual(send['params']['conversationId'], 'same-id')
        operation = send['params']['turnStart']
        self.assertEqual(operation['request']['threadId'], request['threadId'])
        self.assertEqual(operation['request']['sandboxPolicy'], request['sandboxPolicy'])
        self.assertEqual(operation['request']['serviceTier'], 'priority')
        self.assertNotIn('serviceTierForTurn', operation['request'])
        self.assertEqual(operation['request']['outputSchema'], schema)
        self.assertEqual(request['serviceTierForTurn'], 'priority')
        self.assertEqual(operation['request']['input'], [
            {'type': 'text', 'text': '测试草稿', 'text_elements': []}, formatted, image,
        ])
        self.assertNotIn('text_elements', request['input'][0])
        self.assertTrue(operation['request']['clientUserMessageId'])
        self.assertFalse(operation['context']['useAppServerPermissionDefault'])
        self.assertFalse(operation['context']['useUserMessageAdmission'])
        self.assertEqual(operation['context']['localTurnMetadata'], {'notificationPolicy': 'failed_runs_only'})
        self.assertNotIn('notificationPolicy', operation['request'])
        self.assertNotIn('automationKind', operation['context']['localTurnMetadata'])
        self.assertTrue(desktop.interrupt('same-id', 'desktop-owner', 'relay-turn'))
        interrupt = router.requests[-1]
        self.assertEqual(interrupt['targetClientId'], 'desktop-owner')
        self.assertEqual(interrupt['params']['expectedTurnId'], 'relay-turn')

    def test_owner_discovery_never_starts_or_marks_a_conversation(self):
        router = FixtureRouter()
        self.assertTrue(DesktopClient(router.connect).has_owner('same-id'))
        self.assertEqual([r['method'] for r in router.requests], ['initialize','thread-owner-discovery'])

    def test_steer_targets_the_verified_desktop_owner_and_preserves_user_text(self):
        router = FixtureRouter()
        desktop = DesktopClient(router.connect)
        image = {'type': 'localImage', 'path': 'D:/test/shot.png', 'detail': 'auto'}
        self.assertEqual(desktop.steer('same-id', 'desktop-owner', [
            {'type': 'text', 'text': '改为讨论这个条件。'}, image]), {'turnId': 'relay-turn'})
        discovery, steer = router.requests[-2:]
        self.assertEqual(discovery['targetClientId'], 'desktop-owner')
        self.assertEqual(steer['method'], 'thread-follower-steer-turn')
        self.assertEqual(steer['targetClientId'], 'desktop-owner')
        self.assertEqual(steer['version'], 1)
        params = steer['params']
        self.assertEqual(params['conversationId'], 'same-id')
        self.assertEqual(params['input'], [{'type': 'text', 'text': '改为讨论这个条件。', 'text_elements': []}, image])
        self.assertEqual(params['restoreMessage']['id'], params['clientUserMessageId'])
        self.assertEqual(params['restoreMessage']['context'], {})

    def test_unknown_delivery_is_reported_without_resending(self):
        ipc = Mock()
        ipc.request.side_effect = [
            {'resultType': 'success', 'result': {'clientId': 'test-client'}},
            {'resultType': 'success', 'handledByClientId': 'desktop-owner',
             'result': {'supportsUntrustedAppInput': True}},
            TimeoutError(),
        ]

        @contextmanager
        def connect():
            yield ipc

        with self.assertRaisesRegex(DesktopTurnError, UNCONFIRMED):
            DesktopClient(connect).start_turn('same-id', {'threadId': 'same-id',
                                                          'input': [{'type': 'text', 'text': 'fixture'}]})
        self.assertEqual([call.args[0] for call in ipc.request.call_args_list], [
            'initialize', 'thread-owner-discovery', 'thread-follower-start-turn',
        ])


if __name__ == '__main__':
    unittest.main()
