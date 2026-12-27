"""Data-only project files: bounded reads, checked writes and per-reply undo.

The controller supplies a trusted project directory and the set of editor-owned
paths. Model output can only name relative files. No payload is ever executed.
"""

from contextlib import ExitStack, contextmanager
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import stat
import threading
from uuid import uuid4


class ProjectFileError(ValueError):
    pass


WRITE_EXTENSIONS = frozenset('.pdf .png .tex .bib .py .m .r .jl .gp .gnuplot .asy .tikz .pgf .svg .csv .dat .txt .sty .texi'.split())
READ_EXTENSIONS = WRITE_EXTENSIONS | {'.jpg', '.jpeg', '.cls', '.bst', '.tsv'}
MAX_FILE_BYTES = 32 * 1024 * 1024
MAX_TOTAL_BYTES = 64 * 1024 * 1024
MAX_OUTPUTS = 16

_RESERVED = re.compile(r'(?:CON|PRN|AUX|NUL|CLOCK\$|CONIN\$|CONOUT\$|(?:COM|LPT)[0-9¹²³])', re.I)
_INVALID = re.compile(r'[<>:"|?*\x00-\x1f\x7f\ud800-\udfff]')
_PRIVATE = {'__pycache__', 'node_modules', 'system volume information', '$recycle.bin',
            'appdata', 'startup', '启动', 'project-undo'}
_AUTOLOAD = {'__init__.py', '__main__.py', 'sitecustomize.py', 'usercustomize.py', 'conftest.py',
             'startup.m', 'finish.m', 'startup.jl', 'matlabrc.m'}
_LOCK = threading.RLock()


def _digest(data):
    return sha256(data).hexdigest() if data is not None else None


def _local(path):
    if not isinstance(path, (str, Path)) or '\x00' in str(path):
        raise ProjectFileError('项目位置无效。')
    raw = os.fspath(path)
    if os.name == 'nt' and raw.startswith('\\\\?\\') and re.match(r'[A-Za-z]:\\', raw[4:]):
        raw = raw[4:]
    path = Path(raw)
    if not path.is_absolute() or str(path).startswith(('\\\\', '//')):
        raise ProjectFileError('请使用本机项目的绝对路径。')
    return path


def _check_type(info, directory):
    # Mount points and junctions use the name-surrogate bit. Normal hydrated
    # cloud files can have FILE_ATTRIBUTE_REPARSE_POINT without redirecting a name.
    if stat.S_ISLNK(info.st_mode) or getattr(info, 'st_reparse_tag', 0) & 0x20000000:
        raise ProjectFileError('项目路径包含链接或目录联接，已停止操作。')
    if directory:
        if not stat.S_ISDIR(info.st_mode):
            raise ProjectFileError('项目路径中的上级目录无效。')
    elif not stat.S_ISREG(info.st_mode) or info.st_nlink != 1:
        raise ProjectFileError('只允许操作普通文件，不能操作硬链接。')


def _checked_read(path, limit=MAX_FILE_BYTES):
    try:
        info = path.lstat()
    except FileNotFoundError:
        return None
    _check_type(info, False)
    if info.st_size > limit:
        raise ProjectFileError(f'文件超过读取上限，未操作 {path.name}。')
    with path.open('rb') as source:
        opened = os.fstat(source.fileno())
        _check_type(opened, False)
        if not os.path.samestat(info, opened):
            raise ProjectFileError('打开文件时位置发生变化，请重试。')
        data = source.read(limit+1)
    if len(data) != info.st_size or len(data) > limit:
        raise ProjectFileError('读取时文件发生变化，请重试。')
    return data


if os.name == 'nt':
    import ctypes
    from ctypes import wintypes as w
    _win = ctypes.WinDLL('kernel32', use_last_error=True)
    _win.CreateFileW.restype = w.HANDLE
    _win.CreateFileW.argtypes = [w.LPCWSTR, w.DWORD, w.DWORD, w.LPVOID, w.DWORD, w.DWORD, w.HANDLE]
    _win.CloseHandle.argtypes = [w.HANDLE]
    _win.ReplaceFileW.argtypes = [w.LPCWSTR, w.LPCWSTR, w.LPCWSTR, w.DWORD, w.LPVOID, w.LPVOID]
    _win.ReplaceFileW.restype = w.BOOL


def _pin(path, handles):
    if os.name == 'nt':
        # Keep the directory name stable across the file operation. Do not
        # follow a junction swapped into place between checking and opening.
        # FILE_LIST_DIRECTORY is essential: a metadata-only handle permits
        # renaming even when FILE_SHARE_DELETE is omitted.
        handle = _win.CreateFileW(str(path), 1, 3, None, 3, 0x02200000, None)
        if handle == ctypes.c_void_p(-1).value:
            raise ctypes.WinError(ctypes.get_last_error())
        handles.callback(_win.CloseHandle, handle)
    _check_type(path.lstat(), True)
    if path.resolve(strict=True) != path:
        raise ProjectFileError('目录实际位置已变化，未操作文件。')


