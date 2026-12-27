"""Install or remove TeX Assistant in a closed portable TeXstudio directory."""
from __future__ import annotations

import argparse
import base64
from contextlib import contextmanager
import ctypes
from ctypes import wintypes as w
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import struct
import sys
import uuid

ROOT=Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
from host_macro import macro, ABBREVIATION, NAME

PLUGIN=ROOT/'build/plugins/styles/codexsidebar.dll'
INSTALLER='tex-assistant-public-v1'
SUPPORTED_QT = {(6, 11, 2), (6, 12, 0)}


def atomic_write(path,data):
    path=Path(path);path.parent.mkdir(parents=True,exist_ok=True)
    temporary=path.with_name(path.name+'.'+uuid.uuid4().hex+'.tmp')
    try:
        temporary.write_bytes(data);temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)


def as_json(value):
    return (json.dumps(value,ensure_ascii=False,indent=2)+'\n').encode('utf8')


def publish_update_status(executable, status, **details):
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    kernel.GetCurrentProcess.restype = w.HANDLE
    kernel.GetProcessTimes.argtypes = [w.HANDLE, *([ctypes.POINTER(w.FILETIME)] * 4)]
    created, exited, active, user = (w.FILETIME() for _ in range(4))
    stamp = ''
    if kernel.GetProcessTimes(kernel.GetCurrentProcess(), *(ctypes.byref(t) for t in (created, exited, active, user))):
        stamp = str((created.dwHighDateTime << 32) | created.dwLowDateTime)
    atomic_write(ROOT/'state/update-status.json', as_json({
        **details, 'texstudio': str(executable), 'status': status, 'updaterPid': os.getpid(),
        'updaterStarted': stamp, 'updatedAt': datetime.now().astimezone().isoformat(timespec='seconds'),
    }))


def style_location(raw):
    lines=raw.splitlines(keepends=True);section=None;start=None;found=None
    for index,line in enumerate(lines):
        stripped=line.strip().removeprefix(b'\xef\xbb\xbf')
        if stripped.startswith(b'[') and stripped.endswith(b']'):
            section=stripped
            if section==b'[texmaker]':start=index
        if section==b'[texmaker]' and line.startswith(b'X11\\Style='):
            if found is not None:raise RuntimeError('存在多个界面样式设置，未改动原配置。')
            found=index
    if start is None:raise RuntimeError('请先运行并正常退出一次 TeXstudio，确认便携版配置有效。 / Start TeXstudio once and exit normally.')
    return lines,start,found


def style_line(raw):
    lines,_,index=style_location(raw)
    return lines[index] if index is not None else None


def update_style(raw, replacement=b'X11\\Style=codexsidebar'):
    lines,start,index=style_location(raw)
    if index is None:
        if replacement is not None:
            eol=b'\r\n' if lines[start].endswith(b'\r\n') else b'\n'
            if not lines[start].endswith(b'\n'):lines[start]+=eol
            lines.insert(start+1,replacement.rstrip(b'\r\n')+eol)
    elif replacement is None:
        del lines[index]
    else:
        ending=b'\r\n' if lines[index].endswith(b'\r\n') else b'\n' if lines[index].endswith(b'\n') else b''
        lines[index]=replacement if replacement.endswith(b'\n') else replacement+ending
    return b''.join(lines)


