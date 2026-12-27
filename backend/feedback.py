"""Protocol adapters for user-visible questions carried by ordinary thread items.

These messages are not server-initiated RPCs. A reply needs a verified original
agent item and an explicit submission on the owning thread. Never infer a
question from a tool result, prose, an approval request or a quoted example.
"""
import json
import re


_ASYNC = 'request_user_input_async'
_OPEN = '<send_user_message_question_reply>'
_CLOSE = '</send_user_message_question_reply>'
_FENCE = '```texstudio-question'
_QUIET = '<heartbeat><decision>DONT_NOTIFY</decision></heartbeat>'
_MAX_QUESTIONS = 12
_MAX_OPTIONS = 30
_MAX_REPLY = 256 * 1024
_CONTROL = re.compile(r'[\x00-\x08\x0b\x0c\x0e-\x1f\ud800-\udfff]')
_EXAMPLE = re.compile(
    r'(?:示例|例子|举例|例如|样例|演示|代码格式|输出格式|协议格式|格式如下|'
    r'\b(?:example|sample|illustration|syntax|format|template)\b)', re.IGNORECASE)


def _valid(value, limit):
    return isinstance(value, str) and 0 < len(value) <= limit and bool(value.strip()) and not _CONTROL.search(value)


def _identifier(value):
    return _valid(value, 1024) and not any(ch.isspace() for ch in value)


def _dump(value):
    return json.dumps(value, ensure_ascii=False, separators=(',', ':'))


def _unique_fields(pairs):
    output = {}
    for key, value in pairs:
        if key in output:
            raise ValueError('duplicate field')
        output[key] = value
    return output


def _load(value):
    try:
        return json.loads(value, object_pairs_hook=_unique_fields)
    except (ValueError, RecursionError):
        return None


def _key(item_id, index):
    return _dump([_ASYNC, item_id, index])


def _questions(rows, item_id, mode):
    if not isinstance(rows, list) or not 1 <= len(rows) <= _MAX_QUESTIONS:
        return None
    result = []
    for index, row in enumerate(rows):
        if not isinstance(row, dict) or set(row) - {'title', 'options'} or not _valid(row.get('title'), 8192):
            return None
        options = row.get('options')
        if options is None:
            options = []
        if (not isinstance(options, list) or len(options) > _MAX_OPTIONS
                or any(not _valid(option, 4096) for option in options)):
            return None
        result.append({'id': _key(item_id, index) if mode == 'async' else str(index),
                       'question': row['title'],
                       'options': [{'label': label, 'description': ''} for label in options]})
    return {'mode': mode, 'itemId': item_id, 'questions': result}


def _trailing_question(text):
    """Only accept a dedicated final, single-line-JSON fence, never a nested fence."""
    if _FENCE not in text or 'texstudio-edit' in text or text.count(_FENCE) != 1:
        return None
    body = text.replace('\r\n', '\n').rstrip('\n')
    if body.endswith('\n' + _QUIET):
        body = body[:-len(_QUIET)].rstrip('\n')
    lines = body.rsplit('\n', 3)
    if len(lines) == 3:
        lines.insert(0, '')
    if len(lines) != 4 or lines[1] != _FENCE or lines[3] != '```' or len(lines[2]) > _MAX_REPLY:
        return None
    prefix = lines[0].rstrip()
    if _EXAMPLE.search(prefix.rsplit('\n\n', 1)[-1]) or _QUIET in prefix:
        return None
    fence = None
    for line in prefix.split('\n'):
        mark = re.match(r'^[ \t]*(`{3,}|~{3,})(.*)$', line)
        if mark:
            if not fence:
                fence = mark[1]
            elif mark[1].startswith(fence) and not mark[2].strip():
                fence = None
    if fence:
        return None
    data = _load(lines[2])
    if isinstance(data, dict) and set(data) == {'questions'}:
        return prefix, data['questions']
    return None