@contextmanager
def _errors():
    try:
        yield
    except PermissionError as exc:
        raise ProjectFileError('项目文件被占用、只读或无权写入。请关闭占用程序并检查文件权限。') from exc
    except (OSError, RuntimeError) as exc:
        raise ProjectFileError('无法核对或写入项目文件，请检查目录、权限与磁盘空间。') from exc


def _save(path, data):
    with path.open('xb') as out:
        out.write(data)
        out.flush()
        os.fsync(out.fileno())


def _rename_new(source, target):
    # Windows rename never overwrites. The link on POSIX provides no-clobber
    # semantics for the test runner as well.
    if os.name == 'nt':
        os.rename(source, target)
    else:
        os.link(source, target)
        source.unlink()


def _change_file(path, desired, current):
    """Commit one replacement or reverse one previous change."""
    stage = path.with_name('.txs-'+uuid4().hex+'.tmp')
    old = path.with_name('.txs-'+uuid4().hex+'.prev')
    try:
        if desired is not None:
            _save(stage, desired)
        if _checked_read(path) != current:
            raise ProjectFileError(f'{path.name} 在等待期间已变化，未覆盖你的修改。')
        if current is None:
            _rename_new(stage, path)
        elif desired is None:
            _rename_new(path, old)
        elif os.name == 'nt':
            # Retain the actual displaced file until it has been verified.
            if not _win.ReplaceFileW(str(path), str(stage), str(old), 0, None, None):
                error = ctypes.WinError(ctypes.get_last_error())
                if old.exists() and not path.exists():
                    _rename_new(old, path)
                raise error
        else:
            os.replace(stage, path)
        if old.exists():
            try:
                if _checked_read(old) != current:
                    raise ProjectFileError(f'{path.name} 在提交时有其他修改，已中止。')
                old.unlink()
            except (OSError, ProjectFileError):
                # The replacement itself has already occurred. Restore the
                # displaced copy only if no one has edited its successor.
                try:
                    if desired is None:
                        _rename_new(old, path)
                    elif _checked_read(path) == desired:
                        os.replace(old, path)
                    else:
                        raise ProjectFileError('提交后目标已变化。')
                except (OSError, ProjectFileError) as recovery:
                    raise _RecoveryNeeded(f'{path.name} 同时被其他程序使用，请核对同目录的 {old.name}。') from recovery
                raise
    finally:
        stage.unlink(missing_ok=True)


