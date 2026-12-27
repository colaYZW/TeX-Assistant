"""Relay a turn to the Codex Desktop instance that already owns its thread."""
from contextlib import contextmanager
import json
import os
from pathlib import Path
import struct
import time
import tomllib
from uuid import uuid4


class DesktopUnavailable(RuntimeError):
    pass


class DesktopTurnError(RuntimeError):
    pass


BUSY = '这条对话正在回复。草稿已保留，等回复结束后可重试。'
UNCONFIRMED = '桌面端未确认是否收到这条消息。草稿已保留，请先查看原对话再重试。'
STEER_ENDED = '本轮已结束。引导草稿已保留，可作为下一轮发送。'
STEER_UNCONFIRMED = '暂未确认引导是否送达。草稿已保留，请先查看原对话。'
_FRAME_LIMIT = 8 * 1024 * 1024


def follow_up_mode():
    """Read the local desktop's persisted follow-up preference."""
    root = Path(os.environ.get('CODEX_HOME') or Path.home() / '.codex')
    try:
        desktop = tomllib.loads((root / 'config.toml').read_text(encoding='utf-8-sig')).get('desktop', {})
    except (OSError, ValueError):
        return 'steer'
    return 'queue' if isinstance(desktop, dict) and desktop.get('followUpQueueMode') == 'queue' else 'steer'


def desktop_input(items):
    # The desktop renders text inputs before App Server can supply this default.
    return [{'text_elements': [], **item} if item['type'] == 'text' else item for item in items]


class IpcConnection:
    def __init__(self, stream, available):
        self.stream = stream
        self.available = available
        self.client_id = 'initializing-client'

    def _read_exactly(self, size, deadline, *, keep=True):
        data = bytearray()
        while size:
            if time.monotonic() >= deadline:
                raise TimeoutError('Codex Desktop IPC response timed out')
            available = self.available()
            if not available:
                time.sleep(0.025)
                continue
            chunk = self.stream.read(min(size, available, 65536))
            if not chunk:
                raise OSError('Codex Desktop IPC closed')
            if keep:
                data.extend(chunk)
            size -= len(chunk)
        return data

    def request(self, method, params, version, *, target=None, timeout=4):
        request_id = str(uuid4())
        request = {'type': 'request', 'requestId': request_id, 'sourceClientId': self.client_id,
                   'method': method, 'version': version, 'params': params, 'timeoutMs': timeout * 1000}
        if target:
            request['targetClientId'] = target
        body = json.dumps(request, ensure_ascii=False, separators=(',', ':')).encode('utf-8')
        if len(body) > _FRAME_LIMIT:
            raise ValueError('Codex Desktop IPC request is too large')
        frame = memoryview(struct.pack('<I', len(body)) + body)
        while frame:
            written = self.stream.write(frame)
            if not written:
                raise OSError('Codex Desktop IPC closed')
            frame = frame[written:]
        deadline = time.monotonic() + timeout + 1
        while True:
            size, = struct.unpack('<I', self._read_exactly(4, deadline))
            if not 0 < size <= 0x10000000:
                raise ValueError('Invalid Codex Desktop IPC frame')
            if size > _FRAME_LIMIT:
                self._read_exactly(size, deadline, keep=False)
                continue
            reply = json.loads(self._read_exactly(size, deadline))
            if isinstance(reply, dict) and reply.get('type') == 'response' and reply.get('requestId') == request_id:
                return reply


@contextmanager
def _connect_desktop():
    if os.name != 'nt':
        raise DesktopUnavailable()
    import ctypes
    from ctypes import wintypes
    import msvcrt

    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    kernel.GetNamedPipeServerProcessId.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.ULONG)]
    kernel.GetNamedPipeServerProcessId.restype = wintypes.BOOL
    kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel.OpenProcess.restype = wintypes.HANDLE
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    kernel.GetPackageFamilyName.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.UINT), wintypes.LPWSTR]
    kernel.GetPackageFamilyName.restype = wintypes.LONG
    dword_pointer = ctypes.POINTER(wintypes.DWORD)
    kernel.PeekNamedPipe.argtypes = [wintypes.HANDLE, wintypes.LPVOID, wintypes.DWORD,
                                    dword_pointer, dword_pointer, dword_pointer]
    kernel.PeekNamedPipe.restype = wintypes.BOOL

    with open(r'\\.\pipe\codex-ipc', 'r+b', buffering=0) as stream:
        handle = msvcrt.get_osfhandle(stream.fileno())
        process_id = wintypes.ULONG()
        if not kernel.GetNamedPipeServerProcessId(handle, ctypes.byref(process_id)):
            raise DesktopUnavailable()
        process = kernel.OpenProcess(0x1000, False, process_id.value)  # PROCESS_QUERY_LIMITED_INFORMATION
        if not process:
            raise DesktopUnavailable()
        try:
            family = ctypes.create_unicode_buffer(128)
            length = wintypes.UINT(len(family))
            result = kernel.GetPackageFamilyName(process, ctypes.byref(length), family)
            if result != 0 or family.value != 'OpenAI.Codex_2p2nqsd0c76g0':
                raise DesktopUnavailable()
        finally:
            kernel.CloseHandle(process)

        def available():
            count = wintypes.DWORD()
            if not kernel.PeekNamedPipe(handle, None, 0, None, ctypes.byref(count), None):
                raise ctypes.WinError(ctypes.get_last_error())
            return count.value

        yield IpcConnection(stream, available)


