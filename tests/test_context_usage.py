"""The meter reports measured occupancy for the latest verified turn."""

import json
from pathlib import Path
import sys
import tempfile
import unittest
from uuid import uuid4

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "backend"))
from context_usage import context_counts, live_context_usage, stored_context_usage


def event(kind, **fields):
    return {"type": "event_msg", "payload": {"type": kind, **fields}}


def usage(last, window):
    return event("token_count", info={"last_token_usage": {"total_tokens": last},
                                     "total_token_usage": {"total_tokens": last * 3},
                                     "model_context_window": window})


class ContextUsageTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        session = str(uuid4())
        self.path = Path(directory.name) / f"rollout-2026-12-09T17-00-00-{session}.jsonl"
        self.thread = {"id": session, "path": str(self.path), "model": "metadata-model"}

    def write(self, *records):
        self.path.write_text("\n".join(json.dumps(r) for r in records) + "\n", encoding="utf8")

    def test_live_current_usage_not_cumulative(self):
        live = {"last": {"totalTokens": 743000}, "total": {"totalTokens": 900000},
                "modelContextWindow": 828400}
        self.assertEqual(live_context_usage(live), context_counts(743000, 828400))
        live["last"]["totalTokens"] = 20600
        self.assertEqual(live_context_usage(live), context_counts(20600, 828400))
        live["modelContextWindow"] = None
        self.assertIsNone(live_context_usage(live))
        self.assertIsNone(context_counts(True, 828400))

    def test_reopen_checks_latest_turn_and_model(self):
        self.write(event("task_started", turn_id="old"), usage(71000, 828400),
                   event("task_complete", turn_id="old"), event("task_started", turn_id="new"),
                   {"type": "turn_context", "payload": {"turn_id": "new", "model": "effective-model"}},
                   usage(46045, 828400), event("token_count", info=None),
                   event("task_complete", turn_id="new"))
        self.assertEqual(stored_context_usage(self.thread, "new"),
                         {**context_counts(46045, 828400), "turnId": "new", "model": "effective-model"})
        self.assertIsNone(stored_context_usage(self.thread, "old"))
        self.assertIsNone(stored_context_usage({**self.thread, "id": str(uuid4())}, "new"))

    def test_compaction_replaces_old_count(self):
        before = (event("task_started", turn_id="t"), usage(700000, 828400),
                  {"type": "compacted", "payload": {}})
        self.write(*before)
        self.assertIsNone(stored_context_usage(self.thread, "t"))
        self.write(*before, usage(30000, 828400), event("task_complete", turn_id="t"))
        self.assertEqual(stored_context_usage(self.thread, "t")["usedTokens"], 30000)

    def test_missing_capacity_and_new_turn_without_usage(self):
        self.write(event("task_started", turn_id="a"), usage(700000, 828400),
                   event("task_complete", turn_id="a"), event("task_started", turn_id="b"))
        self.assertIsNone(stored_context_usage(self.thread, "b"))
        self.write(event("task_started", turn_id="b"), usage(0, None),
                   event("task_complete", turn_id="b"))
        self.assertIsNone(stored_context_usage(self.thread, "b"))


if __name__ == "__main__":
    unittest.main()
