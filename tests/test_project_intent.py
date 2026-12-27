"""Exercise the actual per-turn destination grants using synthetic files only."""
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from uuid import uuid4

sys.path[:0] = [str(Path(__file__).resolve().parents[1]/'backend'), str(Path(__file__).parent)]
from project_files import ProjectFiles, intent

LIVE_PROMPT = (
    '请直接将当前 TeXstudio 虚构样例项目根目录的 a.png 和 b.png 左右并排组合成一页 PDF，'
    '新建 figures/group.pdf，保留两张图，左右分图说明依次为 Panel A 和 Panel B。'
    '在同一轮直接修改当前子文件，仅将 Place figure here. 这一整行替换为下面的 LaTeX 源码，'
    '其余各行原样保留。依照本轮 TeXstudio 的项目文件协议提交文件和正文修改，'
    '不使用命令行或其他工具，编译由 TeXstudio 自动完成。\n'
    r'\begin{figure}[htbp]\centering\includegraphics[width=.90\linewidth]{figures/group.pdf}'
    r'\caption{Isolated experiment.}\end{figure}'
)


class ProjectIntentTest(unittest.TestCase):
    def setUp(self):
        temp=TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root=Path(temp.name).resolve()/'project'
        (self.root/'figures').mkdir(parents=True)
        (self.root/'parts').mkdir()
        for f in ('paper.tex','parts/section.tex','a.png','b.png','current.bib','figures/comparison.pdf'):
            (self.root/f).write_bytes(b'fixture')
        self.host=ProjectFiles(self.root.parent/'private')

    def inventory(self,text):
        ctx={'file':str(self.root/'parts/section.tex'),'text':'fixture'}
        request=dict(projectFilesVersion=1, bindEditorPlan=True, clientMessageId=str(uuid4()),
                     projectMain=str(self.root/'paper.tex'), text=text, context=ctx)
        self.host.begin(request)
        return ctx.get('_projectFiles',{}).get('inventory',{})

    def targets(self,text,files=(),types=()):
        info=self.inventory(text)
        self.assertEqual(set(info.get('namedOutputs',[])),set(files),text)
        self.assertEqual(set(info.get('newTypes',[])),set(types),text)

    def test_production_native_prompts(self):
        self.targets('请将项目里的 a.png 和 b.png 合并成组图，生成 figures/group.pdf 并直接插入当前正文。',['figures/group.pdf'])
        self.targets('请在本项目中新建 refs.bib，写入一条测试文献，先别编译。',['refs.bib'])
        (self.root/'refs.bib').write_bytes(b'bibliography')
        self.targets('请修改 refs.bib 的标题，并创建 appendix.tex、plot.py 和 figures/preview.png，先别编译。',
                     ['refs.bib','appendix.tex','plot.py','figures/preview.png'])
        self.targets('直接生成 figures/staged.pdf 并插入正文替换图片占位符。',['figures/staged.pdf'])
        self.targets('请创建 allowed.bib 和 ../outside.bib，同时直接修改正文。',['allowed.bib'])
        self.assertIsNone(intent('请只讨论如何创建 example.bib，不要写入或修改任何文件。'))

    def test_live_prompt_never_grants_source_or_active_tex_permissions(self):
        info=self.inventory(LIVE_PROMPT)
        self.assertEqual(info['namedOutputs'],['figures/group.pdf'])
        self.assertEqual(info['newTypes'],[])
        self.assertTrue({'a.png','b.png'} <= set(info['sources']))

    def test_existing_inputs_stay_read_only_even_when_the_manuscript_is_edited(self):
        for text in ('把 a.png 和 b.png 合成 group.pdf 并更新正文',
                     '把a.png和b.png合成group.pdf并更新正文',
                     '将a.png和b.png合并为group.pdf，插入正文并调整图题',
                     '将a.png和b.png合并到group.pdf，插入正文并调整图题',
                     '请把a.png和b.png拼接成group.pdf，更新正文',
                     '根据 a.png、b.png 生成 group.pdf，同时更新当前子文件',
                     'combine a.png and b.png into group.pdf and update the manuscript'):
            self.targets(text,['group.pdf'])

    def test_create_is_distinct_from_replacing_an_existing_asset(self):
        self.targets('生成 figures/comparison.pdf 并更新正文')
        self.targets('请更新组图figures/comparison.pdf，不要修改正文。',['figures/comparison.pdf'])
        self.targets('请将 figures/comparison.pdf 重新生成。',['figures/comparison.pdf'])
        self.targets('从a.png和b.png重新生成组图figures/comparison.pdf，并更新正文',['figures/comparison.pdf'])
        self.targets('请修改current.bib，并创建绘图脚本plot.py',['current.bib','plot.py'])
        self.targets('请在 current.bib 里追加条目',['current.bib'])

    def test_explicit_body_exclusion_does_not_block_asset_creation(self):
        self.targets('不要修改正文，只生成figures/group.pdf',['figures/group.pdf'])
        self.targets('不要修改正文但请创建 images/group.png，其他不动',['images/group.png'])
        self.targets('请生成 figures/group.pdf，先别改正文，先别编译。',['figures/group.pdf'])
        self.targets('不改正文，只生成一份新的绘图脚本',types=['.py'])
        self.targets('根据 a.png 和 b.png 合成一页 PDF，先不编译。',types=['.pdf'])
        self.targets('请把图片生成一组图 PDF，先不编译。',types=['.pdf'])

    def test_quoting_paths_and_separators(self):
        self.targets('请创建 “figures/新 图.pdf”、\x60helpers.py\x60 和 新表.bib',
                     ['figures/新 图.pdf','helpers.py','新表.bib'])
        self.targets(r'请生成figures\图组.pdf',['figures/图组.pdf'])
        self.targets('转换 a.png 为新图片，生成 b.pdf',['b.pdf'])
        self.targets('convert a.png to b.pdf',['b.pdf'])

    def test_editor_reference_edits_do_not_open_file_access(self):
        for text in ('请修改正文，参考a.png和b.png', '将正文中的 a.png 替换为 b.png',
                     '修改 a.png 的引用路径','将 a.png、b.png 插入并更新正文',
                     '请将讨论结果写入当前子文件，引用 current.bib',
                     '直接修改正文中的图注，插入 figures/comparison.pdf',
                     '请修改正文\n\\includegraphics{figures/comparison.pdf}'):
            self.targets(text)

    def test_discussion_examples_and_denials_never_grant_permissions(self):
        for text in ('能否创建 example.bib', '请生成 a.pdf？', '怎么修改current.bib', '你能生成 a.pdf 吗',
                     '不要修改 current.bib', '不需要更新 current.bib','禁止创建 a.bib',
                     '请先不修改 current.bib','先给出建议，更新 current.bib',
                     '先不要直接调整 figures/comparison.pdf', '先别重写 current.bib',
                     '起草提示词：生成 figures/comparison.pdf', '如果创建 x.py，请解释原因',
                     '只讨论生成组图 PDF','请先预览如何修改 current.bib',
                     '按“创建 abc.tex”这个例子讨论写法', '> 生成图表 a.pdf',
                     '这是原始代码\n\x60\x60\x60tex\n生成 figures/x.pdf\n\x60\x60\x60',
                     'do not modify current.bib', '请创建 refs.bib，但不要写入任何文件'):
            self.assertIsNone(intent(text),text)

    def test_invalid_paths_do_not_grant_the_basename_or_an_arbitrary_extension(self):
        for name in ('../escape.pdf','figures/../escape.pdf','/escape.pdf',r'C:\escape.pdf',
                     r'\\office\share\escape.pdf',r'..\escape.pdf','con.png','x.png:foo.pdf','.git/a.py',
                     'conftest.py','a.bat','danger.exe','run.ps1'):
            self.targets('请新建 '+name)

    def test_existing_inputs_cannot_be_replaced_by_a_malicious_output(self):
        ctx=dict(file=str(self.root/'parts/section.tex'),text='fixture')
        params=dict(projectFilesVersion=1, bindEditorPlan=True, clientMessageId=str(uuid4()),
                    projectMain=str(self.root/'paper.tex'),text='把a.png和b.png合成group.pdf并更新正文',context=ctx)
        self.host.begin(params)
        result=dict(threadId='chat',turnId='turn')
        self.host.bind(params,result)
        with self.assertRaises(ValueError):
            self.host.commit(dict(**result,clientMessageId=params['clientMessageId'],main=params['projectMain'],
                                  document=ctx['file'],files=[dict(path='b.png',op='figure',source='a.png')]))
        self.assertEqual((self.root/'b.png').read_bytes(),b'fixture')


if __name__=='__main__':
    unittest.main()
