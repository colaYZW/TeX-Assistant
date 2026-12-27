from pathlib import Path
from tempfile import TemporaryDirectory
from unittest import TestCase, mock
import json
import sqlite3
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'backend'))
from project_history import local_project_page
from appserver import Conversations


class ProjectHistoryTests(TestCase):
    def test_all_projects_and_open_chat_use_desktop_assignments_and_activity_times(self):
        rpc = mock.Mock()
        rpc.request.side_effect = [
            {'data': [{'id': 'first', 'name': 'Current', 'projectId': 'old', 'recencyAt': 123, 'updatedAt': 100},
                      {'id': 'other', 'name': 'Another', 'projectId': 'old', 'updatedAt': 98}]},
            {'thread': {'id': 'first', 'projectId': 'old'}}, {'data': []},
        ]
        side = Conversations(lambda event: None, rpc=rpc)
        with mock.patch('appserver.desktop_assignments', return_value={'first': 'actual', 'other': None}):
            rows = side.list()['threads']
            self.assertEqual([(row['projectId'], row['recencyAt']) for row in rows], [('actual', 123), (None, 98)])
            self.assertEqual(side.read('first')['projectId'], 'actual')

    def test_legacy_and_native_members_have_stable_pages_and_scoped_search(self):
        with TemporaryDirectory() as directory:
            home = Path(directory).resolve()
            desktop = {
                'app-server-project-id-by-legacy-project-id-by-host': {
                    'local:' + str(home): {'old': 'new', 'other-old': 'other'},
                },
                'thread-project-assignments': {
                    'legacy': {'projectKind': 'local', 'projectId': 'old'},
                    'archived': {'projectKind': 'local', 'projectId': 'old'},
                    'moved': {'projectKind': 'local', 'projectId': 'other-old'},
                },
                'projectless-thread-ids': ['removed'],
            }
            (home / '.codex-global-state.json').write_text(json.dumps(desktop), encoding='utf8')
            db = sqlite3.connect(home / 'state_5.sqlite')
            with db:
                db.execute("""CREATE TABLE threads (
                    id, name, preview, title, project_id, archived, cwd,
                    recency_at_ms, recency_at, updated_at_ms, updated_at
                )""")
                db.executemany('INSERT INTO threads VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)', [
                    ('native', 'Native member', '', '', 'new', 0, 'same-folder', 20000, None, None, None),
                    ('legacy', '', 'LEGACY member', '', None, 0, 'same-folder', 20000, None, None, None),
                    ('moved', 'Legacy moved out', '', '', 'new', 0, 'same-folder', 30, None, None, None),
                    ('removed', 'No longer grouped', '', '', 'new', 0, 'same-folder', 30, None, None, None),
                    ('not-member', 'Legacy same cwd', '', '', None, 0, 'same-folder', 30, None, None, None),
                    ('archived', 'Archived', '', '', None, 1, 'same-folder', 30, None, None, None),
                ])
            db.close()
            with mock.patch.dict('os.environ', {'CODEX_HOME': directory, 'CODEX_SQLITE_HOME': directory}):
                first = local_project_page('new', 1, None, '')
                second = local_project_page('new', 1, first['nextCursor'], '')
                self.assertEqual([row['id'] for row in first['threads'] + second['threads']], ['native', 'legacy'])
                self.assertEqual(first['threads'][0]['recencyAt'], 20)
                self.assertIsNone(second['nextCursor'])
                self.assertEqual([row['id'] for row in local_project_page('new', 20, None, 'legacy')['threads']], ['legacy'])
                self.assertIsNone(local_project_page('api-only-project', 20, None, ''))
