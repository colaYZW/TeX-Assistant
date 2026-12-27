"""Context-window measurements from Codex, scoped to the recorded turn."""

import json
from pathlib import Path
from uuid import UUID


TAIL_BYTES = 512 * 1024


def context_counts(used, window):
    if type(used) is not int or used < 0 or type(window) is not int or window <= 0:
        return None
    return {"usedTokens": used, "contextWindow": window}


def live_context_usage(usage):
    if not isinstance(usage, dict) or not isinstance(usage.get("last"), dict):
        return None
    return context_counts(usage["last"].get("totalTokens"), usage.get("modelContextWindow"))


def stored_context_usage(thread, turn_id):
    filename = thread.get("path")
    session = thread.get("sessionId") or thread.get("id")
    if not isinstance(filename, str) or not isinstance(session, str) or not turn_id:
        return None
    try:
        session = str(UUID(session))
        path = Path(filename)
        if not path.is_absolute() or not path.name.endswith(f"-{session}.jsonl"):
            return None
        with path.open("rb") as file:
            size = file.seek(0, 2)
            start = file.seek(max(0, size - TAIL_BYTES))
            lines = file.read(TAIL_BYTES).splitlines()
            if start:
                lines = lines[1:]
    except (OSError, TypeError, ValueError):
        return None

    # A history read does not subscribe to live usage. Check only this rollout's
    # bounded tail and require the latest turn's own boundary before using it.
    verified = False
    saw_usage = False
    usage = None
    model = thread.get("model") or ""
    relevant = (b'"turn_context"', b'"task_started"', b'"task_complete"', b'"turn_aborted"',
                b'"token_count"', b'"compacted"', b'"context_compacted"')
    for line in reversed(lines):
        if not any(tag in line for tag in relevant):
            continue
        try:
            record = json.loads(line)
        except (UnicodeError, ValueError):
            continue
        if not isinstance(record, dict) or not isinstance(record.get("payload"), dict):
            continue
        data = record["payload"]
        kind = data.get("type")
        if not saw_usage and (record.get("type") == "compacted" or kind == "context_compacted"):
            return None
        if record.get("type") == "turn_context" and data.get("turn_id"):
            if data["turn_id"] == turn_id:
                verified = True
                model = data.get("model") or model
            break
        if record.get("type") != "event_msg":
            continue
        if kind in ("task_started", "task_complete", "turn_aborted"):
            boundary = data.get("turn_id")
            if boundary and boundary != turn_id:
                break
            verified = verified or boundary == turn_id
            if kind == "task_started":
                break
        if kind == "token_count" and not saw_usage and isinstance(data.get("info"), dict):
            info = data["info"]
            last = info.get("last_token_usage")
            usage = context_counts(last.get("total_tokens") if isinstance(last, dict) else None,
                                   info.get("model_context_window"))
            saw_usage = True
    if verified and usage is not None:
        return {**usage, "turnId": turn_id, "model": model}
    return None
