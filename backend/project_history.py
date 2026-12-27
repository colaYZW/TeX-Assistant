"""Read local project membership retained by the Codex Desktop migration."""
from contextlib import closing
import json
import os
from pathlib import Path
import sqlite3


def desktop_assignments(project_id=None):
    """Resolve explicit Desktop overrides against the local App Server ID map."""
    home = Path(os.environ.get('CODEX_HOME') or Path.home() / '.codex').resolve()
    try:
        desktop = json.loads((home / '.codex-global-state.json').read_text(encoding='utf-8-sig'))
    except FileNotFoundError:
        return None

    # The migration map is host-specific. Never match projects by name or cwd.
    hosts = desktop.get('app-server-project-id-by-legacy-project-id-by-host', {})
    local_map = next((mapping for host, mapping in hosts.items()
                      if host.startswith('local:') and Path(host[6:]) == home), {})
    if not local_map or (project_id and project_id not in local_map.values()):
        return None

    assigned_hosts = desktop.get('thread-project-membership-host-ids', {})
    assignments = {}
    for thread_id, membership in desktop.get('thread-project-assignments', {}).items():
        if assigned_hosts.get(thread_id, 'local') not in ('local', None):
            continue
        legacy_id = membership.get('projectId')
        if membership.get('projectKind') == 'local' and legacy_id in local_map:
            assignments[thread_id] = local_map[legacy_id]
    assignments.update({thread_id: None for thread_id in desktop.get('projectless-thread-ids', [])})
    return assignments


def local_project_page(project_id, limit, cursor, search):
    """Use explicit Desktop assignments alongside App Server membership."""
    assignments = desktop_assignments(project_id)
    if not assignments:
        return None

    home = Path(os.environ.get('CODEX_HOME') or Path.home() / '.codex').resolve()
    # Query the local index by ID, including legacy records outside the first history page.
    # A Desktop override takes precedence when that Desktop has explicitly moved a thread.
    db = Path(os.environ.get('CODEX_SQLITE_HOME') or home) / 'state_5.sqlite'
    last_recency, last_id = json.loads(cursor) if cursor else (None, None)
    try:
        with closing(sqlite3.connect(db.resolve().as_uri() + '?mode=ro', uri=True, timeout=3)) as conn:
            conn.row_factory = sqlite3.Row
            conn.create_function('fold_title', 1, str.casefold, deterministic=True)
            rows = conn.execute("""
                WITH legacy AS (
                    SELECT key AS id, value AS project_id FROM json_each(?)
                ), candidates AS (
                    SELECT t.id, t.cwd,
                           COALESCE(NULLIF(t.name, ''), NULLIF(t.preview, ''),
                                    NULLIF(t.title, ''), '未命名对话') AS title,
                           CASE WHEN l.id IS NULL THEN t.project_id ELSE l.project_id END AS project_id,
                           COALESCE(t.recency_at_ms, t.recency_at * 1000,
                                    t.updated_at_ms, t.updated_at * 1000, 0) AS recency
                      FROM threads AS t LEFT JOIN legacy AS l ON l.id = t.id
                     WHERE t.archived = 0
                )
                SELECT id, cwd, title, project_id, recency
                  FROM candidates
                 WHERE project_id IS ? AND instr(fold_title(title), ?) > 0
                   AND (? IS NULL OR (recency, id) < (?, ?))
                 ORDER BY recency DESC, id DESC
                 LIMIT ?
            """, (json.dumps(assignments), project_id or None, search.casefold(),
                  last_recency, last_recency, last_id, limit + 1)).fetchall()
    except sqlite3.Error as error:
        raise RuntimeError('无法读取 Codex 本机项目对话索引，请重试。') from error

    page = rows[:limit]
    next_cursor = json.dumps([page[-1]['recency'], page[-1]['id']]) if len(rows) > limit else None
    return {
        'threads': [{'id': row['id'], 'cwd': row['cwd'], 'title': row['title'],
                     'projectId': row['project_id'], 'recencyAt': row['recency'] // 1000,
                     'status': {}} for row in page],
        'nextCursor': next_cursor,
    }
