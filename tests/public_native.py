"""Exercise the public package on a new, non-input Windows desktop.

Run from a source checkout after building the DLL. --portable names a trusted
portable TeXstudio directory. The test runs only copies of its runtime files.
An optional --package points at an unpacked release. Output must be a new
directory outside the checkout, package and editor. It contains local paths,
so do not publish the output tree.
"""
import argparse
import ctypes as c
from ctypes import wintypes as w
from hashlib import sha256
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import uuid


ROOT = Path(__file__).resolve().parents[1]
DLL = Path('build/plugins/styles/codexsidebar.dll')
FIRST = 'The pilot reduced waiting time.'
SECOND = 'The effect was larger on busy days.'
AUTHOR = 'The sample covers four weeks.'
REVISED_A = 'Mean waiting time fell by four minutes during the pilot.'
REVISED_B = 'The decrease was six minutes on busy days and two on quiet days.'
AUTHOR_EDIT = 'The pilot ran for four weeks.'
CONFLICT = 'The reduction was greatest on busy days.'
HEADING = r'\section{Limitations}'
REVISED_D = r'\section{Study limitations}'
QUESTIONS = {
    'paper': dict(prompt='表中哪一组的平均等待时间降幅更大？',
                  answer='客流较多时下降了六分钟，客流较少时下降了两分钟。'),
    'plain': dict(prompt='如何计算两个数字的算术平均值？',
                  answer='将两个数字相加，再除以二。'),
}
THREADS = {
    'alpha': dict(
        title='平均等待时间',
        prompt='请直接修改结果部分的第一句，补上平均等待时间的变化，保留公式。',
        answer='将第一句改为 **Mean waiting time fell by four minutes during the pilot.**\n\n'
               '保留了原公式和表格引用。',
        change=dict(before=FIRST, after=REVISED_A),
        messages=[
            dict(id='q0', turnId='start', role='user', text='如何概括表中的两组结果？'),
            dict(id='a0', turnId='start', role='assistant', phase='final_answer',
                 text='**两类日期的平均等待时间均有下降。**\n\n'
                      '| 日期 | 试点前 | 试点期间 | 减少 |\n| --- | --- | --- | --- |\n'
                      '| 客流较少 | 12 分钟 | 10 分钟 | 2 分钟 |\n'
                      '| 客流较多 | 24 分钟 | 18 分钟 | 6 分钟 |\n\n'
                      '两类日期等权计算，平均等待时间缩短了 **4 分钟**。'),
        ]),
    'beta': dict(
        title='分组比较',
        prompt='直接改第二句，分别报告客流较多和较少时的结果。',
        answer='第二句已补入两组数据。客流较多时减少 **6 分钟**，客流较少时减少 **2 分钟**。',
        change=dict(before=SECOND, after=REVISED_B),
        messages=[
            dict(id='q0', turnId='start', role='user', text='分组结果有什么区别？'),
            dict(id='a0', turnId='start', role='assistant', phase='final_answer',
                 text='客流较多时，平均等待时间从 24 分钟降至 18 分钟。'
                      '客流较少时，从 12 分钟降至 10 分钟。\n\n'
                      '两组降幅相差 **4 分钟**。'),
        ]),
}


def extra_thread(title, topic, answer, prompt='', before='', after=''):
    return dict(title=title, prompt=prompt, answer=answer,
                change=dict(before=before, after=after),
                messages=[dict(id='q0', turnId='start', role='user', text=topic),
                          dict(id='a0', turnId='start', role='assistant', phase='final_answer',
                               text=answer)])


MANY = {
    **THREADS,
    'gamma': extra_thread('备选表达', '结果第二句还有什么写法？', '可以强调客流较多时降幅最大。',
                          '直接改结果第二句，突出降幅最大的一组。', SECOND, CONFLICT),
    'delta': extra_thread('研究局限', '最后一节的标题是否够具体？', '建议将标题改为 **Study limitations**。',
                          '直接把最后一节的标题改为 Study limitations。', HEADING, REVISED_D),
    'epsilon': extra_thread('文献讨论', '如何扩展这项研究？', '可以比较不同服务场景中的等待时间。'),
}


