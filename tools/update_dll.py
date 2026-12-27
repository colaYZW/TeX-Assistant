"""Update the verified sidebar build and, when requested, its managed bridge macro."""
from __future__ import annotations

import argparse
from datetime import datetime
import hashlib
import json
from pathlib import Path
import sys

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from install import (PLUGIN, SUPPORTED_QT, as_json, atomic_write, editor_processes, exclusive,
                     check_path, managed_config, publish_update_status, qt_version, require_x64)
from host_macro import ABBREVIATION, macro


def digest(data):
    return hashlib.sha256(data).hexdigest()


def update(candidate, acceptance, wait_for_close=False, update_host_macro=False, update_status=None):
    report=json.loads(acceptance.read_text(encoding='utf-8'))
    payload=candidate.read_bytes()
    new_hash=digest(payload)
    if not report.get('passed') or report.get('candidateSha256')!=new_hash or not payload.startswith(b'MZ'):
        raise RuntimeError('候选 DLL 与通过验收的版本不一致。')
    inventory=ROOT/'state/installation.json'
    check_path(ROOT,inventory)
    check_path(ROOT,PLUGIN)
    inventory_before=inventory.read_bytes()
    status=json.loads(inventory_before.decode('utf-8-sig'))
    exe=Path(status['texstudio']).resolve(strict=True)
    target=exe.parent
    dll=target/'styles/codexsidebar.dll'
    profile=Path(status['profile']).resolve(strict=True)
    config=target/'codex-sidebar.json'
    for path in (config,dll,profile,profile/'macro',target/'Qt6Core.dll'):
        check_path(target,path)
    config_before=config.read_bytes()
    settings=json.loads(config_before.decode('utf-8-sig'))
    if (exe.name.casefold()!='texstudio.exe' or profile!=target/'config'):
        raise RuntimeError('安装记录和实际插件或配置目录不一致。')
    if not managed_config(settings,status,exe,dll):
        raise RuntimeError('当前 TeXstudio 未绑定到这个侧栏工作区。')
    require_x64(candidate)
    qt_core=target/'Qt6Core.dll'
    actual_qt=qt_version(qt_core)[:3]
    runtime=report.get('testedRuntime',{})
    expected_qt=tuple(runtime.get('qtVersion',(6,11,2)))
    if actual_qt!=expected_qt or actual_qt not in SUPPORTED_QT:
        display='.'.join(map(str,actual_qt)) or '未识别'
        raise RuntimeError(f'当前 Qt {display} 与此候选版的验收环境不同，请用当前运行环境复验。')
    if runtime and (digest(exe.read_bytes())!=runtime.get('texstudioSha256') or
                    digest(qt_core.read_bytes())!=runtime.get('qtCoreSha256')):
        raise RuntimeError('TeXstudio 或 Qt 核心文件在验收后有变化，请重新验收。')
    while True:
        kernel,active=editor_processes(exe)
        if not active:break
        try:
            if not wait_for_close:
                raise RuntimeError('TeXstudio 正在运行。请在正常退出后更新；未改动已安装插件。')
            if update_status:update_status(exe,'waitingForNormalExit')
            print(json.dumps({'status':'waitingForNormalExit','processIds':[pid for pid,_ in active]}),flush=True)
            for _,handle in active:
                if kernel.WaitForSingleObject(handle,0xffffffff)!=0:
                    raise RuntimeError('无法等待 TeXstudio 退出；未改动插件。')
        finally:
            for _,handle in active:kernel.CloseHandle(handle)
    if update_status:update_status(exe,'preparing')
    if inventory.read_bytes()!=inventory_before or config.read_bytes()!=config_before:
        raise RuntimeError('等待期间有其他安装更新，未覆盖。')
    old_dll=dll.read_bytes()
    previous_hash=digest(old_dll)
    if previous_hash not in (status['sha256'],new_hash):
        raise RuntimeError('已安装 DLL 已有其他改动，未覆盖。')
    host=None
    old_host=new_host=None
    if update_host_macro:
        host=Path(status['internalMacro'])
        check_path(target,host)
        if host.parent!=profile/'macro' or host.suffix!='.txsMacro':
            raise RuntimeError('托管文稿宏的位置与安装记录不符。')
        old_host=host.read_bytes()
        data=json.loads(old_host.decode('utf-8-sig'))
        updated=macro()
        if (data.get('abbrev')!=ABBREVIATION or data.get('name')!=settings.get('hostMacroName') or
                digest(as_json(data.get('tag'))) not in (report.get('previousHostScriptSha256'),report.get('hostScriptSha256')) or
                digest(as_json(updated['tag']))!=report.get('hostScriptSha256')):
            raise RuntimeError('托管文稿宏与通过验收的版本不一致。')
        new_host=as_json({**data,'tag':updated['tag']})
    elif report.get('hostScriptSha256'):
        raise RuntimeError('此候选版本需要同时更新托管文稿宏。')
    state_dir=Path(settings['stateDirectory'])
    check_path(ROOT,state_dir)
    protected=[config,profile/'texstudio.ini',*sorted((profile/'macro').glob('*.txsMacro'))]
    protected+=sorted(path for path in state_dir.rglob('*') if path.is_file())
    before={file:digest(file.read_bytes()) for file in protected if file!=host}
    backup=ROOT/'state/backups'/('sidebar-update-'+datetime.now().strftime('%Y%m%d-%H%M%S-%f'))
    check_path(ROOT,backup)
    atomic_write(backup/'codexsidebar.dll',old_dll)
    if host is not None:atomic_write(backup/host.name,old_host)
    old_build=PLUGIN.read_bytes() if PLUGIN.exists() else None
    kernel,active=editor_processes(exe)
    if active:
        for _,handle in active:kernel.CloseHandle(handle)
        raise RuntimeError('TeXstudio 在准备安装时已重开，请正常退出后重试。')
    if qt_version(qt_core)[:3]!=actual_qt or (runtime and
            (digest(exe.read_bytes())!=runtime.get('texstudioSha256') or
             digest(qt_core.read_bytes())!=runtime.get('qtCoreSha256'))):
        raise RuntimeError('等待安装期间 TeXstudio 运行环境发生了变化，请重新验收。')
    if (config.read_bytes()!=config_before or inventory.read_bytes()!=inventory_before or
            dll.read_bytes()!=old_dll or (host and host.read_bytes()!=old_host)):
        raise RuntimeError('安装过程中检测到新的改动，已停止。')
    changed=[]
    try:
        # The new macro is compatible with the old DLL during the replacement.
        if host is not None:
            atomic_write(host,new_host);changed.append((host,old_host))
            if host.read_bytes()!=new_host:raise RuntimeError('托管文稿宏写入校验失败。')
        atomic_write(PLUGIN,payload);changed.append((PLUGIN,old_build))
        atomic_write(dll,payload);changed.append((dll,old_dll))
        if digest(dll.read_bytes())!=new_hash or any(digest(file.read_bytes())!=old for file,old in before.items()):
            raise RuntimeError('安装后校验失败，正在还原插件。')
        result={**status,'status':'installed','sha256':new_hash,'previousSha256':previous_hash,
                'backup':str(backup),'preservedSettingsAndDrafts':True,'checkedProtectedFiles':len(before),
                'acceptance':str(acceptance.resolve())}
        if report.get('sidebarVersion'):result['version']=report['sidebarVersion']
        if host is not None:
            result['hostMacroSha256']=digest(new_host)
            result['hostScriptSha256']=digest(as_json(updated['tag']))
        atomic_write(inventory,as_json(result));changed.append((inventory,inventory_before))
    except Exception:
        for file,old in reversed(changed):
            if old is None:file.unlink(missing_ok=True)
            else:atomic_write(file,old)
        raise
    return result


