"""Build a pair of release ZIPs from an explicit file list. Never copy the working tree."""
from hashlib import sha256
import json
from pathlib import Path, PurePosixPath
import re
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "dist"
DLL = "build/plugins/styles/codexsidebar.dll"
MATH_TREE = "75ea5f04d77a5041f70e0263fe5762310daa908de2177b1802291382a69d64e1"


def names(folder, words):
    return {folder + "/" + name for name in words.split()}


COMMON = set("""README.md README.zh-CN.md CHANGELOG.md LICENSE NOTICE THIRD_PARTY_NOTICES.md
Install.cmd Uninstall.cmd install.py host_macro.py samples/demo.tex vendor/mathjax-manifest.json
tools/math_worker.cjs tools/update_dll.py native/host_bridge.js native/codexstyle.json
native/toolbar-default.png""".split())
COMMON |= names("licenses", """GCC-exception-3.1.txt GPL-3.0.txt LGPL-2.1.txt LGPL-3.0.txt
MathJax-font-OFL-1.1.txt MinGW-w64-runtime.txt winpthreads.txt Zotero-Codex-MIT.txt""")
COMMON |= names("backend", """answer_route.py appserver.py context_usage.py desktop_ipc.py feedback.py
main.py project_files.py project_history.py project_media.py project_recovery.py project_store.py
user_input.py windows_job.py""")
COMMON |= names("docs", """BUILD.md PROVENANCE.md SAFETY.md VALIDATION.md RELEASE.md demo.html
sample-paper.pdf checks/codex.json checks/no-mention.json checks/installer.json checks/qt611.json checks/qt612.json
checks/parallel.json images/00-license.png images/08-narrow.png images/09-running.png
images/10-waiting.png images/12-conflict.png images/13-saved.png
images/01-before.png images/02-parallel.png images/03-built.png images/04-chat.png
images/05-editor.png images/06-diff.png images/download-zh.svg images/download-en.svg
images/version.svg images/walkthrough-zh.gif images/walkthrough-en.gif""")
SOURCE = set(""".gitattributes .gitignore tools/build.py tools/get_sdk.py
tools/package_release.py tools/sdk-lock.json""".split())
SOURCE |= names("native", """appearance.inc build_integration.h build_integration.inc controller.inc license_info.inc task_slots.inc
conversation_tabs.inc edit_origin.inc edit_receipt.inc editor_plan.inc history_navigation.inc history_window.inc
model_picker.inc panel.inc parallel_edits.inc project_edits.inc rendering.inc selection_context.inc
sidebar.cpp tab_state.inc toolbar.qrc user_questions.inc""")
SOURCE |= names("tests", """public_backend.py public_flow.js public_native.py test_answer_route.py
test_context_usage.py test_desktop_ipc.py test_edit_rebase_bridge.cjs test_feedback.py
test_history_sync.py test_install.py test_project_history.py test_project_intent.py
test_privacy.py test_project_media.py test_project_recovery.py test_project_steer.py test_project_store.py
test_project_turn.py test_quiet_delivery.py test_user_input.py""")


def checked_file(name):
    path = ROOT / name
    if (not path.is_file() or path.is_symlink() or path.resolve() != path
            or not path.resolve().is_relative_to(ROOT) or path.stat().st_nlink > 1):
        raise ValueError(f"Missing or redirected release file: {name}")
    return path.read_bytes()


def inputs():
    prefix = "vendor/mathjax/"
    tree = sha256()
    data = {}
    folder = ROOT / prefix
    if folder.resolve() != folder:
        raise ValueError("Redirected vendor library")
    for name in sorted(f.relative_to(folder).as_posix() for f in folder.rglob("*") if f.is_file()):
        blob = checked_file(prefix + name)
        tree.update(name.encode() + b"\0" + sha256(blob).digest())
        data[prefix + name] = blob
    if tree.hexdigest() != MATH_TREE:
        raise ValueError("MathJax file set differs from the reviewed 3.2.2 package")
    for name in COMMON | SOURCE | {DLL}:
        data[name] = checked_file(name)
    return data


