# Build, install and check / 构建与验证

Use a trusted, writable Windows x64 directory. For a prebuilt package, start at **Installation**. For source, open PowerShell in the extracted root. Python 3.11+, Windows tar with 7z support and the Qt / MinGW archives are needed to compile. Source files and vendor notices are part of the distribution.

## Build from source / 从源码构建

```powershell
python -B -X utf8 tools/get_sdk.py --download
python -B -X utf8 tools/build.py
```

The download step uses the Qt archive URLs and SHA-256 digests in `tools/sdk-lock.json`. If a URL expires, use the matching trusted Qt archives in `build/downloads`, or specify `--archives` with the directory containing both files. A changed checksum halts the build. The toolchain is extracted into a temporary directory. Select an existing, writable ASCII directory with `--work-dir` if necessary.

The output is `build/plugins/styles/codexsidebar.dll`. Qt embeds the same Xiao Xiju artwork used by both READMEs, `native/toolbar-default.png`. To change the default, replace that square PNG and rebuild. Right-clicking the toolbar icon changes only the local preference. The SDK and compiler stay outside the release.

## Installation / 安装

Click the green mandarin to open the sidebar. To inspect the local license and third-party notices, open [Aa → 开源许可与源码](images/00-license.png).

Double-click `Install.cmd`, select the portable executable and confirm. Use a separate editor copy for this release. Close it before installation, checking or removal. The install directory should stay writable and in place. The commands below are equivalent manual entry points. The check inspects the editor, local profile, runtime architecture, Qt version, installation ownership and required package files. It does not test Codex login or a working LaTeX toolchain.

```powershell
$target = Read-Host "Full path to the portable TeXstudio directory"
python -B -X utf8 install.py --texstudio-dir "$target" --check
python -B -X utf8 install.py --texstudio-dir "$target"
```

If the Tk file picker is unavailable, run the commands above with the chosen Python interpreter. To add optional figure support in that interpreter, review the [third-party terms](../THIRD_PARTY_NOTICES.md) and run `python -m pip install PyMuPDF Pillow`. Put a trusted `node.exe` on PATH for formula display. A specific local executable can be set with `codexExecutable` or `mathNode` in the generated `codex-sidebar.json` while the editor is closed. Do not share that file.

For removal, exit TeXstudio and use `Uninstall.cmd` in the same folder, or run the following command.

```powershell
python -B -X utf8 install.py --texstudio-dir "$target" --uninstall
```

请在独立的便携版上验证。安装、预检、卸载前均先正常退出目标编辑器。`--check` 不会安装插件。图形安装器需要 Tcl/Tk，没有 Tk 时可用命令行。不要移动使用中的解压目录。若更换安装目录，先在原目录卸载，保留原备份和设置，不要将旧目录覆盖到新版本。

## Tests and packaging / 测试与打包

Run these from the **source** tree after building. The native test needs a trusted portable editor, `xelatex` and `pdftotext` on PATH, plus a new output directory outside the source, package and editor. Use the same dependencies as above for full coverage. No online chat is needed.

```powershell
python -B -X utf8 -m unittest discover -s tests -p "test_*.py"
node tests/test_edit_rebase_bridge.cjs
$testDir = Read-Host "New empty output path outside the project (must not exist yet)"
python -B -X utf8 tests/public_native.py --portable "$target" --output "$testDir"
python -B -X utf8 tools/package_release.py
```

The native test reuses its registered script for simulated author edits. Starting a separate unnamed macro on every iteration can inflate process memory in the host. The final session checks a 43-turn conversation across two server pages, reads the saved draft during continuous typing and confirms that reloading releases the expanded view.

原生验收复用同一个已注册脚本模拟作者手改，避免反复启动匿名宏干扰内存测量。最后一个测试会检查跨页的 43 轮历史、持续输入期间的草稿保存和重新载入时的显示范围。

Use `--package` with an extracted runtime root on the native test to check the final download. The test uses a separate Windows desktop, its own settings, synthetic conversations and a real compile. Keep its output private. `dist/` contains the Windows and source ZIPs and checksums. The packager uses a file allowlist and excludes local build history, settings and test runs. Review the archive contents and the [source and distribution notes](PROVENANCE.md) before distribution.
