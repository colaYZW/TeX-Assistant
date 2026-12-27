"""Local deterministic answers used only by public_native.py. No models or credentials."""
import argparse
import json
from pathlib import Path
import queue
import sys
import threading


def emit(**event):
    sys.stdout.buffer.write((json.dumps(event) + '\n').encode())
    sys.stdout.buffer.flush()


def requests(release):
    """Let the test deliver background replies without focusing their tabs."""
    if not release:
        for line in sys.stdin.buffer:
            yield json.loads(line)
        return
    incoming = queue.SimpleQueue()

    def reader():
        try:
            for line in sys.stdin.buffer:
                rpc = json.loads(line)
                incoming.put(rpc)
                if rpc.get('method') == 'close':
                    break
        finally:
            incoming.put(None)

    threading.Thread(target=reader, daemon=True).start()
    gate = Path(release)
    while True:
        if gate and gate.is_file():
            gate = None
            yield None
        try:
            rpc = incoming.get(timeout=0.04)
        except queue.Empty:
            continue
        if rpc is None:
            return
        yield rpc


def run(fixture):
    threads = fixture['threads']
    trace = Path(fixture['trace'])

    def note(event, **fields):
        with trace.open('a', encoding='utf8') as stream:
            stream.write(json.dumps(dict(event=event, **fields)) + '\n')

    note('connected')
    history = {k: row['messages'] for k, row in threads.items()}
    pending = {}
    sent = 0
    deferred = None
    release = fixture.get('release')
    if fixture.get('release') and not fixture.get('delayed'):
        # The fourth request starts without an ID and does not exist in history.
        fourth = threads.pop('delta')
        history.pop('delta')
    if fixture.get('delayed'):
        saved = Path(fixture['saved'])
        if saved.exists():
            history['fresh'] = json.loads(saved.read_text(encoding='utf8'))
            threads['fresh'] = dict(title='新建讨论')
            release = None  # The previous process already sent this reply.

    def complete(chat):
        msg = pending.pop(chat)
        history[chat].append(msg)
        note('answered', chat=chat, turn=msg['turnId'], running=len(pending))
        emit(event='message', threadId=chat, turnId=msg['turnId'], itemId=msg['id'],
             phase='final_answer', text=msg['text'], final=True)
        emit(event='completed', threadId=chat, turnId=msg['turnId'], status='completed')

    for rpc in requests(release):
        if rpc is None:
            if deferred:
                identifier, params = deferred
                client = params['clientMessageId']
                threads['fresh'] = dict(title='新建讨论')
                history['fresh'] = [dict(role='user', text=params['text'], id='new-question',
                                         clientMessageId=client, turnId='first')]
                pending['fresh'] = dict(role='assistant', phase='final_answer', text=fixture['questions']['paper']['answer'],
                                        id='new-answer', turnId='first')
                emit(event='threadCreated', threadId='fresh', title='新建讨论', clientMessageId=client)
                emit(id=identifier, result=dict(threadId='fresh', title='新建讨论', turnId='first',
                                                clientMessageId=client))
                complete('fresh')
                saved.write_text(json.dumps(history['fresh']), encoding='utf8')
                deferred = None
                continue
            # beta has already finished. The third request overlaps its edit.
            for chat in ('alpha', 'gamma', 'delta'):
                complete(chat)
            continue
        action = rpc['method']
        if action == 'close':
            return
        identifier = rpc['id']
        params = rpc.get('params', {})
        key = params.get('threadId')
        if action == 'send' and not key:
            if fixture.get('delayed') and not deferred:
                if params.get('text') != fixture['questions']['paper']['prompt']:
                    raise RuntimeError('Wrong blank-tab draft')
                deferred = identifier, params
                note('awaitingID')
                Path(fixture['started']).touch()
                continue
            if not fixture.get('release') or 'delta' in threads:
                raise RuntimeError('Unexpected thread creation')
            key = 'delta'
            threads[key] = fourth
            history[key] = []
            note('created', chat=key)
            emit(event='threadCreated', threadId=key, title=fourth['title'],
                 clientMessageId=params['clientMessageId'])
        if action.startswith('project') and action != 'projects':
            note('project', method=action)
        if action == 'list':
            result = dict(threads=[dict(id=k, title=v['title']) for k, v in threads.items()],
                          followUpMode='steer')
        elif action == 'preferences':
            result = dict(followUpMode='steer', modelDefaults={})
        elif action == 'models':
            result = dict(models=[dict(id='offline', name='Offline demo', default=True,
                                       efforts=['medium'], defaultEffort='medium', serviceTiers=[])])
        elif action == 'projects':
            result = dict(projects=[])
        elif action == 'read' and key == 'alpha' and fixture.get('paged'):
            older = params.get('cursor') == 'prior'
            if older:
                note('older')
            messages = []
            for j in (range(1, 4) if older else range(4, 44)):
                messages.append(dict(id='q', role='user', turnId=str(j), text=f'Example {j}'))
                if j == 5:
                    messages.append(dict(id='progress', role='assistant', phase='commentary',
                                         turnId=str(j), text='Reading the example.'))
                messages.append(dict(id='a', role='assistant', phase='final_answer',
                                     turnId=str(j), text=(('Example ' * 580) if j == 5 else '') + f'Answer {j}'))
            result = dict(threadId=key, title=threads[key]['title'], latestTurn='43', revision='paper-43',
                          latestTurnStatus='completed', messages=messages, nextCursor='' if older else 'prior')
            if params.get('revision') == 'paper-43':
                result = dict(threadId=key, unchanged=True)
        elif action == 'read' and key in history:
            messages = history[key]
            result = dict(threadId=key, title=threads[key]['title'], messages=messages,
                          latestTurn=messages[-1]['turnId'],
                          latestTurnStatus='inProgress' if key in pending else 'completed')
            if client_id := params.get('deliveryClientId'):
                found = next((m for m in messages if m.get('clientMessageId') == client_id), None)
                if found and key not in pending:
                    result.update(deliveryTurnId=found['turnId'], deliveryTerminal=True,
                                  deliveryTurnStatus='completed',
                                  deliveryMessages=[m for m in messages if m['turnId'] == found['turnId']])
        elif action == 'send' and key in history:
            row = threads[key]
            questions = fixture['questions']
            case = next((name for name, pair in questions.items()
                         if pair['prompt'] == params.get('text')), 'edit')
            context = params.get('context') or {}
            note('send', case=case, chat=key, running=len(pending) + 1,
                 hasDocument=bool(context.get('text')),
                 editToken=bool(params.get('editorEditToken')),
                 projectAccess=bool(params.get('projectFilesVersion') or params.get('projectMain')),
                 requestsEdit=bool(params.get('bindEditorPlan') or params.get('structuredEditorEdits')
                                   or params.get('directEdit') or context.get('editDocument')))
            if key in pending or (case == 'edit' and
                                  (params.get('text') != row['prompt'] or not params.get('editorEditToken'))):
                raise RuntimeError('Unexpected fixture submission')
            sent += 1
            turn = f'turn-{sent}'
            history[key].append(dict(role='user', id=f'question-{sent}', turnId=turn,
                                     clientMessageId=params['clientMessageId'], text=params['text']))
            if case in questions:
                answer = questions[case]['answer']
            else:
                plan = dict(type='texstudio-edit', action='apply', token=params['editorEditToken'],
                            edits=[row['change']])
                fence = chr(96) * 3
                answer = row['answer'] + '\n\n' + fence + 'texstudio-edit\n' + json.dumps(plan) + '\n' + fence
            pending[key] = dict(role='assistant', text=answer, id=f'answer-{sent}',
                                phase='final_answer', turnId=turn)
            if fixture.get('release') and key == 'delta':
                Path(fixture['started']).touch()
            result = dict(threadId=key, turnId=turn, clientMessageId=params['clientMessageId'],
                          title=row['title'])
        elif action == 'fixtureFinish' and key in pending:
            emit(id=identifier, result={'interrupted': False})
            for chat in [key] if fixture.get('release') else list(pending):
                complete(chat)
            continue
        else:
            emit(id=identifier, error=dict(message='Unsupported offline request'))
            continue
        emit(id=identifier, result=result)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--config', type=Path, required=True)
    cfg = json.loads(parser.parse_args().config.read_text(encoding='utf8'))
    if cfg.get('testMode') is not True:
        raise SystemExit('This transport is only for isolated tests.')
    run(cfg['synthetic'])