def qt_version(path):
    version=ctypes.WinDLL('version',use_last_error=True)
    version.GetFileVersionInfoSizeW.argtypes=[w.LPCWSTR,ctypes.POINTER(w.DWORD)]
    version.GetFileVersionInfoSizeW.restype=w.DWORD
    version.GetFileVersionInfoW.argtypes=[w.LPCWSTR,w.DWORD,w.DWORD,ctypes.c_void_p]
    version.VerQueryValueW.argtypes=[ctypes.c_void_p,w.LPCWSTR,ctypes.POINTER(ctypes.c_void_p),ctypes.POINTER(w.UINT)]
    dummy=w.DWORD();length=version.GetFileVersionInfoSizeW(str(path),ctypes.byref(dummy))
    if not length:return ()
    buffer=ctypes.create_string_buffer(length)
    if not version.GetFileVersionInfoW(str(path),0,length,buffer):return ()
    value=ctypes.c_void_p();count=w.UINT()
    if not version.VerQueryValueW(buffer,'\\',ctypes.byref(value),ctypes.byref(count)) or count.value<16:return ()
    fixed=ctypes.cast(value,ctypes.POINTER(w.DWORD));a,b=fixed[2],fixed[3]
    return (a>>16,a&0xffff,b>>16,b&0xffff)


class ProcessEntry(ctypes.Structure):
    _fields_=[('size',w.DWORD),('usage',w.DWORD),('pid',w.DWORD),('heap',ctypes.c_size_t),
              ('module',w.DWORD),('threads',w.DWORD),('parent',w.DWORD),('priority',w.LONG),
              ('flags',w.DWORD),('name',w.WCHAR*260)]


def editor_processes(executable):
    kernel=ctypes.WinDLL('kernel32',use_last_error=True)
    kernel.CreateToolhelp32Snapshot.argtypes=[w.DWORD,w.DWORD];kernel.CreateToolhelp32Snapshot.restype=w.HANDLE
    kernel.Process32FirstW.argtypes=kernel.Process32NextW.argtypes=[w.HANDLE,ctypes.POINTER(ProcessEntry)]
    kernel.OpenProcess.argtypes=[w.DWORD,w.BOOL,w.DWORD];kernel.OpenProcess.restype=w.HANDLE
    kernel.QueryFullProcessImageNameW.argtypes=[w.HANDLE,w.DWORD,w.LPWSTR,ctypes.POINTER(w.DWORD)]
    kernel.CloseHandle.argtypes=[w.HANDLE];kernel.WaitForSingleObject.argtypes=[w.HANDLE,w.DWORD]
    snapshot=kernel.CreateToolhelp32Snapshot(2,0)
    if snapshot==ctypes.c_void_p(-1).value:raise ctypes.WinError(ctypes.get_last_error())
    wanted=str(Path(executable).resolve()).casefold();result=[]
    try:
        entry=ProcessEntry();entry.size=ctypes.sizeof(entry)
        ok=kernel.Process32FirstW(snapshot,ctypes.byref(entry))
        if not ok:raise ctypes.WinError(ctypes.get_last_error())
        while ok:
            if entry.name.lower()=='texstudio.exe':
                handle=kernel.OpenProcess(0x00101000,False,entry.pid)
                if not handle and ctypes.get_last_error()!=87:
                    raise RuntimeError('无法核对正在运行的 TeXstudio。 / Cannot verify running editor.')
                if handle:
                    name=ctypes.create_unicode_buffer(32768);length=w.DWORD(len(name))
                    if not kernel.QueryFullProcessImageNameW(handle,0,name,ctypes.byref(length)):
                        kernel.CloseHandle(handle)
                        raise RuntimeError('无法核对编辑器位置。 / Cannot verify running editor path.')
                    if name.value.casefold()==wanted:
                        result.append((entry.pid,handle))
                    else:kernel.CloseHandle(handle)
            ok=kernel.Process32NextW(snapshot,ctypes.byref(entry))
        if ctypes.get_last_error()!=18:raise ctypes.WinError(ctypes.get_last_error())
    except Exception:
        for _,handle in result:kernel.CloseHandle(handle)
        raise
    finally:kernel.CloseHandle(snapshot)
    return kernel,result


def digest(data):
    return hashlib.sha256(data).hexdigest()