class DesktopClient:
    def __init__(self, connect=_connect_desktop):
        self.connect = connect

    @contextmanager
    def _session(self):
        try:
            with self.connect() as ipc:
                hello = ipc.request('initialize', {'clientType': 'texstudio-codex-sidebar'}, 0)
                client_id = (hello.get('result') or {}).get('clientId')
                if hello.get('resultType') != 'success' or not client_id:
                    raise DesktopUnavailable()
                ipc.client_id = client_id
                yield ipc
        except (OSError, ValueError) as error:
            raise DesktopUnavailable() from error

    @staticmethod
    def _owner(ipc, thread_id, target=None):
        reply = ipc.request('thread-owner-discovery', {'hostId': 'local', 'conversationId': thread_id}, 1, target=target)
        owner = reply.get('handledByClientId')
        if (reply.get('resultType') != 'success' or not owner or (target and owner != target)
                or (reply.get('result') or {}).get('supportsUntrustedAppInput') is not True):
            raise DesktopUnavailable()
        return owner

    def has_owner(self, thread_id):
        """Discover an existing desktop owner without opening or marking any chat."""
        try:
            with self._session() as ipc:
                self._owner(ipc, thread_id)
                return True
        except DesktopUnavailable:
            return False

    def start_turn(self, thread_id, params):
        with self._session() as ipc:
            owner = self._owner(ipc, thread_id)
            request = {**params, 'input': desktop_input(params['input']),
                       'clientUserMessageId': params.get('clientUserMessageId') or str(uuid4())}
            if 'serviceTierForTurn' in request:
                # The desktop follower forwards the legacy tier field to App Server.
                request['serviceTier'] = request.pop('serviceTierForTurn')
            operation = {
                'request': request,
                'context': {'inheritThreadSettings': False, 'useAppServerPermissionDefault': False,
                            'usePermissionSelection': False, 'useUserMessageAdmission': False,
                            'writingBlockContextPrepared': True,
                            # Desktop uses this per-turn policy for both unread state and
                            # completion reminders. It is not a permanent thread mute.
                            'localTurnMetadata': {'notificationPolicy': 'failed_runs_only'}},
            }
            try:
                reply = ipc.request('thread-follower-start-turn', {'conversationId': thread_id, 'turnStart': operation},
                                    2, target=owner, timeout=40)
            except (OSError, ValueError) as error:
                raise DesktopTurnError(UNCONFIRMED) from error
            if reply.get('resultType') == 'error':
                error = str(reply.get('error', '')).casefold()
                if error in {'no-client-found', 'request-version-mismatch'}:
                    raise DesktopUnavailable()
                if ('active turn' in error or 'already a turn' in error or 'already running' in error
                        or 'turn in progress' in error):
                    raise DesktopTurnError(BUSY)
                raise DesktopTurnError(UNCONFIRMED)
            turn = ((reply.get('result') or {}).get('result') or {}).get('turn') or {}
            if reply.get('resultType') != 'success' or reply.get('handledByClientId') != owner or not turn.get('id'):
                raise DesktopTurnError(UNCONFIRMED)
            return owner, turn['id']

    def still_owns(self, thread_id, owner):
        try:
            with self._session() as ipc:
                return self._owner(ipc, thread_id, target=owner) == owner
        except DesktopUnavailable:
            return False

    def steer(self, thread_id, owner, inputs, *, client_id='', expected_turn='', additional_context=None):
        with self._session() as ipc:
            self._owner(ipc, thread_id, target=owner)
            message_id = client_id or str(uuid4())
            text = next((item['text'] for item in inputs if item['type'] == 'text'), '')
            params = {'conversationId': thread_id, 'clientUserMessageId': message_id, 'input': desktop_input(inputs),
                      'attachments': [], 'restoreMessage': {'id': message_id, 'text': text, 'context': {}}}
            if expected_turn:
                params['expectedTurnId'] = expected_turn
            if additional_context:
                params['additionalContext'] = additional_context
            try:
                reply = ipc.request('thread-follower-steer-turn', params, 1, target=owner, timeout=35)
            except (OSError, ValueError) as error:
                raise DesktopTurnError(STEER_UNCONFIRMED) from error
            if reply.get('resultType') == 'error':
                error = str(reply.get('error', '')).casefold()
                if error in {'no-client-found', 'request-version-mismatch'}:
                    raise DesktopUnavailable()
                if 'active turn already ended' in error or 'no active turn' in error:
                    raise DesktopTurnError(STEER_ENDED)
                raise DesktopTurnError(STEER_UNCONFIRMED)
            result = ((reply.get('result') or {}).get('result') or {})
            if reply.get('resultType') != 'success' or reply.get('handledByClientId') != owner or not result.get('turnId'):
                raise DesktopTurnError(STEER_UNCONFIRMED)
            return {'turnId': result['turnId']}

    def interrupt(self, thread_id, owner, turn_id):
        try:
            with self._session() as ipc:
                self._owner(ipc, thread_id, target=owner)
                reply = ipc.request('thread-follower-interrupt-turn', {
                    'conversationId': thread_id, 'mode': 'system', 'expectedTurnId': turn_id,
                }, 4, target=owner)
                result = reply.get('result') or {}
                if reply.get('handledByClientId') == owner and result.get('interruptedTurnId') == turn_id:
                    return True
        except DesktopUnavailable:
            pass
        raise DesktopTurnError('未能确认停止。请到 Codex 桌面端查看这条回复。')
