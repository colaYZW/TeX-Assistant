# 数据、写入权限与恢复 / Data, permissions and recovery

## 使用前先读

把公开版解压到**独立、可写、可信的本地目录**，与论文、TeXstudio、云盘和版本库分开。先在示例副本上验证。正式项目请另行备份，保留能独立恢复的版本。

## 提问和改稿

打开侧栏后即可提问。明确要求修改时，插件会核对文稿、原文位置和本轮回复，核对通过后可以直接写入和保存。若想先看建议，请在同一条消息中注明“先预览，等我确认再改”。对用户意图的判断部分依赖模型。如不希望当前文稿参与处理，可移除全文附件，只粘贴需要讨论的文字。

## 哪些内容可能发送给模型？

即使只选中一段，全文附件仍可能包含未保存的内容。发送前请核对附件，自行移除不宜分享的信息。

1. 侧栏直发时使用文件名，图片使用内存中的 PNG 数据。文稿完整路径仍由本地编辑器及后端用于识别文件、查找项目和防止错写。侧栏不改写正文、提问、图片像素或既有对话中本来就存在的路径和身份信息。
2. 本机 Codex 服务可能自动提供可用技能的本地目录，即使没有点名技能。使用技能时还可能附带技能说明及关联的文本参考资料。项目图件操作可能附带候选文件名，修改指定文本文件时可能附带原文。
3. 桌面端的队列接续可能需要读取临时快照。快照在用户主目录下时优先使用相对地址，其他位置可能仍需提供缓存文件的绝对路径。

| 环节 | 数据与权限 |
| --- | --- |
| 安装与卸载 | 安装器在目标便携目录管理 `styles/codexsidebar.dll`、`codex-sidebar.json`、`config/texstudio.ini` 中的样式及一条托管宏。在解压目录 `state/` 保存安装记录、配置和备份。卸载会恢复受管样式，移除本插件的 DLL、配置和宏，必要时顺移其后的用户宏编号。 |
| 编辑器 | Qt 样式插件随 TeXstudio 载入，可访问编辑器内容及光标。全文、选区、图片和项目上下文可随提问发送。全文附件可能包含尚未保存的正文。先核对附件和机构的数据使用要求。 |
| Codex | 后端使用本机 Codex 的登录与对话服务。请求可发送到配置的模型服务。直接请求指定只读文件沙盒和禁用网络访问的工具策略，但与模型服务通信仍需连接。桌面端接力取决于对方会话权限。项目路径检查不约束外部工具、用户的 Skill 或桌面端。 |
| 本机索引和对话 | 项目筛选会读取本机 Codex 项目设置和 SQLite 索引，旧对话可读取对应会话文件末尾的用量数据。接力时可使用本地命名管道、队列和文稿快照。静默尽量避免新增提醒。漏标时只在确认本轮来源、最新完成状态、未读位置和版本后尝试清除，蓝点仍可能短暂出现。 |
| 文稿修改 | 选区只辅助定位。各对话的改稿依次合并到最新稿，目标不唯一或存在实际冲突时暂停该轮。默认最多同时运行三个任务。关闭标签后，运行中和等待中的任务仍可修改、保存和编译文稿。要终止，请点停止或取消等待。 |
| 项目文件 | 已保存主文稿所在目录为项目边界。允许的目标来自这轮指令，已存在的文件需明确更新。正文走编辑器，其他已打开文稿和主稿 PDF 受保护。拒绝绝对目标、上级路径、目录联接、硬链接、隐藏目录等。每轮最多 16 个输出，单文件上限 32 MiB，总计 64 MiB。 |
| 编译 | 保存后可触发 TeXstudio 配置的编译命令，子文件可编译主稿。编译器及宏拥有当前用户的权限，可能产生辅助文件、覆盖 PDF 或调用外部程序。不要对不可信文稿启用 shell escape。用“先别编译”跳过本轮构建。 |
| 本地留存 | `state/ui/` 可包含文稿路径、对话绑定、草稿、粘贴图片、临时快照、应用回执和项目撤销副本。`state/backups/` 可含完整配置和用户宏。卸载不会清除这些材料或 Codex 历史。请勿分享使用后的目录。 |