def check_path(root, path):
    """Reject junctions, symlinks and redirected targets inside a managed tree."""
    relative = path.relative_to(root)
    current = root
    for part in relative.parts:
        current /= part
        try:
            meta = current.lstat()
        except FileNotFoundError:
            continue
        if getattr(meta, 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT or current.is_symlink():
            raise RuntimeError(f'不操作链接或重定向目录。 / Redirected path: {current}')
    if path.resolve() != path or not path.resolve().is_relative_to(root):
        raise RuntimeError(f'安装路径无效。 / Invalid path: {path}')


def require_x64(path):
    """Check the COFF machine and optional header without loading any binary."""
    try:
        with path.open('rb') as source:
            head = source.read(64)
            if len(head) == 64 and head[:2] == b'MZ':
                source.seek(struct.unpack_from('<I', head, 60)[0])
                pe = source.read(26)
                if (len(pe) == 26 and pe[:6] == b'PE\0\0\x64\x86'
                        and pe[24:] == b'\x0b\x02'):
                    return
    except FileNotFoundError:
        pass
    raise RuntimeError(f'需要 Windows x64 便携版，缺少文件或架构不匹配。 / Missing or incompatible x64 file: {path.name}')


def compatibility(directory, plugin):
    if sys.platform != 'win32' or sys.version_info < (3, 11):
        raise RuntimeError('需要 Windows 和 Python 3.11+。 / Windows and Python 3.11+ required.')
    for name in ('texstudio.exe', 'Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Widgets.dll', 'libstdc++-6.dll', 'libgcc_s_seh-1.dll'):
        path = directory / name
        check_path(directory, path)
        require_x64(path)
    versions = {qt_version(directory / f'Qt6{part}.dll')[:3] for part in ('Core', 'Gui', 'Widgets')}
    if len(versions) != 1 or not versions.issubset(SUPPORTED_QT):
        found = ', '.join('.'.join(map(str,v)) or '?' for v in sorted(versions))
        raise RuntimeError(f'检测到 Qt {found}。 / Supported Qt versions: 6.11.2, 6.12.0 (MinGW x64).')
    require_x64(plugin)
    for name in ('backend/main.py', 'backend/appserver.py', 'native/host_bridge.js', 'native/codexstyle.json'):
        if not (ROOT / name).is_file():
            raise RuntimeError(f'请完整解压发行包。 / Extract the entire release. Missing {name}')
    return '.'.join(map(str, next(iter(versions))))


def check_idle(exe):
    kernel, active = editor_processes(exe)
    for _, handle in active:
        kernel.CloseHandle(handle)
    if active:
        raise RuntimeError('请保存文稿并正常退出所选 TeXstudio 后重试。 / Save your work and close the selected TeXstudio first.')


@contextmanager
def exclusive(directory):
    """Serialize installers sharing either a package or a target editor."""
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    kernel.CreateMutexW.argtypes = [ctypes.c_void_p, w.BOOL, w.LPCWSTR]
    kernel.CreateMutexW.restype = w.HANDLE
    kernel.CloseHandle.argtypes = [w.HANDLE]
    handles = []
    try:
        for location in (ROOT, directory):
            name = 'Local\\TeXstudioCodexUpdate-' + digest(str(location).casefold().encode('utf8'))[:20]
            ctypes.set_last_error(0)
            handle = kernel.CreateMutexW(None, False, name)
            if not handle:
                raise ctypes.WinError(ctypes.get_last_error())
            handles.append(handle)
            if ctypes.get_last_error() == 183:
                raise RuntimeError('安装程序正在运行。 / Another installation is running.')
        yield
    finally:
        for handle in handles:
            kernel.CloseHandle(handle)


def read_optional(path):
    try:
        return path.read_bytes()
    except FileNotFoundError:
        return None


def read_record(data):
    if data is None:
        return {}
    value = json.loads(data.decode('utf-8-sig'))
    if not isinstance(value, dict):
        raise RuntimeError('配置格式无效。 / Invalid configuration.')
    return value


def managed_config(cfg, inventory, exe, dll):
    return (cfg.get('installer') == INSTALLER and cfg.get('installId')
            and cfg.get('installId') == inventory.get('installId')
            and cfg.get('hostMacroName') == NAME
            and Path(cfg.get('applicationRoot','')) == ROOT
            and Path(cfg.get('stateDirectory','')) == ROOT/'state/ui'
            and inventory.get('status') == 'installed'
            and Path(inventory.get('texstudio','')) == exe
            and Path(inventory.get('dll','')) == dll
            and Path(inventory.get('profile','')) == exe.parent/'config')


def inspect_macros(profile):
    folder = profile/'macro'
    check_path(profile.parent, folder)
    indexed = []
    for file in folder.glob('Macro_*.txsMacro'):
        check_path(profile.parent, file)
        match = re.fullmatch(r'Macro_(0|[1-9]\d*)\.txsMacro', file.name)
        if not match:
            raise RuntimeError('用户宏命名不规范，请先核对。 / Unexpected macro filename.')
        data = file.read_bytes()
        indexed.append((int(match[1]), file, read_record(data), data))
    indexed.sort(key=lambda entry:entry[0])
    if [row[0] for row in indexed] != list(range(len(indexed))):
        raise RuntimeError('原有宏编号不连续。 / Macro numbering has gaps.')
    return indexed


def commit(directory, exe, before, writes, backup, report, result):
    """Preserve original bytes and undo only files still matching our own writes."""
    def validate(path):
        check_path(ROOT if path == ROOT/'state/installation.json' else directory, path)

    check_path(ROOT, backup)
    for path, data in before.items():
        if data is not None:
            validate(path)
            dest = backup / path.name
            if dest.exists():
                raise RuntimeError('备份已存在。 / Backup already exists.')
            atomic_write(dest, data)
    check_idle(exe)
    for path, data in before.items():
        validate(path)
        if read_optional(path) != data:
            raise RuntimeError(f'安装期间文件已变更。 / File changed: {path.name}')
    changed = []
    try:
        for path, data in writes.items():
            if data == before[path]:
                continue
            validate(path)
            if read_optional(path) != before[path]:
                raise RuntimeError(f'文件已变更。 / File changed: {path.name}')
            if data is None:
                path.unlink()
            else:
                atomic_write(path, data)
            changed.append(path)
        check_idle(exe)
        for path in changed:
            validate(path)
            if read_optional(path) != writes[path]:
                raise RuntimeError(f'写入校验失败。 / Verification failed: {path.name}')
        if report:
            report(result)
    except Exception as exc:
        incomplete = []
        for path in reversed(changed):
            try:
                validate(path)
                if read_optional(path) != writes[path]:
                    incomplete.append(path.name)
                    continue
                if before[path] is None:
                    path.unlink()
                else:
                    atomic_write(path, before[path])
            except (OSError, RuntimeError):
                incomplete.append(path.name)
        if incomplete:
            raise RuntimeError(f'回滚未完成。 / Recovery needed ({", ".join(incomplete)}). Backup: {backup}') from exc
        raise
    return result


def install(directory, profile, report=None, plugin=PLUGIN, *, check=False, uninstall=False):
    directory = Path(directory).resolve(strict=True)
    profile = Path(profile)
    if profile != directory/'config' or directory == ROOT:
        raise RuntimeError('请选用独立便携版的 config 目录。 / Expected a separate portable installation with config/.')
    exe = directory/'texstudio.exe'
    dll = directory/'styles/codexsidebar.dll'
    config = directory/'codex-sidebar.json'
    ini = profile/'texstudio.ini'
    inventory = ROOT/'state/installation.json'
    for path in (ini, dll, config, exe):
        check_path(directory, path)
    check_path(ROOT, inventory)
    check_idle(exe)
    if not ini.is_file():
        raise RuntimeError('请先启动便携版并正常退出。 / Start TeXstudio once and exit. Expected config/texstudio.ini.')
    before = {p: read_optional(p) for p in (ini, config, dll, inventory)}
    raw = before[ini]
    original_line = style_line(raw)
    style = original_line.split(b'=', 1)[1].strip().decode('utf-8-sig').strip('"') if original_line else ''
    existing = read_record(before[config])
    record = read_record(before[inventory])
    indexed = inspect_macros(profile)
    before.update((file,data) for _,file,_,data in indexed)
    hosts = [(n,file,item) for n,file,item,_ in indexed if item.get('abbrev') == ABBREVIATION or item.get('name') == NAME]
    occupied = (before[config] is not None or before[dll] is not None or hosts
                or style.casefold() == 'codexsidebar' or record.get('status') == 'installed')
    managed = managed_config(existing, record, exe, dll)
    if occupied and not managed:
        raise RuntimeError('检测到其他侧栏、同名宏或已绑定的安装。 / Existing integration found. Use a clean portable copy.')
    if managed:
        if before[dll] is None or digest(before[dll]) != record.get('sha256') or len(hosts) != 1:
            raise RuntimeError('组件或托管宏已变更，已停止。 / Modified or missing managed component.')
        position, host, value = hosts[0]
        if (value.get('abbrev') != ABBREVIATION or value.get('name') != NAME
                or digest(as_json(value.get('tag'))) != record.get('hostScriptSha256')):
            raise RuntimeError('托管宏已被编辑，未覆盖。 / Modified host macro.')
    else:
        host = profile/'macro'/f'Macro_{len(indexed)}.txsMacro'
        check_path(directory, host)
        before[host] = None
    backup = ROOT/'state/backups'/datetime.now().strftime('%Y%m%d-%H%M%S-%f')
    if uninstall:
        if not managed:
            raise RuntimeError('未检测到由本目录安装的插件。 / This package does not own an installation here.')
        restored = raw
        if style.casefold() == 'codexsidebar':
            line = record.get('originalStyle')
            if line is not None:
                line = base64.b64decode(line, validate=True)
                if not re.fullmatch(rb'X11\\Style=[^\n\r]*(?:\r?\n)?', line):
                    raise RuntimeError('样式备份无效。 / Invalid style backup.')
            restored = update_style(raw, line)
        # TeXstudio expects contiguous indexes. Shift only macros after our slot.
        writes = {ini:restored}
        for n in range(position, len(indexed)-1):
            writes[indexed[n][1]] = indexed[n+1][3]
        writes[indexed[-1][1]] = None
        writes[config] = None
        writes[dll] = None
        result = {'status':'uninstalled', 'texstudio':str(exe), 'backup':str(backup),
                  'version':record.get('version'), 'preservedMacros':len(indexed)-1}
    else:
        qt = compatibility(directory, plugin)
        if style in ('Orion Dark', 'Adwaita (txs)', 'Adwaita Dark (txs)'):
            raise RuntimeError('请先切换到 Fusion 或 Windows 样式。 / Select Fusion or Windows before installation.')
        if not (profile/'macro').exists() and re.search(rb'(?m)^(Macros\\0|User\\Tags)=', raw):
            raise RuntimeError('发现旧格式用户宏。 / Legacy macro configuration found.')
        payload = Path(plugin).read_bytes()
        version = read_record((ROOT/'native/codexstyle.json').read_bytes())['version']
        if check:
            return {'status':'compatible','texstudio':str(exe),'qt':qt,'version':version,
                    'installedVersion':record.get('version') if managed else None}
        if managed and record.get('sha256') == digest(payload) and style.casefold() == 'codexsidebar':
            return record
        if managed and style.casefold() == 'codexsidebar':
            original = record.get('originalStyle')
            base = existing.get('baseStyle', 'windows11')
            highlight = existing.get('highlightWindowsStyle', False)
        else:
            original = base64.b64encode(original_line).decode() if original_line is not None else None
            highlight = style == 'windows11 (highlight)'
            base = 'windows11' if highlight else style or 'windows11'
        identity = existing.get('installId') or uuid.uuid4().hex
        cfg = {**existing, 'installer':INSTALLER,'installId':identity,'applicationRoot':str(ROOT),
               'python':str(Path(sys.executable).with_name('python.exe')),
               'stateDirectory':str(ROOT/'state/ui'),'baseStyle':base,'highlightWindowsStyle':highlight,
               'originalStyle':original, 'hostMacroName':NAME, 'legacyActionNames':[]}
        bridge = macro()
        patched = update_style(raw)
        result = {'status':'installed','version':version,'installId':identity,'texstudio':str(exe),
                  'profile':str(profile),'backup':str(backup),'dll':str(dll),'sha256':digest(payload),
                  'internalMacro':str(host),'hostScriptSha256':digest(as_json(bridge['tag'])),
                  'preservedMacros':len(indexed)-int(bool(managed)), 'originalStyle':original,'qt':qt,
                  'styleOnlyChanged':update_style(patched, original_line) == raw}
        writes = {dll:payload,config:as_json(cfg),host:as_json(bridge),ini:patched}
    writes[inventory] = as_json(result)
    return commit(directory, exe, before, writes, backup, report, result)


def dialog(uninstall):
    import tkinter as tk
    from tkinter import filedialog, messagebox
    window = tk.Tk()
    window.withdraw()
    try:
        if uninstall:
            record = read_record(read_optional(ROOT/'state/installation.json'))
            if record.get('status') != 'installed':
                raise RuntimeError('当前解压目录没有安装记录。 / No installation record in this package.')
            directory = Path(record['texstudio']).parent
            prompt = ('移除侧栏并保留本地草稿与设置？\n'
                      'Remove the sidebar and keep local drafts and settings?\n\n')
        else:
            file = filedialog.askopenfilename(title='选择便携版 texstudio.exe / Select portable texstudio.exe',
                                               filetypes=[('TeXstudio','texstudio.exe')],parent=window)
            if not file:
                return None
            if Path(file).name.casefold() != 'texstudio.exe':
                raise RuntimeError('请选择 texstudio.exe。 / Select texstudio.exe.')
            directory = Path(file).parent
            prompt = ('将侧栏安装到此便携版？请保留当前解压目录。\n'
                      'Install the sidebar here? Keep this extracted folder in place.\n\n')
        return directory if messagebox.askokcancel('TeX Assistant',prompt+str(directory),parent=window) else None
    finally:
        window.destroy()


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    target=parser.add_mutually_exclusive_group(required=True)
    target.add_argument('--texstudio-dir',type=Path,help='Portable directory containing texstudio.exe')
    target.add_argument('--gui',action='store_true',help='Open the Windows installer dialog')
    parser.add_argument('--profile',type=Path,help='Portable config/ only')
    action=parser.add_mutually_exclusive_group()
    action.add_argument('--check',action='store_true',help='Check compatibility without writing')
    action.add_argument('--uninstall',action='store_true',help='Remove only this installation')
    args=parser.parse_args()
    try:
        if os.name!='nt' or sys.version_info < (3,11):
            raise RuntimeError('需要 Windows 和 Python 3.11+。 / Windows and Python 3.11+ required.')
        directory = dialog(args.uninstall) if args.gui else args.texstudio_dir
        if not directory:
            return 0
        directory=directory.resolve(strict=True)
        profile=args.profile.resolve(strict=True) if args.profile else directory/'config'
        with exclusive(directory):
            result=install(directory,profile,check=args.check,uninstall=args.uninstall)
        if args.gui:
            from tkinter import messagebox
            messagebox.showinfo('TeX Assistant', {
                'installed':'安装成功，请重开 TeXstudio。 / Installed. Reopen TeXstudio.',
                'uninstalled':'卸载成功，已保留本地数据。 / Removed. Local data retained.',
                'compatible':'兼容性检查通过。 / Compatibility checked.'
            }[result['status']])
        print(json.dumps(result,ensure_ascii=False))
        return 0
    except Exception as error:
        print(str(error),file=sys.stderr)
        return 1


if __name__=='__main__':
    raise SystemExit(main())
