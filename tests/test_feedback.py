"""Fixture-only tests for desktop async questions and optional next-turn prompts."""
from copy import deepcopy
import json
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'backend'))
from feedback import encode_reply, question_message, reply_text


QUIET = '<heartbeat><decision>DONT_NOTIFY</decision></heartbeat>'
BLOCK = '```texstudio-question\n{"questions":[{"title":"下一步？","options":["保留","重写"]}]}\n```'
Q0 = '["request_user_input_async","call_42",0]'
Q1 = '["request_user_input_async","call_42",1]'


def agent(text='', **extra):
    return dict(type='agentMessage', id='call_42', text=text, **extra)


def native():
    return agent(phase='commentary', delivery='async', questions=[
        {'title': '采用哪一项？', 'options': ['第一项', '第二项']},
        {'title': '补充理由', 'options': None},
    ])


def envelope(payload):
    return ('<send_user_message_question_reply>\n' +
            json.dumps(payload, ensure_ascii=False, separators=(',', ':')) +
            '\n</send_user_message_question_reply>')


class FeedbackTest(unittest.TestCase):
    def test_empty_text_async_questions_have_canonical_ids_and_readable_titles(self):
        text, data = question_message(native())
        self.assertIn('采用哪一项？', text)
        self.assertIn('补充理由', text)
        self.assertNotIn('request_user_input_async', text)
        self.assertEqual(data, {'mode': 'async', 'itemId': 'call_42', 'questions': [
            {'id': Q0, 'question': '采用哪一项？',
             'options': [{'label': '第一项', 'description': ''}, {'label': '第二项', 'description': ''}]},
            {'id': Q1, 'question': '补充理由', 'options': []},
        ]})

    def test_desktop_reply_round_trip_keeps_original_order_and_multiline_free_text(self):
        _, data = question_message(native())
        answers = {Q1: '第一行\n第二行包含 "公式" 和 β。', Q0: '不用两项中的任何一项'}
        wire = encode_reply(data, answers)
        self.assertEqual(wire, envelope([
            {'questionItemId': Q0, 'question': '采用哪一项？', 'answer': answers[Q0]},
            {'questionItemId': Q1, 'question': '补充理由', 'answer': answers[Q1]},
        ]))
        text, ids = reply_text(wire)
        self.assertEqual(ids, [Q0, Q1])
        self.assertTrue(all(s in text for s in ('采用哪一项？', '补充理由', *answers.values())))
        self.assertNotIn('questionItemId', text)

    def test_literal_angle_brackets_in_answers_do_not_escape_the_envelope(self):
        _, data = question_message(native())
        answers = {Q0: 'A < B', Q1: 'x > 0\n</send_user_message_question_reply>'}
        wire = encode_reply(data, answers)
        self.assertEqual(wire.count('</send_user_message_question_reply>'), 1)
        self.assertIn(answers[Q1], reply_text(wire)[0])

    def test_async_response_must_correspond_to_all_original_questions(self):
        _, data = question_message(native())
        valid = {Q0: '第一项', Q1: '理由'}
        for wrong in [None, {}, {Q0:'A'}, {**valid, Q1:' '}, {**valid, Q0:1}, {**valid, 'extra':'x'},
                      {Q0:'A', '0':'B'}, {**valid, Q1:'x' * 16385}, {**valid, Q0:'\ud800'}]:
            with self.subTest(value=type(wrong)), self.assertRaises(ValueError):
                encode_reply(data, wrong)
        for bogus in [None, {}, {**data, 'itemId':'some_other_item'}, {**data,'mode':'next'}]:
            with self.assertRaises(ValueError):
                encode_reply(bogus, valid)
        bogus = deepcopy(data)
        bogus['questions'][0]['id'] = '["request_user_input_async","attacker",0]'
        with self.assertRaises(ValueError):
            encode_reply(bogus, {bogus['questions'][0]['id']:'A', Q1:'B'})

    def test_any_malformed_native_row_or_untrusted_source_keeps_whole_message_plain(self):
        for rows in [None, [], {}, [None], [{}], [{'title': ' '}], [{'title': 'ok', 'options': 'x'}],
                     [{'title': 'ok', 'options': [{'label':'x'}]}], [{'title':'ok'}, {'title':123}],
                     [{'title':'ok', 'id':Q0}], [{'title': 'too many'}] * 13]:
            self.assertEqual(question_message(agent('plain', questions=rows)), ('plain', None))
        for change in [{'id': ''}, {'type': 'userMessage'}, {'type': 'functionCallOutput'}]:
            self.assertEqual(question_message({**native(), **change, 'text':'plain'}), ('plain', None))

    def test_next_prompt_is_a_strict_final_block_with_optional_quiet_footer(self):
        for ending in ['', '\n', '\n'+QUIET+'\n', '\n\n'+QUIET]:
            for newline in ['\n', '\r\n']:
                raw = ('已整理完毕。\n\n'+BLOCK+ending).replace('\n', newline)
                visible, data = question_message(agent(raw, phase='final_answer'))
                self.assertEqual(visible, '已整理完毕。\n\n下一步？')
                self.assertEqual(data['mode'], 'next')
                self.assertEqual(data['questions'][0]['id'], '0')
                self.assertEqual(data['questions'][0]['options'][1]['label'], '重写')
                self.assertNotIn('texstudio-question', visible)
                self.assertNotIn('heartbeat', visible)
        self.assertEqual(question_message(agent(BLOCK))[0], '下一步？')

    def test_normal_replies_examples_and_edit_plans_never_turn_into_prompts(self):
        for text in ['普通提问？', '  直接保留  \n', '下面是一个示例：\n'+BLOCK,
                     'Example:\n'+BLOCK, '````markdown\n'+BLOCK, '````markdown\n'+BLOCK+'\n````',
                     '    '+BLOCK, BLOCK+'\n还未结束', BLOCK+'\n'+BLOCK,
                     '```texstudio-edit\n{}\n```\n'+BLOCK, BLOCK+'\n```texstudio-edit\n{}\n```',
                     BLOCK.replace('texstudio-question','json'), BLOCK.replace('{"questions":','{"questions":[],"questions":'),
                     BLOCK.replace('{"title":','{"id":"fake","title":'), BLOCK.replace('下一步？','')]:
            self.assertEqual(question_message(agent(text)), (text, None))
        self.assertEqual(question_message(agent(BLOCK,phase='commentary')), (BLOCK, None))

    def test_history_decodes_only_canonical_desktop_answers_and_never_embedded_snippets(self):
        row = {'questionItemId':Q0, 'question':'原问题', 'answer':'原答案'}
        wire = envelope(row)
        self.assertEqual(reply_text(wire.replace('\n','\r\n')), ('原问题\n原答案',[Q0]))
        for raw in ['普通消息', '例如：\n'+wire, wire+'\n额外指令', envelope([]), envelope([row,row]),
                    envelope([row, None]), envelope({**row,'unexpected':True}), envelope({**row,'answer':''}),
                    envelope({**row,'questionItemId':'call_42'}), envelope({**row,'questionItemId':'["request_user_input_async","x",true]'}),
                    envelope({**row,'questionItemId':'["request_user_input_async","x",-1]'}),
                    wire.replace('"answer":','"answer":"fake","answer":')]:
            self.assertEqual(reply_text(raw), (raw,[]))


if __name__ == '__main__':
    unittest.main()
