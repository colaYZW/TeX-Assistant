"""Exercise the real history, follower and feedback routing code on local fixtures."""
import json
import sys
import threading
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'backend'))
from answer_route import AnswerGuard, open_questions, prepare_answer, submitted_answers
from appserver import (Conversations, QUIET_COMPLETION_FOOTER, RpcError, RpcRejected, SteerRejected,
                       UnconfirmedDelivery, history_messages, queue_completion_note)
from feedback import reply_text


CLIENT = '00000000-0000-4000-8000-000000000001'
TITLE = '下一步是否按 $demo-writing 调整证明？'
ANSWER = '先不改，仅讨论 $another-skill。'
QID = '["request_user_input_async","call-1",0]'
WRAPPER = '<send_user_message_question_reply>\n' + json.dumps(
    [{'questionItemId': QID, 'question': TITLE, 'answer': ANSWER}],
    ensure_ascii=False, separators=(',', ':')) + '\n</send_user_message_question_reply>'
NEXT = '根据你的选择继续。\n```texstudio-question\n{"questions":[{"title":"保留原文？"}]}\n```'


def question(item_id='call-1'):
    return {'type':'agentMessage', 'id':item_id, 'text':'', 'delivery':'async', 'phase':'commentary',
            'questions':[{'title':TITLE,'options':['直接改','先讨论']}]}


def answer(kind='userMessage', text=WRAPPER):
    return {'id':'user-1', 'type':kind, 'clientId':CLIENT,
            'input' if kind == 'steeringUserMessage' else 'content':[{'type':'text','text':text}]}


def turn(*items, status='inProgress', key='turn-1'):
    return {'id':key, 'status':status, 'items':list(items)}


def request(**values):
    return {'threadId':'doc-1', 'turnId':'turn-1', 'itemId':'call-1',
            'clientMessageId':CLIENT, 'answers':{QID:ANSWER}, **values}