class Startup(c.Structure):
    _fields_ = [
        ('size', w.DWORD), ('reserved', w.LPWSTR), ('desktop', w.LPWSTR), ('title', w.LPWSTR),
        ('geometry', w.DWORD * 7), ('flags', w.DWORD), ('show', w.WORD), ('reserved2', w.WORD),
        ('data', w.LPVOID), ('stdin', w.HANDLE), ('stdout', w.HANDLE), ('stderr', w.HANDLE),
    ]


class Child(c.Structure):
    _fields_ = [('process', w.HANDLE), ('thread', w.HANDLE), ('pid', w.DWORD), ('tid', w.DWORD)]


def launch(exe, profile, sample, env):
    """Use a unique private desktop and never request the interactive desktop."""
    ui = c.WinDLL('user32', use_last_error=True)
    kernel = c.WinDLL('kernel32', use_last_error=True)
    ui.CreateDesktopW.restype = w.HANDLE
    ui.CreateDesktopW.argtypes = [w.LPCWSTR, w.LPCWSTR, w.LPVOID, w.DWORD, w.DWORD, w.LPVOID]
    ui.CloseDesktop.argtypes = [w.HANDLE]
    kernel.CreateProcessW.argtypes = [w.LPCWSTR, w.LPWSTR, w.LPVOID, w.LPVOID, w.BOOL,
                                     w.DWORD, w.LPVOID, w.LPCWSTR, c.POINTER(Startup), c.POINTER(Child)]
    kernel.CloseHandle.argtypes = [w.HANDLE]
    kernel.TerminateProcess.argtypes = [w.HANDLE, w.UINT]
    kernel.WaitForSingleObject.argtypes = [w.HANDLE, w.DWORD]
    kernel.GetExitCodeProcess.argtypes = [w.HANDLE, c.POINTER(w.DWORD)]
    name = 'TeXAssistantTest-' + uuid.uuid4().hex
    desktop = ui.CreateDesktopW(name, None, None, 0, 0x1FF, None)
    if not desktop:
        raise c.WinError(c.get_last_error())
    startup, child = Startup(), Child()
    startup.size, startup.desktop, startup.flags, startup.show = c.sizeof(startup), name, 1, 0
    command = [str(exe), '--config', str(profile), '--start-always', '--no-session', str(sample)]
    args = c.create_unicode_buffer(subprocess.list2cmdline(command))
    environment = c.create_unicode_buffer('\0'.join(k+'='+v for k, v in
                                         sorted(env.items(), key=lambda pair: pair[0].upper()))+'\0\0')
    try:
        if not kernel.CreateProcessW(str(exe), args, None, None, False, 0x08000400, environment,
                                     str(sample.parent), c.byref(startup), c.byref(child)):
            raise c.WinError(c.get_last_error())
        if kernel.WaitForSingleObject(child.process, 90000) != 0:
            # This process handle belongs only to our newly launched copy.
            kernel.TerminateProcess(child.process, 1)
            raise TimeoutError('Isolated test editor did not exit. Inspect diagnostic.json.')
        code = w.DWORD()
        if not kernel.GetExitCodeProcess(child.process, c.byref(code)):
            raise c.WinError(c.get_last_error())
        return code.value
    finally:
        if child.thread:
            kernel.CloseHandle(child.thread)
        if child.process:
            kernel.CloseHandle(child.process)
        ui.CloseDesktop(desktop)


def require(condition, label):
    if not condition:
        raise RuntimeError(label)


def copy_runtime(portable, target):
    target.mkdir()
    shutil.copy2(portable/'texstudio.exe', target)
    for sub in ['', 'platforms', 'styles', 'iconengines', 'imageformats', 'tls', 'networkinformation']:
        (target/sub).mkdir(exist_ok=True)
        for file in (portable/sub).glob('*.dll'):
            if sub == 'styles' and file.name.lower() != 'qmodernwindowsstyle.dll':
                continue
            shutil.copy2(file, target/sub)
    (target/'translations').mkdir()
    for file in (portable/'translations').glob('*.qm'):
        shutil.copy2(file, target/'translations')


