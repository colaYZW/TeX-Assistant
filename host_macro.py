from pathlib import Path

ROOT=Path(__file__).resolve().parent
ABBREVIATION='codex-sidebar-host'
NAME='Codex Sidebar Host'


def macro():
    return {'formatVersion':2,'name':NAME,'type':'Script',
            'tag':(ROOT/'native/host_bridge.js').read_text(encoding='utf8').splitlines(),
            'description':['Internal communication for the Codex dock. No file is saved by this macro.'],
            'abbrev':ABBREVIATION,'trigger':'','menu':'Codex','shortcut':'','checkState':2}