class ProjectStore:
    def __init__(self, root, state_dir, protected=()):
        with _errors():
            root = _local(root)
            self.root = root.resolve(strict=True)
            if self.root != root:
                raise ProjectFileError('项目根目录含有路径跳转，请打开实际的文稿目录。')
            self._identity = self.root.stat()
            _check_type(self._identity, True)
            state_dir = _local(state_dir)
            self.state_dir = state_dir.resolve()
            if self.state_dir != state_dir:
                raise ProjectFileError('侧栏状态目录包含链接，已停止操作。')
            if self.root == self.root.parent or self.root.is_relative_to(self.state_dir):
                raise ProjectFileError('请选择具体的文稿项目目录。')
            if os.name == 'nt':
                for name in ('SystemRoot','ProgramFiles','ProgramFiles(x86)','ProgramData'):
                    unsafe = os.environ.get(name)
                    if name=='SystemRoot' and unsafe and Path(unsafe,'Temp') in self.root.parents:
                        # A portable test profile can be a private subdirectory of Windows\Temp.
                        continue
                    if unsafe and self.root.is_relative_to(Path(unsafe)):
                        raise ProjectFileError('不能将系统或应用目录作为项目。')
                if str(self.root).startswith('\\\\'):
                    raise ProjectFileError('请选择本机文稿目录。')
            self.protected = {_local(p).resolve() for p in protected}
            self._undo_dir = self.state_dir / 'project-undo'

    def canonical(self, rel, *, write=False):
        with _errors():
            if not isinstance(rel, (str, Path)):
                raise ProjectFileError('缺少项目相对路径。')
            raw = str(rel).replace('\\','/')
            parts = raw.split('/')
            if not raw or len(raw) > 1024 or len(parts) > 32:
                raise ProjectFileError('项目文件路径无效。')
            for part in parts:
                if (not part or part.startswith('.') or part.endswith(('.', ' ')) or part != part.strip()
                        or _INVALID.search(part) or part.casefold() in _PRIVATE
                        or _RESERVED.fullmatch(part.split('.')[0].rstrip())):
                    raise ProjectFileError('请使用项目内的普通相对路径，不含隐藏目录、设备名或上级路径。')
            target = self.root.joinpath(*parts)
            suffix = target.suffix.lower()
            if suffix not in (WRITE_EXTENSIONS if write else READ_EXTENSIONS):
                raise ProjectFileError(f'不支持此文件类型 {target.name}。')
            if target.is_relative_to(self.state_dir) or not target.is_relative_to(self.root):
                raise ProjectFileError('路径不属于可操作的文稿目录。')
            if write and (target in self.protected or target.name.casefold() in _AUTOLOAD):
                raise ProjectFileError(f'{target.name} 由编辑器或系统管理，不能直接写入。')
            if not os.path.samestat(self.root.stat(), self._identity):
                raise ProjectFileError('项目目录在本轮中已变化。')
            current = self.root
            for index, part in enumerate(parts):
                current /= part
                try:
                    info = current.lstat()
                except FileNotFoundError:
                    break
                _check_type(info,index+1<len(parts))
                if getattr(info, 'st_file_attributes', 0) & (stat.FILE_ATTRIBUTE_HIDDEN | stat.FILE_ATTRIBUTE_SYSTEM):
                    raise ProjectFileError('不能访问隐藏文件或系统目录。')
                if current.resolve(strict=True) != current:
                    raise ProjectFileError('项目文件别名或链接不受支持。')
                if write and index+1==len(parts) and getattr(info,'st_file_attributes',0) & stat.FILE_ATTRIBUTE_READONLY:
                    raise ProjectFileError(f'{target.name} 为只读文件。')
            return raw

    def _load(self, rel):
        with ExitStack() as handles:
            _pin(self.root, handles)
            path = self.root / self.canonical(rel)
            for parent in reversed(path.parents):
                if parent != self.root and parent.is_relative_to(self.root):
                    if not parent.exists():
                        return None
                    _pin(parent, handles)
            return _checked_read(path)

    def read(self, rel):
        with _errors():
            data = self._load(rel)
            if data is None:
                raise ProjectFileError(f'找不到项目文件 {rel}。')
            return data

    def fingerprint(self, rel):
        with _errors():
            return _digest(self._load(rel))

    def _check_inputs(self, expected):
        for name, digest in expected.items():
            if self.fingerprint(name) != digest:
                raise ProjectFileError(f'{name} 在等待期间已变化，未覆盖你的修改。')

    def _apply(self, desired, previous, expected):
        with ExitStack() as handles:
            made, done = [], []
            pinned = {self.root}
            _pin(self.root, handles)
            try:
                for name in desired:
                    path = self.root / self.canonical(name, write=True)
                    for parent in reversed(path.parents):
                        if parent in pinned or not parent.is_relative_to(self.root):
                            continue
                        if not parent.exists():
                            parent.mkdir()
                            made.append(parent)
                        _pin(parent, handles)
                        pinned.add(parent)
                self._check_inputs(expected)
                for name, value in desired.items():
                    path = self.root / self.canonical(name, write=True)
                    _change_file(path, value, previous[name])
                    done.append(name)
                for name, data in desired.items():
                    if self._load(name) != data:
                        raise ProjectFileError(f'{name} 写入核对失败。')
                self._check_inputs({name: value for name, value in expected.items() if name not in desired})
            except Exception as exc:
                failed = []
                for name in reversed(done):
                    try:
                        _change_file(self.root / self.canonical(name,write=True),previous[name],desired[name])
                    except (OSError, ProjectFileError):
                        failed.append(name)
                handles.close()
                for folder in reversed(made):
                    try:
                        folder.rmdir()
                    except OSError:
                        pass
                if failed:
                    raise _RecoveryNeeded('文件已被其他程序修改，请核对以下位置。'+ '、'.join(failed)) from exc
                raise

    def _archive(self, token, data, receipt):
        directory = self._undo_dir / token
        with ExitStack() as handles:
            self.state_dir.mkdir(exist_ok=True, parents=True)
            _pin(self.state_dir, handles)
            self._undo_dir.mkdir(exist_ok=True)
            _pin(self._undo_dir, handles)
            directory.mkdir()
            try:
                with ExitStack() as active:
                    _pin(directory, active)
                    for i, value in enumerate(data.values()):
                        if value is not None:
                            _save(directory / str(i),value)
                    manifest = {'root':str(self.root),'identity':[self._identity.st_dev,self._identity.st_ino],'receipt':receipt}
                    _save(directory / 'manifest.json',json.dumps(manifest,ensure_ascii=False).encode('utf8'))
            except Exception:
                self._discard(token,len(data))
                raise

    def _discard(self, token, count):
        directory = self._undo_dir / token
        try:
            if directory.resolve(strict=True) != directory:
                return
            for name in ['manifest.json', *map(str,range(count))]:
                (directory / name).unlink(missing_ok=True)
            directory.rmdir()
        except OSError:
            # A cleanup error must not report a successfully restored editor as failed.
            pass

    def commit(self, changes, expected, *, recovery_id=None):
        with _LOCK, _errors():
            if not isinstance(changes,dict) or not 1<=len(changes)<=MAX_OUTPUTS or not isinstance(expected,dict):
                raise ProjectFileError('每轮支持 1 到 16 个项目文件。')
            if len(expected)>256:
                raise ProjectFileError('本轮需要核对的源文件过多。')
            bases = {self.canonical(name):digest for name,digest in expected.items()}
            if len({name.casefold() for name in bases})!=len(expected):
                raise ProjectFileError('原文件基准重复。')
            previous, desired = {}, {}
            names = set()
            total = old_size = 0
            for rel, data in changes.items():
                name = self.canonical(rel,write=True)
                if name.casefold() in names or name not in bases:
                    raise ProjectFileError(f'{name} 重复或缺少原文件基准。')
                names.add(name.casefold())
                if not isinstance(data,bytes) or len(data)>MAX_FILE_BYTES:
                    raise ProjectFileError(f'{name} 的文件内容无效或过大。')
                before = self._load(name)
                if _digest(before) != bases[name]:
                    raise ProjectFileError(f'{name} 在等待期间已变化，未覆盖你的修改。')
                total += len(data)
                old_size += len(before or b'')
                if max(total,old_size)>MAX_TOTAL_BYTES:
                    raise ProjectFileError('本轮文件总量超过 64 MiB，请分批处理。')
                if before != data:
                    previous[name],desired[name]=before,data
            if not desired:
                self._check_inputs(bases)
                return {'id':'','files':[]}
            # The local editor persists this ticket before the send. A model
            # file operation must never supply or override the ticket.
            token=uuid4().hex if recovery_id is None else recovery_id
            if not isinstance(token,str) or not re.fullmatch('[a-f0-9]{32}',token):
                raise ProjectFileError('项目文件恢复编号无效。')
            receipt={'id':token, 'files':[{'path':p,'before':_digest(previous[p]),'after':_digest(data)}
                                          for p,data in desired.items()]}
            self._archive(token,previous,receipt)
            try:
                self._apply(desired,previous,bases)
            except _RecoveryNeeded:
                raise
            except Exception:
                self._discard(token,len(previous))
                raise
            return receipt

    def _inverse(self, receipt, *, recovering=False):
        token=receipt.get('id') if isinstance(receipt,dict) else None
        if not isinstance(token,str) or not re.fullmatch('[a-f0-9]{32}',token):
            raise ProjectFileError('撤销编号无效。')
        directory=self._undo_dir/token
        if directory.resolve()!=directory:
            raise ProjectFileError('撤销目录无效。')
        raw=_checked_read(directory/'manifest.json', 192*1024)
        try:
            meta=json.loads(raw or b'{}')
        except (ValueError,RecursionError) as exc:
            raise ProjectFileError('撤销记录已损坏。') from exc
        if (not isinstance(meta,dict) or meta.get('receipt')!=receipt or meta.get('root')!=str(self.root) or
            meta.get('identity')!=[self._identity.st_dev,self._identity.st_ino]):
            raise ProjectFileError('撤销记录已失效或不属于当前项目。')
        previous,desired,already={},{},{}
        for i,row in enumerate(receipt['files']):
            name=self.canonical(row['path'],write=True)
            data=self._load(name)
            if recovering and _digest(data)==row['before']:
                already[name]=row['before']
                continue
            if data is None or _digest(data)!=row['after']:
                raise ProjectFileError(f'{name} 已变化，整轮撤销已取消。')
            restored=None if row['before'] is None else _checked_read(directory/str(i))
            if _digest(restored)!=row['before']:
                raise ProjectFileError('原文件备份不完整，未执行撤销。')
            previous[name],desired[name]=data,restored
        return previous,desired,already

    def verify(self, receipt, *, recovering=False):
        if receipt == {'id':'','files':[]}:
            return
        with _LOCK, _errors():
            self._inverse(receipt,recovering=recovering)

    def undo(self, receipt, *, guard=None, recovering=False):
        if receipt == {'id':'','files':[]}:
            return
        with _LOCK, _errors():
            previous,desired,already=self._inverse(receipt,recovering=recovering)
            expected=guard(self,desired) if guard is not None else {}
            expected.update(already)
            expected.update({n:_digest(data) for n,data in previous.items()})
            self._apply(desired,previous,expected)
            self._discard(receipt['id'],len(receipt['files']))


class _RecoveryNeeded(ProjectFileError):
    """Keep local backups when a concurrent change prevents safe rollback."""