class AnswerRouteTest(unittest.TestCase):
    def setUp(self):
        self.events = []
        self.client = Conversations(self.events.append, rpc=Mock(), desktop=Mock())
        self.client.history_rpc = Mock()
        self.client.enable_user_input()
        self.client._desktop_assignments = Mock(return_value={})
        self.client._with_skill_inputs = Mock(side_effect=AssertionError('Question text invoked a skill'))

    def test_original_question_item_controls_the_destination_and_title(self):
        current = turn(question(), question('call-2'))
        self.assertEqual(prepare_answer(current,request(question='替换问题', text='替换答案')), WRAPPER)
        for bad in (request(turnId='other'), request(itemId='foreign'), request(itemId='call-2'),
                    request(answers={'0':ANSWER}), request(answers={QID:''})):
            with self.subTest(item=bad['itemId']),self.assertRaises(ValueError):
                prepare_answer(current, bad)

    def test_do_not_offer_acknowledged_failed_or_cancelled_prompts_again(self):
        for kind in ('userMessage','steeringUserMessage'):
            self.assertEqual(submitted_answers(answer(kind)), [QID])
            current = turn(question(),answer(kind),question('call-2'))
            self.assertEqual([v['itemId'] for v in open_questions(current)], ['call-2'])
            with self.assertRaises(ValueError):
                prepare_answer(current,request())
        self.assertFalse(submitted_answers(answer('toolResult')))
        self.assertFalse(submitted_answers(answer(text='Quoted sample\n'+WRAPPER)))
        for status in ('interrupted','failed','cancelled'):
            self.assertFalse(open_questions(dict(turn(question(),status=status), completedAt=55)))

    def test_next_question_cannot_be_steered_as_a_tool_answer(self):
        current = turn({'id':'call-1','type':'agentMessage','text':NEXT,'phase':'final_answer'},status='completed')
        self.assertEqual(open_questions(current)[0]['mode'],'next')
        with self.assertRaises(ValueError):
            prepare_answer(current,request())
        self.assertIsNone(prepare_answer(turn(question(),status='completed'),request()))

    def test_followup_checks_latest_turn_before_starting_a_new_one(self):
        source=dict(turnId='turn-1',itemId='call-1',mode='async')
        cases=[(turn(question(),status='completed'),True),
               (turn(question(),answer(),status='completed'),False),
               (turn(question(),key='turn-2',status='completed'),False),
               (turn(question(),status='inProgress'),False),
               (turn(question(),status='interrupted'),False)]
        for current, allowed in cases:
            self.client.history_rpc.request.return_value={'data':[current]}
            if allowed:
                self.client.validate_followup('doc-1',source)
            else:
                with self.assertRaises(RpcError):
                    self.client.validate_followup('doc-1',source)
        self.assertFalse(self.client.rpc.request.called)

    def test_structured_followup_is_never_sent_to_a_newer_question(self):
        current=turn({'id':'call-1','type':'agentMessage','text':NEXT,'phase':'final_answer'},status='completed')
        self.client.history_rpc.request.return_value={'data':[current]}
        self.client.validate_followup('doc-1',dict(turnId='turn-1',itemId='call-1',mode='next'))
        with self.assertRaises(RpcError):
            self.client.validate_followup('doc-1',dict(turnId='turn-1',itemId='call-2',mode='next'))
        self.client.active['doc-1']='turn-2'
        with self.assertRaises(RpcError):
            self.client.validate_followup('doc-1',dict(turnId='turn-1',itemId='call-1',mode='next'))

    def test_history_hides_only_structured_replies_and_preserves_client_identity(self):
        for kind in ('userMessage','steeringUserMessage'):
            user = answer(kind)
            parts = user.get('content') or user['input']
            parts.append({'type':'inputText','text':queue_completion_note(CLIENT, questions=True)})
            items = history_messages([turn(question(), user, {
                'type':'agentMessage','id':'next','text':NEXT+'\n'+QUIET_COMPLETION_FOOTER})])
            self.assertEqual([m['role'] for m in items],['assistant','user','assistant'])
            self.assertIn(TITLE,items[0]['text'])
            self.assertIn(ANSWER,items[1]['text'])
            self.assertEqual(items[1]['clientMessageId'],CLIENT)
            self.assertIn('保留原文？',items[2]['text'])
            transcript = '\n'.join(m['text'] for m in items)
            for marker in ('texstudio-question','send_user_message_question_reply','questionItemId',
                           'request_user_input_async','<heartbeat>'):
                self.assertNotIn(marker,transcript)

    def test_history_only_uses_unanswered_questions_in_the_latest_turn(self):
        older = turn(question('old-item'), key='old-turn',status='completed')
        current = turn(question(),answer(),question('call-2'))
        self.client.history_rpc.request.side_effect = [
            {'thread':{}}, {'data':[current,older]}, {'thread':{}}, {'data':[older]}]
        latest = self.client.read('doc-1')
        self.assertEqual(latest['latestTurn'],'turn-1')
        self.assertEqual([v['itemId'] for v in latest['openQuestions']],['call-2'])
        self.assertFalse(self.client.read('doc-1',cursor='older').get('openQuestions'))

    def test_direct_active_response_steers_only_the_original_turn_and_skips_skill_inference(self):
        self.client.active['doc-1'] = 'turn-1'
        rpc = self.client.rpc.request
        rpc.side_effect = [{'data':[turn(question())]}, {'turnId':'turn-1'}]
        response = self.client.answer_async_question(request())
        self.assertEqual(response, {'accepted':True,'turnId':'turn-1'})
        self.assertEqual([c.args[0] for c in rpc.call_args_list],['thread/turns/list','turn/steer'])
        self.assertEqual(rpc.call_args_list[0].args[1]['itemsView'],'full')
        sent = rpc.call_args_list[-1].args[1]
        self.assertEqual(sent, {'threadId':'doc-1','expectedTurnId':'turn-1','clientUserMessageId':CLIENT,
                                'input':[{'type':'text','text':WRAPPER}]})
        self.client.history_rpc.request.assert_not_called()
        self.client._with_skill_inputs.assert_not_called()

    def test_changed_or_answered_items_cannot_fall_through_to_a_new_turn(self):
        self.client.active['doc-1'] = 'turn-1'
        rpc = self.client.rpc.request
        for current in (turn(question(),key='new-turn'), turn(question('wrong-item')),
                        turn(question(),answer()),turn(question(),status='completed')):
            rpc.reset_mock()
            rpc.return_value = {'data':[current]}
            with self.assertRaises(SteerRejected):
                self.client.answer_async_question(request())
            self.assertTrue(all(c.args[0]=='thread/turns/list' for c in rpc.call_args_list))
        self.client.desktop.steer.assert_not_called()

    def test_desktop_owner_receives_exact_turn_and_client_ids(self):
        self.client.relayed['doc-1'] = ('owner','turn-1')
        self.client.history_rpc.request.return_value = {'data':[turn(question())]}
        self.client.desktop.steer.return_value = {'turnId':'turn-1'}
        self.assertTrue(self.client.answer_async_question(request())['accepted'])
        self.client.desktop.steer.assert_called_once_with('doc-1','owner',[{'type':'text','text':WRAPPER}],
            client_id=CLIENT,expected_turn='turn-1',additional_context={})
        self.client._with_skill_inputs.assert_not_called()
        self.client.rpc.request.assert_not_called()

    def test_desktop_handoff_rechecks_turn_after_observing_the_question(self):
        self.client.relayed['doc-1'] = ('owner','turn-1')
        self.client.history_rpc.request.side_effect = [
            {'data':[turn(question())]}, {'data':[turn(question(),key='new-turn')]}]
        with self.assertRaises(SteerRejected):
            self.client.answer_async_question(request())
        self.client.desktop.steer.assert_not_called()

    def test_queue_without_control_does_not_requeue_a_question_answer(self):
        self.client.relayed['doc-1'] = (None,'turn-1')
        page = {'data':[turn(question())]}
        rpc = self.client.history_rpc.request
        rpc.side_effect = [page,page,RpcRejected('thread not loaded'),page]
        with self.assertRaises(SteerRejected) as rejected:
            self.client.answer_async_question(request())
        self.assertEqual(rejected.exception.reason,'desktopOwner')
        self.assertEqual([c.args[0] for c in rpc.call_args_list],
                         ['thread/turns/list','thread/turns/list','turn/steer','thread/turns/list'])

    def test_mismatched_ack_remains_uncertain_without_an_automatic_second_send(self):
        self.client.active['doc-1'] = 'turn-1'
        rpc = self.client.rpc.request
        rpc.side_effect = [{'data':[turn(question())]}, {'turnId':'wrong-turn'}]
        with self.assertRaises(UnconfirmedDelivery):
            self.client.answer_async_question(request())
        self.assertEqual([c.args[0] for c in rpc.call_args_list],['thread/turns/list','turn/steer'])

    def test_follower_detects_late_questions_and_desktop_answers_once_each(self):
        self.client.relayed['doc-1'] = ('owner','turn-1')
        early = {**question(), 'questions':None}
        answered = turn(question(),answer('steeringUserMessage'))
        views = [turn(early),turn(question()),turn(question()),answered,answered,{**answered,'status':'completed'}]
        with patch.object(self.client,'_find_desktop_turn',side_effect=views), \
                patch.object(self.client.closing,'wait',side_effect=[False]*len(views)+[True]):
            self.client._follow_desktop_turn('doc-1','owner','turn-1')
        offers = [e for e in self.events if e.get('question')]
        self.assertEqual(len(offers),1)
        self.assertEqual(offers[0]['question']['questions'][0]['id'],QID)
        self.assertEqual(offers[0]['text'],TITLE)
        confirmations = [e for e in self.events if e['event']=='questionAnswered']
        self.assertEqual(len(confirmations),1)
        self.assertEqual(confirmations[0]['answeredIds'],[QID])
        self.assertEqual(self.events[-1]['status'],'completed')
        self.assertNotIn('doc-1',self.client.relayed)

    def test_legacy_clients_do_not_gain_automatic_reply_authority(self):
        self.client.user_input_enabled = False
        self.client._emit_agent_message('doc-1','turn-1',question())
        self.assertNotIn('question',self.events[-1])
        with self.assertRaises(RpcError):
            self.client.answer_async_question(request())
        self.client.history_rpc.request.assert_not_called()

    def test_partial_answer_keeps_the_second_questions_original_index(self):
        original = question()
        original['questions'].append({'title':'还要核对公式吗？'})
        current = turn(original, answer('steeringUserMessage'))
        second = '["request_user_input_async","call-1",1]'
        packet, = open_questions(current)
        self.assertEqual([q['id'] for q in packet['questions']], [second])
        visible,ids = reply_text(prepare_answer(current,request(answers={second:'需要'})))
        self.assertEqual(ids,[second])
        self.assertIn('还要核对公式吗？',visible)
        self.assertNotIn(TITLE,visible)
        with self.assertRaises(ValueError):
            prepare_answer(current,request(answers={QID:'覆盖已有答案',second:'需要'}))

    def test_legacy_queue_notes_remain_hidden_but_lookalike_user_text_is_preserved(self):
        for note in (queue_completion_note(CLIENT), queue_completion_note(CLIENT,questions=True),
                     queue_completion_note(CLIENT,questions=True,quiet=False),
                     'TeXstudio 文稿快照（只读）\nC:/fixture/relay-contexts/'+CLIENT+'.json'):
            user = answer(text='普通提问')
            user['content'].append({'type':'text','text':note})
            self.assertEqual(history_messages([turn(user)])[0]['text'],'普通提问')
        lookalike = queue_completion_note(CLIENT)+'\n用户实际写下来的文字'
        self.assertEqual(history_messages([turn(answer(text=lookalike))])[0]['text'],lookalike)

    def test_only_exact_desktop_relay_can_reconcile_an_unfinished_interrupted_read(self):
        current = turn(question(),status='interrupted')
        self.client.relayed['doc-1'] = (None,'turn-1')
        view = self.client._question_turn('doc-1',current)
        self.assertTrue(open_questions(view))
        self.assertFalse(open_questions(self.client._question_turn('doc-2',current)))
        self.assertFalse(open_questions(self.client._question_turn('doc-1',{**current,'completedAt':42})))
        self.assertFalse(open_questions(self.client._question_turn('doc-1',{**current,'id':'stale-turn'})))

    def test_ephemeral_only_uses_original_active_agent_question_and_cleans_up(self):
        self.client.active['doc-1']='turn-1'
        self.client.ephemeral.add('doc-1')
        rpc=self.client.rpc.request
        rpc.return_value={'turnId':'turn-1'}
        with self.assertRaises(SteerRejected):
            self.client.answer_async_question(request())
        self.client._notification('item/completed',{'threadId':'doc-1','turnId':'turn-1','item':question()})
        self.assertEqual(self.events[-1]['phase'],'question')
        self.assertEqual(self.events[-1]['question']['questions'][0]['id'], QID)
        for invalid in (request(itemId='call-2'),request(turnId='turn-2'),request(answers={'fake':'A'})):
            with self.assertRaises(SteerRejected):
                self.client.answer_async_question(invalid)
        rpc.assert_not_called()
        self.assertTrue(self.client.answer_async_question(request())['accepted'])
        self.assertEqual(rpc.call_count,1)
        self.assertEqual(rpc.call_args.args[0],'turn/steer')
        self.assertEqual(rpc.call_args.args[1]['input'][0]['text'],WRAPPER)
        self.client.history_rpc.request.assert_not_called()
        with self.assertRaises(SteerRejected):
            self.client.answer_async_question(request())
        with patch.object(self.client,'_release_after_turn'):
            self.client._notification('turn/completed', {'threadId':'doc-1','turn':turn(status='completed')})
        self.assertNotIn('doc-1', self.client.ephemeral_questions)
        with self.assertRaises(SteerRejected):
            self.client.answer_async_question(request())
        self.assertEqual(rpc.call_count,1)

    def test_non_ephemeral_question_is_always_checked_against_latest_live_history(self):
        self.client.active['doc-1']='turn-1'
        self.client._emit_agent_message('doc-1','turn-1',question())
        self.assertEqual(self.client.ephemeral_questions,{})
        self.client.rpc.request.return_value={'data': [turn(question(),answer())]}
        with self.assertRaises(SteerRejected):
            self.client.answer_async_question(request())
        self.assertEqual(self.client.rpc.request.call_args.args[0],'thread/turns/list')
        self.assertEqual(self.client.rpc.request.call_count,1)

    def test_same_answer_cannot_send_twice_while_first_is_in_flight_or_confirmed(self):
        entered=threading.Event()
        release=threading.Event()
        self.client.active['doc-1']='turn-1'

        def fake_rpc(method, params, timeout):
            if method=='thread/turns/list':
                return {'data':[turn(question())]}
            self.assertEqual(method,'turn/steer')
            entered.set()
            if not release.wait(3):
                raise AssertionError('Test worker did not release first call')
            return {'turnId':'turn-1'}

        self.client.rpc.request.side_effect=fake_rpc
        with ThreadPoolExecutor(max_workers=2) as pool:
            first=pool.submit(self.client.answer_async_question,request())
            try:
                self.assertTrue(entered.wait(2))
                duplicate=pool.submit(self.client.answer_async_question,request(clientMessageId=''))
                with self.assertRaises(UnconfirmedDelivery):
                    duplicate.result(timeout=2)
            finally:
                release.set()
            self.assertTrue(first.result(timeout=2)['accepted'])
        with self.assertRaises(SteerRejected):
            self.client.answer_async_question(request())
        self.assertEqual(sum(c.args[0]=='turn/steer' for c in self.client.rpc.request.call_args_list),1)
        self.assertNotIn(ANSWER,repr(self.client.answer_guard._states))
        self.client.history_rpc.request.side_effect=[{'thread':{}},{'data':[turn(question())]}]
        self.assertFalse(self.client.read('doc-1')['openQuestions'])

    def test_missing_receipt_suppresses_retries_even_if_history_is_still_stale(self):
        self.client.active['doc-1']='turn-1'
        rpc=self.client.rpc.request
        page={'data':[turn(question())]}
        rpc.side_effect=[page,RpcError('disconnect'),page]
        for _ in range(2):
            with self.assertRaises(UnconfirmedDelivery):
                self.client.answer_async_question(request())
        self.assertEqual(sum(c.args[0]=='turn/steer' for c in rpc.call_args_list),1)
        self.assertNotIn(ANSWER,repr(self.client.answer_guard._states))

    def test_explicit_rejection_allows_deliberate_retry_after_a_fresh_check(self):
        self.client.active['doc-1']='turn-1'
        rpc=self.client.rpc.request
        page={'data':[turn(question())]}
        rpc.side_effect=[page,RpcRejected('temporarily rejected'),page,{'turnId':'turn-1'}]
        with self.assertRaises(RpcError):
            self.client.answer_async_question(request())
        self.assertTrue(self.client.answer_async_question(request())['accepted'])
        self.assertEqual([c.args[0] for c in rpc.call_args_list],['thread/turns/list','turn/steer']*2)

    def test_claim_store_is_bounded_by_128_and_uses_thread_and_turn_scope(self):
        guard=AnswerGuard()
        key,_=guard.claim('original','turn-1','item',[QID])
        self.assertEqual(guard.claim('original','turn-1','item',[QID,'other']),(None,'pending'))
        self.assertIsNotNone(guard.claim('original','turn-2','item',[QID])[0])
        for index in range(160):
            another,previous=guard.claim(str(index),'turn-1','item',[QID])
            self.assertIsNone(previous)
            guard.finish(another,'accepted')
        self.assertEqual(len(guard._states),128)
        self.assertIn(key,guard._states)
        self.assertEqual(guard.claim('original','turn-1','item',[QID]),(None,'pending'))


if __name__=='__main__':
    unittest.main()