def copy_package(package, target):
    target.mkdir()
    for name in ('install.py', 'host_macro.py', DLL, 'LICENSE', 'NOTICE', 'THIRD_PARTY_NOTICES.md',
                 'docs/SAFETY.md', 'docs/PROVENANCE.md'):
        (target/name).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(package/name, target/name)
    for name in ('backend', 'native', 'tools', 'vendor', 'licenses'):
        shutil.copytree(package/name, target/name, ignore=shutil.ignore_patterns('__pycache__', '*.pyc'))


def prepare(work, profile, version):
    sample = work/'demo.tex'
    original = (ROOT/'samples/demo.tex').read_text(encoding='utf-8-sig')
    for sentence in (FIRST, SECOND, AUTHOR, HEADING):
        require(original.count(sentence) == 1, 'Unexpected example manuscript.')
    sample.write_bytes(original.encode())
    waiting = original.replace(AUTHOR, AUTHOR_EDIT)
    only_b = waiting.replace(SECOND, REVISED_B)
    (work/'images').mkdir()
    merged = only_b.replace(FIRST, REVISED_A)
    data = dict(source=sample.as_posix(), original=original, waiting=waiting, onlyB=only_b,
                authorLine=original.splitlines().index(AUTHOR), authorBefore=AUTHOR, authorAfter=AUTHOR_EDIT,
                resultLine=original.splitlines().index(FIRST),
                merged=merged, betaOnly=original.replace(SECOND, REVISED_B),
                many=merged.replace(HEADING, REVISED_D), images=(work/'images').as_posix(),
                threads=MANY, draft='请再检查表格引用。', version=version,
                diag=(work/'diagnostic.json').as_posix(), result=(work/'result.json').as_posix(),
                questions=QUESTIONS, firstResult=(work/'questions.json').as_posix(),
                manyResult=(work/'many.json').as_posix(), release=(work/'release-fixture').as_posix(),
                started=(work/'fourth-started').as_posix(), blankResult=(work/'blank.json').as_posix(),
                restoreResult=(work/'restored.json').as_posix(), lateID=(work/'release-id').as_posix(),
                historyResult=(work/'history.json').as_posix(),
                historyIni=(work/'history-state'/'sidebar.ini').as_posix(),
                preID=(work/'awaiting-id').as_posix(), secondDraft='请检查表格中的计量单位。',
                trace=(work/'offline.jsonl').as_posix(),
                pdf=sample.with_suffix('.pdf').as_posix())
    macros = profile/'macro'
    macros.mkdir(parents=True)
    command = 'xelatex.exe -no-shell-escape -synctex=1 -interaction=nonstopmode -file-line-error %.tex'
    (profile/'texstudio.ini').write_text(
        '[texmaker]\nScripts\\Read%20Security%20Mode=2\nScripts\\Write%20Security%20Mode=2\n'
        'Update\\AutoCheck=false\nX11\\Style=windows11\nGUI\\Style=0\n'
        'Tools\\Commands\\compile=txs:///xelatex\nTools\\Automatic%20Rerun%20Times=0\n'
        'Tools\\Show%20Messages%20When%20Compiling=false\nEditor\\Line%20Number%20Multiples=1\n'
        'Tools\\Commands\\xelatex=' + json.dumps(command, ensure_ascii=False) + '\n', encoding='utf8')
    harness = 'var F = ' + json.dumps(data, ensure_ascii=False) + ';\n'
    harness += (ROOT/'tests/public_flow.js').read_text(encoding='utf8')
    # Keep a second, unrelated action for the uninstall preservation check.
    fixture_action = 'registerAsBackgroundScript("tex-assistant-fixture-action");'
    for i, script in enumerate((harness, fixture_action)):
        m = dict(formatVersion=2, type='Script', tag=script.splitlines(), name=f'Offline action {i}',
                 menu='Fixture', checkState=2, trigger='' if i else '?txs-start')
        (macros/f'Macro_{i}.txsMacro').write_text(json.dumps(m, ensure_ascii=False), encoding='utf8')
    return sample, data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--portable', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--package', type=Path, default=ROOT)
    opts = parser.parse_args()
    origin, work, package = opts.portable.resolve(), opts.output.resolve(), opts.package.resolve()
    require(os.name == 'nt' and sys.version_info >= (3, 11), 'Needs Windows and Python 3.11+')
    require(not work.exists() and not any(work.is_relative_to(folder) for folder in (origin, package, ROOT)),
            'Choose a new output directory outside the source, package and editor.')
    engine, extractor = shutil.which('xelatex'), shutil.which('pdftotext')
    require(engine and extractor, 'Put XeLaTeX and pdftotext on PATH first.')
    work.mkdir(parents=True)
    app, plugin = work/'portable', work/'release'
    profile = app/'config'
    copy_runtime(origin, app)
    copy_package(package, plugin)
    version = json.loads((plugin/'native/codexstyle.json').read_text(encoding='utf8'))['version']
    sample, data = prepare(work, profile, version)
    # Create the sample's cross-reference index, as for an already compiled
    # manuscript. The PDF cannot pass the checks below until the dock rebuilds it.
    with (work/'first-pass.log').open('wb') as log:
        subprocess.run([engine, '-no-shell-escape', '-interaction=nonstopmode', '-halt-on-error', sample.name],
                       cwd=work, stdout=log, stderr=subprocess.STDOUT, timeout=45, check=True)
    pdf = Path(data['pdf'])
    original_pdf = pdf.read_bytes()
    original_times = [(path, path.stat().st_mtime_ns) for path in (sample, pdf, work/'demo.log')]

    def setup(*args):
        subprocess.run([sys.executable, '-B', '-X', 'utf8', str(plugin/'install.py'),
                        '--texstudio-dir', str(app), *args], cwd=plugin, check=True, timeout=20)

    setup('--check')
    setup()
    config = app/'codex-sidebar.json'
    settings = json.loads(config.read_text(encoding='utf-8-sig'))
    state = Path(settings['stateDirectory']).resolve()
    require(state.is_relative_to(work) and Path(settings['applicationRoot']).resolve() == plugin,
            'Installer returned a path outside this test.')
    state.mkdir(exist_ok=True, parents=True)
    key = sha256(sample.as_posix().casefold().encode()).hexdigest()
    (state/'sidebar.ini').write_text(f'[documents]\n{key}\\id=alpha\n', encoding='utf8')
    cfg = work/'test-config.json'
    fake = ROOT/'tests/public_backend.py'
    settings.update(testMode=True, diagnosticFile=data['diag'], backendScript=str(fake),
                    synthetic=dict(threads=THREADS, questions=QUESTIONS, trace=data['trace']))
    cfg.write_text(json.dumps(settings, ensure_ascii=False), encoding='utf8')
    env = {k:v for k,v in os.environ.items() if not k.upper().startswith(('CODEX', 'OPENAI', 'QT_', 'TEXSTUDIO', 'PYTHON'))}
    env.update(TEXSTUDIO_CODEX_SIDEBAR_CONFIG=str(cfg), CODEX_HOME=str(work/'offline'),
               PATH=str(Path(engine).parent) + os.pathsep + env['PATH'],
               QT_SCALE_FACTOR='1', QT_ENABLE_HIGHDPI_SCALING='0', PYTHONDONTWRITEBYTECODE='1')
    def session(result):
        status = launch(app/'texstudio.exe', profile, sample, env)
        require(status == 0 and result.is_file(), f'Test editor exited with code {status}. Check {work}')
        report = json.loads(result.read_text(encoding='utf-8-sig'))
        require(report.get('passed'), f'Native smoke test failed. Check {result}')
        return report

    def traffic():
        return [json.loads(line) for line in Path(data['trace']).read_text(encoding='utf8').splitlines()]

    first = session(Path(data['firstResult']))
    events = traffic()
    require(not any(e['event'] == 'project' for e in events), 'Unexpected project operation')
    requests = [e for e in events if e['event'] == 'send']
    require([e['case'] for e in requests] == list(QUESTIONS), 'Missing or duplicated question')
    require(sum(e['event'] == 'answered' for e in events) == 2, 'Missing answer')
    attached, detached = requests
    require(attached['hasDocument'] and attached['editToken'], 'Question lost its document binding')
    require(not any(detached[k] for k in ('hasDocument', 'editToken', 'projectAccess', 'requestsEdit')),
            'A detached question still included the document or its edit binding')
    require(all(path.stat().st_mtime_ns == stamp for path, stamp in original_times)
            and pdf.read_bytes() == original_pdf, 'A question caused a write or a compilation')
    require(sample.read_text(encoding='utf-8-sig') == data['original'], 'Question changed the document')
    require((work/'images/00-license.png').read_bytes().startswith(b'\x89PNG\r\n\x1a\n'),
            'License screenshot missing')
    # The restarted macro must not act on the previous process's final snapshot.
    Path(data['diag']).rename(work/'questions-diagnostic.json')
    print('PASS direct opening, license, attached and detached questions, no writes or builds', flush=True)

    report = session(Path(data['result']))
    regular = [e for e in traffic()[len(events):] if e['event'] == 'send']
    require(len(regular) == 2 and all(e['case'] == 'edit' and e['editToken'] for e in regular),
            'Expected exactly two edit requests after restart')
    require(sample.read_text(encoding='utf-8-sig') == data['original'], 'Editor did not restore the sample')
    require(Path(data['pdf']).read_bytes() != original_pdf, 'The plugin did not rebuild the PDF')
    pdf_text = subprocess.check_output([extractor, '-enc', 'UTF-8', data['pdf'], '-']).decode('utf8')
    require('??' not in pdf_text, 'Unresolved references after automatic rebuild')
    for sentence in [REVISED_A, REVISED_B, AUTHOR_EDIT]:
        require(sentence in ' '.join(pdf_text.split()), 'Edited sentence missing from the compiled PDF')
    print('PASS two concurrent edits, independent undo and automatic rebuild', flush=True)

    # Use a fresh tab store so the two-tab demonstration and its draft remain intact.
    Path(data['diag']).rename(work/'dual-diagnostic.json')
    many_state = work/'many-state'
    many_state.mkdir()
    (many_state/'sidebar.ini').write_text(f'[documents]\n{key}\\id=alpha\n', encoding='utf8')
    settings['stateDirectory'] = str(many_state)
    settings['synthetic'].update(threads=MANY, release=data['release'], started=data['started'])
    cfg.write_text(json.dumps(settings, ensure_ascii=False), encoding='utf8')
    offset = len(traffic())
    parallel = session(Path(data['manyResult']))
    entries = traffic()[offset:]
    require([e['chat'] for e in entries if e['event'] == 'created'] == ['delta'],
            'The queued task must start a new conversation exactly once')
    submitted = [e for e in entries if e['event'] == 'send']
    order = [(e['event'], e['chat']) for e in entries if e['event'] in ('send', 'answered')]
    require(order == [('send','alpha'), ('send','beta'), ('send','gamma'), ('answered','beta'),
                      ('send','delta'), ('answered','alpha'), ('answered','gamma'), ('answered','delta')],
            'Unexpected delivery order or duplicate submission')
    require([e['running'] for e in submitted] == [1, 2, 3, 3] and all(e['editToken'] for e in submitted),
            'The fourth task exceeded the limit or lost its edit binding')
    require(sample.read_text(encoding='utf-8-sig') == data['original'], 'Parallel edits did not undo cleanly')
    latest = ' '.join(subprocess.check_output([extractor, '-enc', 'UTF-8', str(pdf), '-']).decode('utf8').split())
    require(all(item in latest for item in (REVISED_A, REVISED_B, AUTHOR_EDIT, 'Study limitations'))
            and CONFLICT not in latest and '??' not in latest,
            'Unexpected PDF text after queue release and conflict')
    print('PASS five tabs, three simultaneous turns, queue, conflict, undo and PDF', flush=True)
    Path(data['diag']).rename(work/'many-diagnostic.json')
    blanks = work/'blank-state'
    blanks.mkdir()
    (blanks/'sidebar.ini').write_text(f'[documents]\n{key}\\id=alpha\n', encoding='utf8')
    settings['stateDirectory'] = str(blanks)
    settings['synthetic'].update(threads=THREADS, release=data['lateID'], started=data['preID'],
                                 delayed=True, saved=(work/'synthetic-history.json').as_posix())
    cfg.write_text(json.dumps(settings, ensure_ascii=False), encoding='utf8')
    offset = len(traffic())
    blank = session(Path(data['blankResult']))
    Path(data['diag']).rename(work/'blank-diagnostic.json')
    restored = session(Path(data['restoreResult']))
    entries = traffic()[offset:]
    require(sum(e['event'] == 'awaitingID' for e in entries) == 1 and
            [e['chat'] for e in entries if e['event'] == 'answered'] == ['fresh'] and
            not any(e['event'] == 'send' for e in entries), 'Unexpected duplicate first question')
    require(sample.read_text(encoding='utf-8-sig') == data['original'], 'Unexpected edit during restart test')
    Path(data['diag']).rename(work/'restart-diagnostic.json')
    history_ini = Path(data['historyIni'])
    history_ini.parent.mkdir()
    history_ini.write_text(f'[documents]\n{key}\\id=alpha\n', encoding='utf8')
    settings['stateDirectory'] = str(history_ini.parent)
    settings['synthetic'] = dict(threads=THREADS, paged=True, trace=data['trace'])
    cfg.write_text(json.dumps(settings, ensure_ascii=False), encoding='utf8')
    offset = len(traffic())
    history = session(Path(data['historyResult']))
    history_traffic = traffic()[offset:]
    require([e['event'] for e in history_traffic].count('older') == 1 and
            not any(e['event'] == 'send' for e in history_traffic), 'Unexpected history request')
    require(sample.read_text(encoding='utf-8-sig') == data['original'], 'History modified the paper')
    setup('--uninstall')
    require(not config.exists() and not (app/'styles/codexsidebar.dll').exists(), 'Incomplete uninstall')
    names = [json.loads(p.read_text(encoding='utf-8-sig'))['name']
             for p in sorted((profile/'macro').glob('*.txsMacro'))]
    require(names == ['Offline action 0', 'Offline action 1'], 'Pre-existing macros were changed')
    require('X11\\Style=windows11' in (profile/'texstudio.ini').read_text(encoding='utf-8-sig').splitlines(),
            'Original style was not restored')
    require((state/'sidebar.ini').is_file(), 'User state was removed')
    report.update(packageDLL=sha256((plugin/DLL).read_bytes()).hexdigest(),
                  questionChecks=first['checks'], documentBindingVerified=True,
                  parallelChecks=parallel['checks'], peakConcurrent=max(e['running'] for e in submitted),
                  taskOrder=order, queuedBuildVerified=True,
                  blankChecks=blank['checks'], restartChecks=restored['checks'], lateIDVerified=True,
                  historyChecks=history['checks'],
                  noQuestionWriteOrBuild=True, directStartup=True, licenseDialog=True,
                  sampleRestored=True, editedPDFVerified=True, uninstalled=True,
                  statePreserved=True, isolatedDesktop=True, offlineBackend=True, referencesResolved=True,
                  restoredStyle=True, originalMacrosPreserved=True)
    (work/'acceptance.json').write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding='utf8')
    print('PASS', version, len(report['checks']), 'editor checks,', len(first['checks']),
          'question checks,', len(parallel['checks']), 'multi-tab checks,',
          len(blank['checks']) + len(restored['checks']), 'blank and restart checks,',
          len(history['checks']), 'history and draft checks, PDF, installation and uninstall')


if __name__ == '__main__':
    main()
