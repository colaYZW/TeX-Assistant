"""Private stdin/stdout bridge between the dock and Codex App Server."""
from concurrent.futures import ThreadPoolExecutor
import argparse
import json
from pathlib import Path
import sys
import threading

from appserver import BOUND_EDITOR, Conversations, RpcError, SteerRejected, UnconfirmedDelivery
from desktop_ipc import follow_up_mode
from project_files import ProjectFiles


def attachment_paths(paths, directory):
    if not isinstance(paths, list) or len(paths) > 10:
        raise RpcError('每条消息最多可附 10 张图片。草稿已保留。')
    for name in paths:
        path = Path(name)
        if not path.is_absolute() or path.suffix.lower() != '.png' or path.resolve().parent != directory:
            raise RpcError('图片附件位置无效，请重新粘贴。草稿已保留。')
    return paths


def editor_binding(params):
    token = params.get('editorEditToken', '')
    return BOUND_EDITOR if isinstance(token, str) and token.strip() and params.get('bindEditorPlan') is True else ''


def prepare_submission(params, *, correction=False):
    """Only the native editor can bind a fresh request to its live snapshot."""
    context = params.get('context')
    if isinstance(context, dict):
        # Rebuild any project grant from the user's current request.
        context.pop('_projectFiles', None)
    binding = editor_binding(params)
    if not binding or not params.get('clientMessageId'):
        return ''
    if correction:
        # The original snapshot stays on the same running turn.
        return binding if params.get('threadId') and params.get('turnId') else ''
    if (not isinstance(context, dict) or context.get('scope') not in ('selection', 'document')
            or not isinstance(context.get('text'), str) or not context['text']
            or not isinstance(context.get('file'), str) or Path(context['file']).suffix.lower() != '.tex'
            or not isinstance(params.get('text'), str) or not params['text'].strip()):
        return ''
    return binding


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--config', type=Path, required=True)
    args = parser.parse_args()
    config = json.loads(args.config.read_text(encoding='utf-8-sig'))
    state = Path(config.get('stateDirectory') or Path(config['applicationRoot']) / 'state')
    images_dir = (state / 'images').resolve()
    output_lock = threading.Lock()
    closing = threading.Event()

    def emit(value):
        if closing.is_set():
            return
        with output_lock:
            sys.stdout.buffer.write((json.dumps(value, ensure_ascii=False) + '\n').encode('utf8'))
            sys.stdout.buffer.flush()

    conversations = Conversations(emit, config.get('codexExecutable'), state_directory=state)
    projects = ProjectFiles(state)

    def dispatch(request):
        identifier = request.get('id')
        params = request.get('params') or {}
        steer_mode='uncertain'
        try:
            method = request['method']
            if method == 'list':
                if params.get('userInputVersion') == 1:
                    conversations.enable_user_input()
                result = conversations.list(params.get('limit', 100), params.get('cursor'), params.get('search', ''), params.get('projectId'))
                result['followUpMode'] = follow_up_mode()
            elif method == 'projects':
                result = conversations.projects()
            elif method == 'preferences':
                result = {'followUpMode': follow_up_mode()}
                if 'cwd' in params:
                    result['modelDefaults'] = conversations.model_defaults(params['cwd'])
            elif method == 'models':
                result = conversations.models(params.get('provider', ''))
                if 'provider' not in params:
                    for model in result['models']:
                        model['supportsFast'] = any(tier['id'] == 'priority' for tier in model['serviceTiers'])
            elif method == 'read':
                result = conversations.read(params['threadId'], params.get('cursor'),
                                            revision=params.get('revision'), after_turn=params.get('afterTurn'),
                                            delivery_id=params.get('deliveryClientId'),
                                            include_context_usage=params.get('contextUsage') is True)
            elif method == 'send':
                if 'questionSource' in params:
                    conversations.validate_followup(params.get('threadId'), params['questionSource'])
                params['images'] = attachment_paths(params.get('images', []), images_dir)
                binding = prepare_submission(params)
                if binding:
                    projects.begin(params)
                result = conversations.start(params['text'], params.get('threadId', ''), params.get('context'),
                                             ephemeral=bool(config.get('testMode') and config.get('testEphemeral')),
                                             model=params.get('model'), effort=params.get('effort'),
                                             service_tier=params.get('serviceTier'), editor_token=binding,
                                             structured_edits=bool(binding) and params.get('structuredEditorEdits') is True,
                                             quiet_completion=params.get('quietCompletion') is True,
                                             project_id=params.get('projectId'), project_cwd=params.get('projectCwd'),
                                             client_message_id=params.get('clientMessageId', ''),
                                             images=params['images'])
                if binding:
                    projects.bind(params, result)
            elif method == 'projectCommit':
                result = projects.commit(params)
            elif method in ('projectVerify', 'projectUndo'):
                result = projects.restore(params, verify_only=method == 'projectVerify')
            elif method == 'steer':
                binding = prepare_submission(params, correction=True)
                if binding:
                    steer_mode = projects.prepare_steer(params)
                else:
                    projects.cancel(params)
                    steer_mode = 'none'
                result = conversations.steer(params['text'], params['threadId'], params['turnId'],
                                             client_message_id=params.get('clientMessageId', ''),
                                             images=attachment_paths(params.get('images', []), images_dir),
                                             editor_token=binding)
                if (result.get('turnId')!=params['turnId'] or
                    result.get('threadId',params['threadId'])!=params['threadId'] or
                    result.get('clientMessageId',params.get('clientMessageId'))!=params.get('clientMessageId')):
                    raise UnconfirmedDelivery('纠正确认与发送记录不一致。')
                result.update(projects.finish_steer(params,steer_mode,'accepted'))
            elif method == 'interrupt':
                projects.cancel(params)
                result = conversations.interrupt(params['threadId'], params.get('turnId'))
            elif method == 'answerAsyncQuestion':
                result = conversations.answer_async_question(params)
            elif method == 'answerUserInput':
                result = conversations.answer_user_input(params)
            else:
                raise ValueError('未知请求。')
            if method in ('send', 'steer') and params.get('clientMessageId'):
                result = {**result, 'clientMessageId': params['clientMessageId']}
            emit({'id': identifier, 'result': result})
        except Exception as error:
            failure = {'id': identifier, 'error': {'message': str(error)}}
            if request.get('method') in ('send', 'steer', 'answerAsyncQuestion'):
                failure['result'] = {'delivery': 'uncertain' if isinstance(error, UnconfirmedDelivery) else 'rejected'}
                if request.get('method')=='steer':
                    if not isinstance(error,(RpcError,ValueError)):
                        failure['result']['delivery']='uncertain'
                    failure['result'].update(projects.finish_steer(params,steer_mode,failure['result']['delivery']))
                if isinstance(error, SteerRejected):
                    failure['result']['steerReason'] = error.reason
            emit(failure)

    # Waiting for a Desktop queue receipt can take a full turn. Keep a separate
    # pool for history, stop and steer requests from other visible chats.
    sends = ThreadPoolExecutor(max_workers=4)
    controls = ThreadPoolExecutor(max_workers=3)
    try:
        for line in sys.stdin.buffer:
            if len(line) > 4 * 1024 * 1024:
                continue
            try:
                value = json.loads(line)
            except (ValueError, UnicodeError):
                continue
            if value.get('method') == 'close':
                break
            executor = sends if value.get('method') == 'send' else controls
            executor.submit(dispatch, value)
    finally:
        closing.set()
        conversations.close()
        sends.shutdown(wait=True, cancel_futures=True)
        controls.shutdown(wait=True, cancel_futures=True)


if __name__ == '__main__':
    main()