def update_arguments(args):
    if args.retry:
        saved=json.loads((ROOT/'state/update-status.json').read_text(encoding='utf8'))
        inventory=json.loads((ROOT/'state/installation.json').read_text(encoding='utf-8-sig'))
        if saved.get('status') not in ('failed','waitingForNormalExit','preparing') or saved['texstudio']!=inventory['texstudio']:
            raise RuntimeError('没有可以重试的侧栏更新。')
        args.candidate=Path(saved['candidate'])
        args.acceptance=Path(saved['acceptance'])
        args.wait_for_close=True
        args.update_host_macro=saved.get('updateHostMacro') is True
    elif args.candidate is None or args.acceptance is None:
        raise RuntimeError('请指定候选 DLL 和验收报告。')
    for key in ('candidate','acceptance'):
        path=getattr(args,key).resolve()
        if not path.is_relative_to(ROOT):
            raise RuntimeError('候选 DLL 和验收报告必须位于本地侧栏工作区。')
        setattr(args,key,path)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('candidate',type=Path,nargs='?')
    parser.add_argument('acceptance',type=Path,nargs='?')
    parser.add_argument('--retry',action='store_true')
    parser.add_argument('--wait-for-close',action='store_true')
    parser.add_argument('--update-host-macro',action='store_true')
    args=parser.parse_args()
    check_path(ROOT,ROOT/'state/installation.json')
    executable=Path(json.loads((ROOT/'state/installation.json').read_text(encoding='utf-8-sig'))['texstudio'])
    with exclusive(executable.parent):
        update_arguments(args)
        details={'candidate':str(args.candidate),'acceptance':str(args.acceptance),'updateHostMacro':args.update_host_macro}
        try:
            accepted=json.loads(args.acceptance.read_text(encoding='utf8'))
            details['pendingVersion']=accepted.get('sidebarVersion','')
            result=update(args.candidate,args.acceptance,args.wait_for_close,args.update_host_macro,
                          lambda exe,status:publish_update_status(exe,status,**details))
        except Exception as error:
            publish_update_status(executable,'failed',detail=str(error),**details)
            raise
        publish_update_status(executable,'installed',installedVersion=result.get('version',''))
        if sys.stdout:print(json.dumps(result,ensure_ascii=False),flush=True)


if __name__=="__main__":
    main()
