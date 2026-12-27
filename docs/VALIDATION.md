# Release checks / 版本验收

**TeX Assistant 1.0.0** · Windows x64

We verified v1.0.0 offline. Both hosts ran on the same Windows machine in separate portable profiles and non-input desktops. An isolated backend supplied the sample replies to the editor. No private manuscript or existing account was used.

| Target | Verified outcome |
| --- | --- |
| Default icon | Both hosts displayed Xiao Xiju on the toolbar. The Qt plugin embeds the same PNG used in both READMEs and the offline walkthrough. |
| [TeXstudio 4.9.8, Qt 6.11.2](checks/qt611.json) | 81 checks passed across editing, questions, parallel submissions, draft isolation, paging and restart. The test also verified installation, PDF contents and removal. |
| [TeXstudio 4.9.10, Qt 6.12.0](checks/qt612.json) | The same suite passed with the identical release DLL. |
| [Installation safeguards](checks/installer.json) | The two MinGW x64 runtime sets passed dry run, backup, installation, idempotent reinstallation, uninstall, wrong-owner refusal and preservation checks. The double-click scripts were tested with simulated file selection and confirmation. |
| Python | 205 tests passed including guarded file writes, rollback, Windows junction rejection, edits, history, confirmation routing and installer checks. |
| Editor bridge and formulas | 350 randomized text comparisons, seven bridge cases and six cursor cases passed. The offline worker rendered a fraction with a sum, aligned equations and inline math as SVG. |
| Opening and questions | One click opened the chat. We opened the [license viewer](images/00-license.png) separately. Ordinary questions with and without the attachment produced replies without changing the editor, file, log or PDF. Detaching the paper removed its context and edit binding. |
| [Parallel service test](checks/parallel.json) | Three independent conversations started before the first answer returned. C, A and B finished in that order, with one question and one answer each. A separate group tested correcting one reply and stopping another without affecting the third. |
| [Local Codex service](checks/codex.json) | A real desktop App Server used local fixed answers. A question and a follow-up edit request stayed in the same conversation. The first answer had no edit plan. The second returned a plan for that turn. The test found no document folder or image cache path in model input. |
| [Skill control](checks/no-mention.json) | The service included a local Skill directory even without an explicit mention. The unrequested Skill text and its linked references were absent. File path exposure is reduced, with these exceptions. |
| Walkthrough | Both text languages were exercised in a local Chromium browser at 320, 520 and 1280 pixels, including navigation, undo preview and the full editor view. |

### Drafts and history / 草稿与历史

The sixth session opens 43 turns from two server pages. At first, the sidebar renders 12 complete turns. Loading older messages restores all 43 in order, including an earlier compressed reply and its progress notes. Reloading returns the view to 12 turns. The test reads a draft from disk while characters are still being added. A separate two-session test checks a previously saved receipt of 50,959 bytes. The new host can compile after a manual save even while the reply is off screen. Opening the old reply restores the diff, navigation and selective undo.

### Parallel edits / 多对话并行改稿

We opened five tabs and checked the [narrow layout](images/08-narrow.png). With [three requests in progress](images/09-running.png), a [fourth request](images/10-waiting.png) stayed local. Cancelling it preserved both its text and the author's next draft. On resubmission it started in the background when the first slot opened.

B saved first. The author then edited a different passage. A finished after its tab had closed. C [conflicted with B](images/12-conflict.png) and stopped without changing the document. D [saved and built](images/13-saved.png). Undoing D kept A, B and the author's edit. A delayed conversation ID was bound to the right tab, including its draft, after the author switched away. Restart restored the open tabs without sending another request.

The sample was first compiled to seed cross-references. During two simultaneous edits a third sentence was changed manually. The editor applied both requested changes, saved the merged text and ran XeLaTeX. The extracted PDF text contained all three changes, Table 1 and Equation (1). Independent undo preserved the other chat’s work and the author’s change. The final sample matched its starting contents. Uninstall restored the style and retained the existing macro and local state.

### Repeated edits and recovery

The same four test threads ran 55 rounds in one portable TeXstudio 4.9.10 process. Each round used a real compiler and a synthetic service returning the entire conversation. All 165 non-conflicting edits were saved. All 55 intentional conflicts were blocked. The test checked the author's concurrent changes, selective undo and text extracted from each of 55 PDFs.

In this test, the editor's private committed memory grew by 52.3 MiB from the first completed round to the last. The earlier build grew by 100.0 MiB under the same workload. Idle time on an empty tab released less than 1 MiB in the retest. The measurements are specific to these runs and do not rule out continued growth. The editor figures exclude worker and compiler processes.

The recovery tests covered 20 scenarios on TeXstudio 4.9.8. Forced termination during typing can still lose the last unsaved portion. For example, one test recovered 126 of 128 characters after rapid termination following about 27 seconds of typing. A faster typing test lost the last 15 characters. Draft saving depends on the UI event loop and writable storage.

**Limits.** No live account, online model generations or desktop pop-ups were tested. The real-service check and the native editor test are separate. No paid online prompt was sent. A background reply without a quiet marker can still cause a transient notification. The native workflow used a real compiler and a synthetic response provider. The file picker was not manually tested. The host checks allow only the stated Windows builds of Qt, not macOS or Linux.

## 中文摘要

两套 TeXstudio 的工具栏均已显示小西橘。插件内嵌的 PNG 与中英文首页、离线演示使用的原图一致。右键图标可恢复默认样式。

两个版本各通过 81 项检查，涵盖 21 项编辑器操作、7 项问答、35 项并行与标签操作、7 项新对话、2 项重启恢复和 9 项历史与草稿检查。另有 205 项 Python 测试通过。

另用 43 轮对话核对两页历史的顺序和完整性。打开时显示最近 12 轮，按需加载后共 86 条消息，刷新后仍能保留输入。另验了两份旧版大回执，未展开旧消息时手动保存也能触发自动编译，展开后可查看差异、定位和单独撤销。

五个标签同时打开，前三个任务并行，第四个等待。取消等待能取回原请求并保留新草稿。再次提交后，第二个任务先保存，第四个任务随即在后台启动。作者手改了另一段，已关闭标签的第一个任务仍然完成改稿。第三个任务改到了相同位置，只有这项被拦下。第四个任务自动保存并编译，撤销它时，前两项和手工修改都还在。卸载后核对了原有宏和样式。

另用四个标签连续改稿 55 轮，165 项修改保存成功，55 次同位置冲突均拦截，逐轮核对了手改、撤销和编译后的 PDF。从第 1 轮结束到第 55 轮结束，编辑器私有提交量增加 52.3 MiB，上一次相同测试增加了 100.0 MiB。切到空白标签也没有立即释放全部内存。这组数据不能证明不存在内存泄漏。

异常恢复另测 20 组。连续输入约 27 秒后强退，重启恢复了 128 字中的 126 字。更快输入的测试中曾丢失最后 15 字。自动保存降低了风险，仍建议在关闭应用时使用正常退出。

编辑器测试采用真实 TeXstudio 和 XeLaTeX，回复由本机脚本提供。另用真实 Codex App Server 和本机模拟应答核对同一对话内的问答、改稿请求、历史和静默标记。没有使用真实账号或私人文稿。测试结果不能保证在线模型对所有指令的理解。操作方法见[构建与复验](BUILD.md)。
