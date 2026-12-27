"""Route active App Server input requests without blocking its notification reader."""
from dataclasses import dataclass
import threading
from uuid import uuid4


@dataclass(frozen=True)
class PendingInput:
    process: object
    generation: int
    rpc_id: int | str
    thread_id: str
    turn_id: str
    question_ids: tuple[str, ...]


class UserInputRequests:
    """Store correlation metadata only. Answers are never retained or logged."""

    def __init__(self, emit):
        self.emit = emit
        self._lock = threading.Lock()
        self._pending = {}

    def offer(self, process, generation, message):
        params = message.get('params') or {}
        if not isinstance(params, dict) or type(message.get('id')) not in (int, str):
            return False
        thread, turn, item = (params.get(field) for field in ('threadId', 'turnId', 'itemId'))
        questions = params.get('questions')
        if (not all(isinstance(x, str) and x for x in (thread, turn, item))
                or not isinstance(questions, list) or not questions):
            return False
        ids = []
        for question in questions:
            if not isinstance(question, dict):
                return False
            key, prompt = question.get('id'), question.get('question')
            if (not isinstance(key, str) or not key or key in ids
                    or not isinstance(prompt, str) or not prompt.strip()):
                return False
            ids.append(key)
        pending = PendingInput(process, generation, message['id'], thread, turn, tuple(ids))
        local_id = str(uuid4())
        with self._lock:
            for existing in self._pending.values():
                if existing.process is process and existing.rpc_id == pending.rpc_id:
                    return True  # A duplicate request must not answer the original.
            self._pending[local_id] = pending
        self.emit({'event': 'userInputRequested', 'threadId': thread, 'turnId': turn,
                   'itemId': item, 'requestId': local_id, 'questions': questions,
                   'isBlocking': params.get('isBlocking', True) is not False})
        return True

    def _resolved(self, key, pending, reason):
        self.emit({'event': 'userInputResolved', 'requestId': key, 'threadId': pending.thread_id,
                   'turnId': pending.turn_id, 'reason': reason})

    def expire(self, reason, *, process=None, thread=None, turn=None, rpc_id=None):
        with self._lock:
            expired = [(k, p) for k, p in self._pending.items()
                       if (process is None or p.process is process)
                       and (thread is None or p.thread_id == thread)
                       and (turn is None or p.turn_id == turn)
                       and (rpc_id is None or p.rpc_id == rpc_id)]
            for key, _ in expired:
                del self._pending[key]
        for key, pending in expired:
            self._resolved(key, pending, reason)

    def answer(self, params, writer):
        key = params.get('requestId')
        cancelled = params.get('cancel') is True
        with self._lock:
            request = self._pending.get(key) if isinstance(key, str) else None
            if (not request or params.get('threadId') != request.thread_id
                    or params.get('turnId') != request.turn_id):
                raise ValueError('这组问题已失效或不属于当前轮次，请核对原对话。')
            answers = {}
            if not cancelled:
                supplied = params.get('answers')
                if (not isinstance(supplied, dict) or supplied.keys() != set(request.question_ids)
                        or any(not isinstance(answer, str) or not answer.strip() for answer in supplied.values())):
                    raise ValueError('请逐项填写回答。')
                answers = {name: {'answers': [supplied[name]]} for name in request.question_ids}
            # Claim exactly once, even when delivery subsequently becomes uncertain.
            del self._pending[key]
        try:
            if writer.process is not request.process or writer.generation != request.generation:
                raise OSError('Connection changed')
            writer._write({'id': request.rpc_id, 'result': {'answers': answers}}, request.process)
        except (OSError, RuntimeError, ValueError):
            self._resolved(key, request, 'disconnected')
            raise ValueError('原连接已中断，无法确认回答是否送达。请先查看原对话。') from None
        self._resolved(key, request, 'cancelled' if cancelled else 'answered')
        return {'accepted': True}
