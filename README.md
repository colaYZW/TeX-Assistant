<h1 align="center">
  <img src="native/toolbar-default.png" width="48" height="48" align="absmiddle" alt="Xiao Xiju, a green mandarin holding a pencil"> TeX Assistant
</h1>

<p align="center">Edit different sections of your paper in parallel with Codex inside TeXstudio. Rebuild the PDF on save.</p>

<p align="center">
  <a href="https://github.com/colaYZW/TeX-Assistant/releases/download/v1.0.0/TeX-Assistant-v1.0.0-windows-x64.zip"><img src="docs/images/download-en.svg" height="32" alt="Download for Windows x64"></a>
  <a href="https://github.com/colaYZW/TeX-Assistant/releases/tag/v1.0.0"><img src="docs/images/version.svg" height="32" alt="Version v1.0.0"></a>
</p>

<p align="center"><a href="README.zh-CN.md">简体中文</a> · <a href="docs/images/09-running.png">Parallel chats</a> · <a href="docs/images/05-editor.png">Full screenshot</a> · <a href="docs/BUILD.md">Build from source</a></p>

<p align="center"><a href="https://github.com/colaYZW/TeX-Assistant/issues/new?template=02-bug-en.yml">Report a bug</a> · <a href="https://github.com/colaYZW/TeX-Assistant/issues/new?template=04-feature-en.yml">Suggest a feature</a></p>

![Separate chat tabs edit different sentences in TeXstudio. The editor saves the paper, rebuilds the PDF and shows a diff.](docs/images/walkthrough-en.gif)

<sub>The tour pairs a fictional paper with real sidebar captures and scripted replies. Open the <a href="docs/demo.html#en">offline walkthrough</a> in your browser after extraction to step through it.</sub>

## Download and install

**[Windows package](https://github.com/colaYZW/TeX-Assistant/releases/download/v1.0.0/TeX-Assistant-v1.0.0-windows-x64.zip)** · [Source ZIP](https://github.com/colaYZW/TeX-Assistant/releases/download/v1.0.0/TeX-Assistant-v1.0.0-source.zip) · [SHA-256](https://github.com/colaYZW/TeX-Assistant/releases/download/v1.0.0/SHA256SUMS.txt)

Use **portable TeXstudio for Windows x64** (MinGW, Qt 6.11.2 or 6.12.0). Install Python 3.11+ with Tcl/Tk and sign in to Codex locally.

1. **Prepare the editor.** Launch portable TeXstudio once and exit.
2. **Install the plugin.** Extract the entire ZIP to a permanent folder. Double-click `Install.cmd` and select `texstudio.exe`. Keep the folder in place.
3. **Open the sidebar.** Restart TeXstudio, open a `.tex` file and click the green mandarin on the top toolbar to start chatting.

## Start writing

The interface is primarily in Simplified Chinese. You can use English prompts and manuscripts.

- **Ask or edit.** Ask about the paper or name the passage you want to change. No selection is required. Direct edits can be saved immediately. Ask for a preview if you want to review the wording first.
- **Work in parallel.** Click **+** to start or resume a chat. Open as many tabs as you need, each with its own autosaved draft. By default, **3 tasks** can run at once. You can cancel a waiting task and recover its draft.
- **Switch or close tabs.** Use **…** to find hidden tabs. Closing a tab keeps the task running. Right-click a tab to reopen the last one you closed. Click **■** to stop a reply.
- **Check and undo.** Click **加载更早的消息** for older turns. Choose **查看差异** (view diff) or **撤销本轮** (undo this reply). If you see **已应用，待保存**, press Ctrl+S.

Try a copy of the [sample paper](samples/demo.tex) first. Check [what gets sent](docs/SAFETY.md) before sharing your manuscript or attachments.

**To uninstall**, exit TeXstudio and run `Uninstall.cmd` from the original folder. Local drafts, settings and backups are kept.

[Changelog](CHANGELOG.md) · [Setup help](docs/BUILD.md) · [Test results](docs/VALIDATION.md) · [AGPL-3.0-only](LICENSE) · [Copyright and source](NOTICE) · [Third-party notices](THIRD_PARTY_NOTICES.md)

<sub>TeX Assistant is an independent community project with no official affiliation with TeXstudio, OpenAI or Zotero.</sub>
