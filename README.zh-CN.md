<h1 align="center">
  <img src="native/toolbar-default.png" width="48" height="48" align="absmiddle" alt="小西橘"> TeX Assistant
</h1>

<p align="center">在 TeXstudio 里用 Codex 并行修改论文的不同段落，保存后自动编译。</p>

<p align="center">
  <a href="https://github.com/colaYZW/TeX-Assistant/releases/download/v1.0.0/TeX-Assistant-v1.0.0-windows-x64.zip"><img src="docs/images/download-zh.svg" height="32" alt="下载 Windows x64 版"></a>
  <a href="https://github.com/colaYZW/TeX-Assistant/releases/tag/v1.0.0"><img src="docs/images/version.svg" height="32" alt="版本 v1.0.0"></a>
</p>

<p align="center"><a href="README.md">English</a> · <a href="docs/images/09-running.png">多对话截图</a> · <a href="docs/images/05-editor.png">完整截图</a> · <a href="docs/BUILD.md">从源码构建</a></p>

<p align="center"><a href="https://github.com/colaYZW/TeX-Assistant/issues/new?template=01-bug-zh.yml">报告问题</a> · <a href="https://github.com/colaYZW/TeX-Assistant/issues/new?template=03-feature-zh.yml">功能建议</a></p>

![TeX Assistant 操作演示。用不同标签分别修改两句话，保存后更新 PDF，再查看第一句的差异。](docs/images/walkthrough-zh.gif)

<sub>演示使用虚构论文和模拟回复，右侧为实测截图。解压后可用浏览器打开 <a href="docs/demo.html">离线演示</a>，逐步查看。</sub>

## 下载与安装

**[Windows 安装包](https://github.com/colaYZW/TeX-Assistant/releases/download/v1.0.0/TeX-Assistant-v1.0.0-windows-x64.zip)** · [对应源码](https://github.com/colaYZW/TeX-Assistant/releases/download/v1.0.0/TeX-Assistant-v1.0.0-source.zip) · [SHA-256](https://github.com/colaYZW/TeX-Assistant/releases/download/v1.0.0/SHA256SUMS.txt)

请使用 TeXstudio **Windows x64 便携版**（MinGW，Qt 6.11.2 或 6.12.0），安装 Python 3.11 或更高版本（含 Tcl/Tk），并在本机登录 Codex。

1. **准备编辑器**　启动便携版 TeXstudio 一次，正常退出。
2. **安装插件**　把 ZIP 完整解压到固定目录，双击 `Install.cmd`，选择 `texstudio.exe`。安装后请保留解压目录。
3. **打开侧栏**　重启 TeXstudio，打开 `.tex` 文件，点击顶部工具栏右侧的**小西橘**即可提问。

## 开始使用

- **提问与改稿**　直接提问，或指定要改的段落，无需预选。要求直接修改时，插件可写入并保存。想先看方案，请注明“先预览”。
- **多对话改稿**　点 **＋** 新建或打开已有对话。标签数量不限，草稿分别自动保存。默认同时运行 **3 个任务**，其余依次等待，可取消并取回。
- **切换与关闭**　标签放不下时点 **…** 切换。关闭标签后任务仍在后台运行，右键标签可重新打开。要中断回复，请点 **■**。
- **核对与撤销**　点 **加载更早的消息** 可回看历史。点回复下的 **查看差异** 或 **撤销本轮**。若显示 **已应用，待保存**，按 Ctrl+S 保存。

建议先用[示例论文](samples/demo.tex)的副本试用。发送前请核对[文稿和附件](docs/SAFETY.md)。

**卸载**　退出 TeXstudio，在原解压目录双击 `Uninstall.cmd`。本地草稿、设置和备份会保留。

[更新记录](CHANGELOG.md) · [安装排错](docs/BUILD.md) · [验收记录](docs/VALIDATION.md) · [AGPL-3.0-only](LICENSE) · [版权与源码](NOTICE) · [第三方声明](THIRD_PARTY_NOTICES.md)

<sub>TeX Assistant 是独立社区项目，与 TeXstudio、OpenAI 和 Zotero 均无官方隶属关系。</sub>
