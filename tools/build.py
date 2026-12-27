import argparse
import os
import json
from pathlib import Path
import shutil
import tempfile
import time
from get_sdk import verified_archives
import subprocess

ROOT = Path(__file__).resolve().parents[1]

OUTPUT=ROOT/'build/plugins/styles/codexsidebar.dll'
# rcc embeds the PNG mtime in milliseconds. Preserve the reviewed artwork
# revision in the temporary build tree even after Git checkout or unzip.
ARTWORK_MTIME_MS = 1798356154507


def main():
    parser = argparse.ArgumentParser(description="Build the Qt style plugin in an isolated Windows tool directory.")
    parser.add_argument('--plugin-dir', type=Path, default=OUTPUT.parents[1])
    parser.add_argument('--archives', type=Path, default=ROOT/'build/downloads')
    parser.add_argument('--work-dir', type=Path, help='Existing writable ASCII temporary directory')
    args = parser.parse_args()
    if os.name != 'nt':
        parser.error('This release targets Windows x64.')
    packages = verified_archives(args.archives)
    parent = args.work_dir or Path(tempfile.gettempdir())
    if not args.work_dir and not str(parent).isascii():
        parent = Path(os.environ['WINDIR'])/'Temp'
    if not str(parent.resolve()).isascii():
        parser.error('Use --work-dir with an ASCII path for MinGW.')
    tar = Path(os.environ['WINDIR'])/'System32/tar.exe'
    with tempfile.TemporaryDirectory(dir=parent, prefix="tex-assistant-", ignore_cleanup_errors=True) as tmp:
        cache = Path(tmp).resolve()
        sdk = cache/'sdk'
        sdk.mkdir()
        for archive in packages:
            print('Verified SDK archive:', archive.name, flush=True)
            subprocess.run([str(tar),'-xf',str(archive),'-C',str(sdk)],check=True)
        build(cache, sdk, cache/'build', args.plugin_dir/'styles/codexsidebar.dll')


def build(CACHE, SDK, BUILD, output):
    (CACHE/'native').mkdir(exist_ok=True)
    for source in (ROOT/'native').iterdir():
        if source.is_file():shutil.copy2(source,CACHE/'native'/source.name)
    stamp = ARTWORK_MTIME_MS * 1_000_000
    os.utime(CACHE/'native/toolbar-default.png', ns=(stamp, stamp))
    BUILD.mkdir(exist_ok=True)
    output.parent.mkdir(parents=True, exist_ok=True)
    environment = dict(os.environ)
    environment.pop('QT_RCC_SOURCE_DATE_OVERRIDE', None)
    environment.pop('SOURCE_DATE_EPOCH', None)
    environment['PATH'] = str(SDK / 'bin') + os.pathsep + environment.get('PATH', '')
    (BUILD/'tmp').mkdir(exist_ok=True)
    environment['TMP'] = environment['TEMP'] = str(BUILD/'tmp')
    includes = [SDK/'include', *(SDK/'include'/module for module in ['QtCore','QtGui','QtWidgets']),
                SDK/'mkspecs/win32-g++',BUILD]
    version = json.loads((CACHE/'native/codexstyle.json').read_text(encoding='utf8'))['version']
    flags = ['-DQT_NO_DEBUG','-DQT_PLUGIN','-DQT_WIDGETS_LIB','-DQT_GUI_LIB','-DQT_CORE_LIB',
             f'-DCODEX_SIDEBAR_VERSION="{version}"']
    include_flags = ['-I'+str(path) for path in includes]
    for source, generated in [('panel.inc','panel'),('build_integration.h','build_integration'),
                              ('controller.inc','controller'),('sidebar.cpp','sidebar')]:
        subprocess.run([str(SDK/'bin/moc.exe'),'-i',*flags,*include_flags,'native/'+source,
                        '-o','build/moc_'+generated+'.cpp'],cwd=CACHE,env=environment,check=True)
    subprocess.run([str(SDK/'bin/rcc.exe'),'-name','codex_sidebar_toolbar','native/toolbar.qrc',
                    '-o','build/qrc_toolbar.cpp'],cwd=CACHE,env=environment,check=True)
    subprocess.run([str(SDK/'bin/g++.exe'),'-std=c++20','-shared','-O2','-s','-Wl,--no-insert-timestamp',
                    '-ffile-prefix-map='+str(CACHE)+'=.','-finput-charset=UTF-8',
                    *flags,*include_flags,'native/sidebar.cpp','build/qrc_toolbar.cpp','-L'+str(SDK/'lib'),
                    '-lQt6Widgets','-lQt6Gui','-lQt6Core',
                    '-o','build/codexsidebar.dll'],cwd=CACHE,env=environment,check=True)
    # A scanner or sync client may briefly hold the previous DLL open on Windows.
    # Keep the existing binary intact until its replacement can be swapped in.
    with tempfile.NamedTemporaryFile(dir=output.parent, suffix=".dll.tmp", delete=False) as stream:
        temporary = Path(stream.name)
    try:
        shutil.copyfile(BUILD/'codexsidebar.dll', temporary)
        for attempt in range(8):
            try:
                temporary.replace(output)
                break
            except PermissionError:
                if attempt == 7:
                    raise
                time.sleep(0.25)
    finally:
        temporary.unlink(missing_ok=True)
    print(str(output.resolve()))


if __name__ == '__main__':
    main()
