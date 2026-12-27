"""Bind a real Desktop question to its originating item and an explicit user response."""
import threading

from feedback import encode_reply, question_message, reply_text


class AnswerGuard:
    """A bounded local ledger of question IDs, never the user's answer text."""
    def __init__(self):
        self._lock = threading.Lock()
        self._states = {}

    def claim(self, thread, turn, item, ids):
        key = (thread, turn, item, frozenset(ids))
        with self._lock:
            for existing, state in self._states.items():
                if existing[:3] == key[:3] and existing[3] & key[3]:
                    return None, state
            if len(self._states) >= 128:
                oldest = next((k for k, state in self._states.items() if state != 'pending'), None)
                if oldest is None:
                    return None, 'pending'
                del self._states[oldest]
            self._states[key] = 'pending'
            return key, None

    def finish(self, key, state):
        with self._lock:
            if state == 'rejected':
                self._states.pop(key, None)
            elif self._states.get(key) == 'pending':
                self._states[key] = state

    def submitted(self, thread, turn):
        with self._lock:
            return {qid for (t, r, _, ids), state in self._states.items()
                    if t == thread and r == turn and state in ('accepted', 'uncertain') for qid in ids}


def submitted_answers(item):
    if item.get('type') not in ('userMessage', 'steeringUserMessage'):
        return []
    ids = []
    for part in item.get('content') or item.get('input') or []:
        if isinstance(part, dict) and part.get('type') in ('inputText', 'text'):
            ids.extend(reply_text(part.get('text') or '')[1])
    return ids


def _packets(turn):
    if not turn or turn.get('status') not in ('inProgress','completed'):
        return {}, set()
    items = turn.get('items') or []
    answered = {key for item in items for key in submitted_answers(item)}
    questions = {}
    for item in items:
        if item.get('type') != 'agentMessage':
            continue
        _, packet = question_message(item)
        if not packet or not packet.get('itemId'):
            continue
        questions[packet['itemId']] = packet
    return questions, answered


def open_questions(turn, *, suppressed=()):
    """Only current, unanswered public questions can be offered again."""
    questions, answered = _packets(turn)
    answered.update(suppressed)
    result = []
    for packet in questions.values():
        pending = [q for q in packet['questions'] if q['id'] not in answered]
        if pending:
            result.append({**packet, 'questions': pending})
    return result


def prepare_answer(turn, params):
    """Never derive question identifiers, prompts, or destinations from user text."""
    if not turn or not turn.get('id') or turn.get('id') != params.get('turnId'):
        raise ValueError('原对话已进入其他轮次，请查看最新消息。')
    questions, answered = _packets(turn)
    for packet in questions.values():
        if packet['itemId'] != params.get('itemId') or packet['mode'] != 'async':
            continue
        if all(q['id'] in answered for q in packet['questions']):
            break
        if turn.get('status') != 'inProgress':
            return None
        # Compute IDs against the original order, including answered questions.
        return encode_reply(packet, params.get('answers'), already_answered=answered)
    raise ValueError('这组问题已处理或已失效，请查看原对话。')
