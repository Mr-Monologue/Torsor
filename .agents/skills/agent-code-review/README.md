# Agent Code Review · 0.1.0 Draft / Preview

自然语言请求示例：

- **REVIEW**　“请独立审查当前分支相对 develop 的功能变更。A1 要求保持通道号，对照直接调用者和原始测试输出给出可复核的 Finding。列出本地未提交内容是否纳入。”
- **RE_REVIEW**　“沿用 R-03 和已有根因，从上次已审提交到这次修复只复核通道传递。保留两轮记录，仍未解决就交统筹者。”
- **EXPLAIN**　“选一笔采样从中断回调讲到消费任务，标出缓冲区所有者何时转移、单位在哪一步换算，以及哪段时序还缺板级证据。”

## Reviewer 如何固定范围

以下为 Agent 的只读 Git 入口。先从实际工作树运行 `git --no-optional-locks status --short --untracked-files=all`，用 `git rev-parse --verify` 将引用解析为提交。命令中的 BASE、HEAD_SHA、PARENT、TIP 和 MERGE_BASE 代表已核实的对象。对同一比较先看 `--name-status`（含删除及重命名），再读完整补丁。对 Diff 加 `--no-ext-diff --no-textconv`，避免运行外部差异驱动。按契约核对新增路径和直接依赖，记录未覆盖的二进制、子模块或不可读内容。

| 用户要审什么 | Base → Head 及实际取数 |
| --- | --- |
| 未提交工作树 | 分层读取 HEAD → index 的 `git diff --cached HEAD --` 和 index → worktree 的 `git diff --`，包括两层互相抵消的改动。另用 `git ls-files --others --exclude-standard` 列出未跟踪路径，直接读取授权范围内的新文件。记录检查时点及内容标识；交付前重核是否漂移。 |
| 仅暂存区 | `git diff --cached HEAD --`；从 `git show :path` 读取暂存内容及行号，声明排除工作树和未跟踪层。无初始提交用 `git diff --cached --` 对空树。 |
| 指定提交 | 普通提交按其父提交 PARENT → TIP 比较。根提交用 `git diff-tree --root -r -p TIP --`；合并提交先明确要比较的父提交，记录父 SHA。 |
| 两个修订 | `git diff BASE HEAD_SHA --` 比较两端树；候选行号从 `git show HEAD_SHA:path` 定位，删除行从 Base 定位。 |
| Feature 或 PR | 核对目标分支与实际候选 SHA，用 `git merge-base --all BASE TIP` 列出所有最佳共同祖先。只有得到一个祖先才读 `git diff MERGE_BASE TIP --`；零个或多个时报告候选并请统筹者明确比较端点。记录目标 tip、选定祖先及候选 tip。PR 测试合并提交需单列。引用不可用或范围含他人变更时先明确范围。 |

按授权路径筛选时先核对整份变更清单。若要重复读取活动工作树，核对路径、内容和修订在两次读取间是否改变。无提交的工作区以空树为起点，分别检查暂存、未暂存及新文件。

## 安装与项目接入

可告诉 Agent：“请只在当前项目安装指定版本的 agent-code-review，先核对可见安装、来源及本地修改；用可信制品和 SHA-256 验证完整性，预览后按授权安装，保留已有规则。”本版可使用本地候选包；使用云端制品时先确认固定 Release 真的提供对应资产。Codex、Cursor 在同一工作树优先共享 `.agents/skills/agent-code-review/`。确认文件完整后，原生发现、调用和实际能力分别记录会话证据。

项目已有审查说明时按需合并[可选 REVIEW.md](assets/REVIEW.md)，可在项目 AGENTS.md 中加入一句：“审查、复核或解释代码变更时，调用 agent-code-review，先固定契约和 Git 范围，按当前角色交回报告。”执行者只在授权后编辑项目文件。Git 写操作按 git-governance 核权，手写 C/H 的质量工具优先复用 embedded-c-module。独立包包含规则和模板，人工按[入口](SKILL.md)执行只需项目材料与 Git。
