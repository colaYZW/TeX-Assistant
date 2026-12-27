# TeX Assistant v1.0.0

Edit LaTeX in TeXstudio with Codex. Ask about your paper, work on different sections in parallel and review or undo each change. TeXstudio can rebuild the PDF automatically after saving.

在 TeXstudio 侧栏中使用 Codex 阅读和修改论文。最多同时运行三个任务，可逐条查看差异、定位和撤销，保存后自动编译 PDF。

## Downloads / 下载

- **[Windows x64](https://github.com/colaYZW/TeX-Assistant/releases/download/v1.0.0/TeX-Assistant-v1.0.0-windows-x64.zip)** · TeX-Assistant-v1.0.0-windows-x64.zip
- [Corresponding source / 对应源码](https://github.com/colaYZW/TeX-Assistant/releases/download/v1.0.0/TeX-Assistant-v1.0.0-source.zip)
- [SHA-256 checksums / 校验值](https://github.com/colaYZW/TeX-Assistant/releases/download/v1.0.0/SHA256SUMS.txt)

## Installation / 安装

Use portable TeXstudio for Windows x64 (MinGW, Qt 6.11.2 or 6.12.0), Python 3.11+ with Tcl/Tk and a local Codex login. The sidebar interface is primarily in Simplified Chinese. Exit TeXstudio, extract the Windows package to a permanent folder, run **Install.cmd** and select **texstudio.exe**. Keep the extracted folder in place.

请使用 Windows x64 便携版 TeXstudio（MinGW，Qt 6.11.2 或 6.12.0），安装含 Tcl/Tk 的 Python 3.11 或更高版本，并在本机登录 Codex。先启动一次 TeXstudio，再正常退出。将 Windows 安装包完整解压到固定目录，双击 **Install.cmd**，选择 **texstudio.exe**。请保留解压目录。

## Before editing / 使用前

The package is unsigned. Direct edits can save files and run your configured compiler. Try a copy of the sample first. Forced exits can lose the most recent typing. Memory usage can grow during long editing sessions.

安装包未签名。直接改稿可写入文件并运行已配置的编译器，建议先用样稿副本试用。强制退出时可能丢失最后一次保存后的输入，连续改稿时内存占用仍可能增长。

[English guide](../README.md) · [中文说明](../README.zh-CN.md) · [Tests / 验收](VALIDATION.md) · [Privacy and recovery / 数据与恢复](SAFETY.md) · [AGPL-3.0-only](../LICENSE) · [NOTICE](../NOTICE)