图件可生成 PDF、PNG。文本类输出允许 TeX、Bib、部分数据文件和绘图脚本等。完整列表见 `backend/project_store.py` 的 `WRITE_EXTENSIONS`。插件的项目写入逻辑不会直接执行生成的脚本，但 TeX 源码、样式、图像和构建配置仍可能影响后续编译。请仅处理可信项目。

每个对话标签的草稿都保存在本机。停笔约 750 毫秒后保存，持续打字时约每 1.5 秒保存一次。切换标签和正常退出也会保存。异常退出仍可能丢失最后一次保存后的输入，系统忙碌或磁盘写入失败时，间隔可能变长。草稿恢复不会自动重发消息。

## 故障处理

- 送达不明确时先查原对话，避免重复执行。修改冲突先看差异，确认后再基于最新稿重试。
- 文件被占用时关闭占用程序，核对当前内容和备份后使用回执中的恢复操作。撤销一轮正文和关联文件请优先使用“撤销本轮”。编译产物、外部程序副作用和他人后续修改不保证随之回退。
- 无法启动时先退出编辑器，保留两处目录和 `state/`，运行原目录的卸载器。如果托管文件已被其他软件改变，先比较备份与现状，避免手动覆盖新数据。请勿在问题报告中附原稿、会话日志、配置或账号文件。
- 要移除本地数据，请在卸载成功后先确认不再需要草稿、备份和撤销记录，再自行归档或删除这份独立解压目录。Codex 历史由 Codex 管理。

## English summary

**Use a trusted project and a separate, private extraction folder. Keep an independent backup.** A Qt style plugin loads in the editor process. The installer manages its style entry, DLL, JSON configuration and one macro. It keeps backups and a local manifest. Removal may reindex later macros while preserving their contents.

Open the sidebar and ask a question or request an edit. The editor checks the current document, target and reply before applying changes. A direct edit may save the file immediately. Ask for a preview before editing if you want to check the wording first. Interpretation depends in part on the model.

A selection can include the full unsaved document. Detach the manuscript and paste a redacted excerpt to limit what you share. Your configured Codex service may process this material remotely. Direct turns request read-only file tools with tool network access disabled. The local file checks cannot confine independent programs, the desktop client or TeX commands.

Direct document metadata uses the file name and images are sent as PNG data. Absolute paths are still used locally for projects and file identity. Codex can add local Skill directories even when no Skill was named. Skill text and references, project asset names, selected file contents, past conversations, attachments and paths within the text can reach the model. A desktop queue may need a path to a temporary snapshot. Paths below the home directory are expressed relative to it when possible. Elsewhere the cache path can be absolute.

Project filtering reads Codex settings and its local index. Restoring token usage may inspect the tail of the corresponding session file. Handoff can use local IPC, queues and temporary snapshots. A quiet completion can fall back to a revision-checked acknowledgement of the latest matching turn. Notifications may still appear briefly.

For explicit file requests the project writer checks the saved main file’s directory, allowed file types, expected contents and competing edits. Up to 16 files may be proposed, at most 32 MiB each and 64 MiB total. The writer rejects traversal, redirected paths and linked files. It can save scripts but does not execute them. Editing TeX or styles can affect what the compiler executes. Check your build commands and avoid shell escape with untrusted files.

Closing a tab keeps pending and running tasks active. They can still edit, save and compile the paper. Stop a running reply or cancel a waiting task to prevent this. Edits apply one at a time against the latest draft.

Inspect the per-reply receipt. If delivery is uncertain, check the original conversation first. Resolve a locked file before retrying recovery. Per-turn undo can restore tracked project files only when checks succeed. Native undo only covers editor text. Build outputs and arbitrary external side effects are outside this transaction.

Each tab saves its draft locally after about 750 ms of inactivity and about every 1.5 seconds during continued input. Changing tabs and exiting normally also save drafts. Crashes can lose changes since the last successful save. Delays or disk errors can extend this interval. Restoring a draft does not resend it.

The local `state/` directory can contain private settings, paths, drafts, images, manuscript fragments, macros, change receipts and rollback copies. Preserve it during recovery. Uninstalling leaves this data and your Codex history intact. Only archive or remove local data after you are sure it is no longer needed. Never share a used folder, private data or raw logs.