def sanity(name, data):
    if "\\" in name or ".." in PurePosixPath(name).parts or ":" in name or name.startswith("/"):
        raise ValueError(f"Unsafe archive name: {name}")
    if name.startswith("vendor/mathjax/"):
        return  # Verified as a complete, pinned upstream tree.
    checks = [str(ROOT), str(Path.home()), str(ROOT.parent)]
    for path in checks:
        for separator in ("/", "\\", "\\\\"):
            pattern = path.replace("\\", "/").replace("/", separator)
            if len(pattern) >= 5 and any(pattern.encode(enc) in data for enc in ("utf-8", "utf-16-le")):
                raise ValueError(f"Local path in {name}")
    if re.search(rb"(?:sk-(?:proj-)?[A-Za-z0-9_-]{30,}|gh[pousr]_[A-Za-z0-9]{30,}|-----BEGIN [A-Z ]*PRIVATE KEY-----)", data):
        raise ValueError(f"Credential-like value in {name}")
    if re.search(rb"(?i)[a-z]:[\\/]+users[\\/]+[^\\/\s]+", data.replace(b"\0",b"")):
        raise ValueError(f"User profile in {name}")


def write_archives(out):
    blobs = inputs()
    for name, data in blobs.items():
        sanity(name, data)
    version = json.loads(blobs["native/codexstyle.json"])["version"]
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+(?:-[a-z0-9.]+)?",version):
        raise ValueError("Invalid release version")
    if not blobs[DLL].startswith(b"MZ"):
        raise ValueError("Build the Windows plugin first")
    folder = f"TeX-Assistant-v{version}"
    if f">v{version}</text>".encode() not in blobs["docs/images/version.svg"]:
        raise ValueError("Update the release badge to match the plugin version")
    for name in ("README.md", "README.zh-CN.md", "docs/RELEASE.md"):
        if (folder + "-windows-x64.zip").encode() not in blobs[name]:
            raise ValueError(f"Installation filename out of date in {name}")
    for name in ("CHANGELOG.md", "docs/demo.html", "docs/VALIDATION.md",
                 "docs/PROVENANCE.md", "THIRD_PARTY_NOTICES.md"):
        if ("v" + version).encode() not in blobs[name]:
            raise ValueError(f"Release version missing in {name}")
    if (f"'version': '{version}'".encode() not in blobs["backend/appserver.py"]
            or version.encode() not in blobs[DLL]):
        raise ValueError("Rebuild the DLL and check the App Server client version")
    for runtime in ("qt611", "qt612"):
        check = json.loads(blobs[f"docs/checks/{runtime}.json"])
        if (check["version"] != version or not check["passed"] or check.get("peakConcurrent") != 3
                or not check.get("queuedBuildVerified") or not check.get("lateIDVerified")
                or not check.get("parallelChecks") or not check.get("restartChecks")
                or not check.get("historyChecks")):
            raise ValueError(f"Missing successful editor checks for {runtime} {version}")
    checks = json.loads(blobs["docs/checks/installer.json"])
    if any(check.get("version") != version for check in checks.values()):
        raise ValueError("Installer report belongs to a different version")
    server = json.loads(blobs["docs/checks/codex.json"])
    if server.get("version") != version or not server.get("passed"):
        raise ValueError("Codex report belongs to a different version")
    parallel = json.loads(blobs["docs/checks/parallel.json"])
    if (not parallel.get("passed") or parallel.get("version") != version
            or parallel.get("concurrentThreads") != 3
            or parallel.get("backendSha256") != sha256(blobs["backend/appserver.py"]).hexdigest()
            or parallel.get("backendEntrySha256") != sha256(blobs["backend/main.py"]).hexdigest()):
        raise ValueError("Missing current parallel conversation checks")
    sums = []
    for label in ("source", "windows-x64"):
        path = out / f"{folder}-{label}.zip"
        files = sorted(set(blobs) - ({DLL} if label=="source" else SOURCE))
        with ZipFile(path, "w") as z:
            for name in files:
                info = ZipInfo(folder + "/" + name, date_time=(2000,1,1,0,0,0))
                info.create_system = 3
                info.external_attr = 0o100644 << 16
                z.writestr(info,blobs[name],compress_type=ZIP_DEFLATED,compresslevel=9)
        with ZipFile(path) as z:
            if z.testzip() or z.namelist()!=[folder+"/"+n for n in files] or any(
                    z.read(folder+"/"+n)!=blobs[n] for n in files):
                raise ValueError("Archive verification failed")
        sums.append(f"{sha256(path.read_bytes()).hexdigest()}  {path.name}")
        print(path.name, len(files), "files")
    (out/"SHA256SUMS.txt").write_text("\n".join(sums)+"\n",encoding="ascii",newline="\n")


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    if OUT.resolve() != OUT:
        raise ValueError("Do not redirect dist/")
    with tempfile.TemporaryDirectory(dir=OUT) as directory:
        temp=Path(directory)
        write_archives(temp)
        for path in sorted(temp.iterdir(),key=lambda p:p.suffix==".txt"):
            path.replace(OUT/path.name)
