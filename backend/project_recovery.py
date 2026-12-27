"""Check project references before removing files in an explicit undo.

Only ordinary local sources below the verified project root are inspected.
Names are compared literally. Nothing is evaluated, executed or sent to Codex.
"""
from hashlib import sha256
from pathlib import Path
import re
import stat

from project_store import ProjectFileError

_SOURCES = {'.tex', '.texi', '.tikz', '.pgf', '.sty', '.cls', '.bib'}
_LIMIT = '项目源文件较多或无法完整核对引用，项目文件已保留。'


def already_restored(store,receipt):
    # A connection can drop after _discard() but before delivery of the
    # successful reply. Never regenerate a missing manifest or repeat writes.
    if not isinstance(receipt,dict) or not re.fullmatch('[a-f0-9]{32}',str(receipt.get('id',''))):
        return False
    if (store.state_dir/'project-undo'/receipt['id']).exists():
        return False
    rows=receipt.get('files')
    return (isinstance(rows,list) and 0<len(rows)<=16 and
            all(isinstance(row,dict) and 'before' in row and
                store.fingerprint(store.canonical(row.get('path'),write=True))==row['before']
                for row in rows))


def _references(body, names):
    # Protect literal full filenames, plus TeX's extension-free input syntax
    # and \graphicspath. A false positive is preferable to deleting an asset.
    text=body.replace('\\','/').casefold()
    for name in names:
        base=Path(name).name.casefold()
        stem=Path(base).stem
        if base in text or re.search(r'(?:[/{,])\s*'+re.escape(stem)+r'\s*(?:[,}])',text):
            return name
    return None


def guard_deletions(store, desired):
    new=[name for name,data in desired.items() if data is None]
    if not new:
        return {}
    limits=64*1024*1024
    checked={}
    pending=[store.root]
    replacing={k.casefold() for k in desired}
    def validate(rel,data):
        nonlocal limits
        limits-=len(data)
        if limits<0 or len(checked)>=220:
            raise ProjectFileError(_LIMIT)
        try:
            body=data.decode('utf-8-sig')
        except UnicodeError as exc:
            raise ProjectFileError(f'无法读取 {rel} 核对引用，项目文件已保留。') from exc
        ref=_references(body,new)
        if ref:
            raise ProjectFileError(f'{rel} 仍引用 {ref}，本轮文件已保留。请移除引用并保存后再试。')
    for name,data in desired.items():
        if data is not None and Path(name).suffix.lower() in _SOURCES:
            validate(name,data)
    count=0
    while pending:
        folder=pending.pop()
        if folder.resolve(strict=True)!=folder:
            raise ProjectFileError(_LIMIT)
        for path in folder.iterdir():
            count+=1
            if count>12000:
                raise ProjectFileError(_LIMIT)
            if path.name.startswith('.') or path==store.state_dir or path.name.casefold() in {
                    'node_modules','__pycache__','project-undo','appdata'}:
                continue
            info=path.lstat()
            if stat.S_ISLNK(info.st_mode) or getattr(info,'st_reparse_tag',0)&0x20000000:
                continue
            if getattr(info,'st_file_attributes',0)&(stat.FILE_ATTRIBUTE_HIDDEN|stat.FILE_ATTRIBUTE_SYSTEM):
                continue
            if stat.S_ISDIR(info.st_mode):
                pending.append(path)
                continue
            if path.suffix.lower() not in _SOURCES:
                continue
            rel=path.relative_to(store.root).as_posix()
            if rel.casefold() in replacing:
                continue
            data=store.read(rel)
            validate(rel,data)
            checked[rel]=sha256(data).hexdigest()
    return checked