def question_message(item: dict) -> tuple[str, dict | None]:
    """Return display text plus the normalized question, or leave normal content unchanged."""
    if not isinstance(item, dict):
        return '', None
    text = item.get('text') if isinstance(item.get('text'), str) else ''
    item_id = item.get('id')
    if item.get('type') != 'agentMessage' or not _identifier(item_id) or 'texstudio-edit' in text:
        return text, None
    rows = item.get('questions')
    prefix = ''
    if rows is not None and rows != []:
        data = _questions(rows, item_id, 'async')
    elif item.get('phase') in (None, '', 'final_answer') and (tail := _trailing_question(text)):
        prefix, rows = tail
        data = _questions(rows, item_id, 'next')
    else:
        return text, None
    if not data:
        return text, None
    questions = [q['question'] for q in data['questions']]
    summary = questions[0] if len(questions) == 1 else '\n'.join(
        f'{index}. {title}' for index, title in enumerate(questions, 1))
    return (prefix + '\n\n' if prefix else '') + summary, data


def _canonical_id(value):
    if not _valid(value, 4096):
        return False
    parts = _load(value)
    return (isinstance(parts, list) and len(parts) == 3 and parts[0] == _ASYNC
            and _identifier(parts[1]) and type(parts[2]) is int and 0 <= parts[2] < _MAX_QUESTIONS
            and value == _key(parts[1], parts[2]))


def reply_text(text: str) -> tuple[str, list[str]]:
    """Render a genuine desktop reply envelope without showing its control markup."""
    if not isinstance(text, str) or len(text) > _MAX_REPLY or not text.startswith(_OPEN):
        return text, []
    lines = text.replace('\r\n', '\n').rstrip('\n').split('\n')
    if len(lines) != 3 or lines[0] != _OPEN or lines[2] != _CLOSE:
        return text, []
    rows = _load(lines[1])
    if isinstance(rows, dict):
        rows = [rows]
    if not isinstance(rows, list) or not 1 <= len(rows) <= _MAX_QUESTIONS:
        return text, []
    ids, visible = [], []
    for row in rows:
        if (not isinstance(row, dict) or set(row) != {'questionItemId', 'question', 'answer'}
                or not _canonical_id(row['questionItemId']) or row['questionItemId'] in ids
                or not _valid(row['question'], 8192) or not _valid(row['answer'], 16384)):
            return text, []
        ids.append(row['questionItemId'])
        visible.append(row['question'] + '\n' + row['answer'])
    return '\n\n'.join(visible), ids


def encode_reply(question: dict, answers: dict[str, str], *, already_answered=()) -> str:
    """Build one desktop reply from the stored native question and explicit user answers."""
    if (not isinstance(question, dict) or question.get('mode') != 'async'
            or not _identifier(question.get('itemId')) or not isinstance(answers, dict)):
        raise ValueError('请在原对话中回答当前问题。')
    rows = question.get('questions')
    if not isinstance(rows, list) or not 1 <= len(rows) <= _MAX_QUESTIONS:
        raise ValueError('请逐项回答当前问题。')
    payload = []
    for index, row in enumerate(rows):
        key = _key(question['itemId'], index)
        if not isinstance(row, dict) or row.get('id') != key or not _valid(row.get('question'), 8192):
            raise ValueError('问题已变化，请重新查看原对话。')
        if key in already_answered:
            continue
        if not _valid(answers.get(key), 16384):
            raise ValueError('请检查是否有遗漏、空白或过长的回答。')
        payload.append({'questionItemId': key, 'question': row['question'], 'answer': answers[key]})
    if not payload or len(answers) != len(payload):
        raise ValueError('请只回答仍在等待的那组问题。')
    body = _dump(payload).replace('<', '\\u003c').replace('>', '\\u003e')
    result = f'{_OPEN}\n{body}\n{_CLOSE}'
    if len(result) > _MAX_REPLY:
        raise ValueError('回答过长，请缩短后再提交。')
    return result
