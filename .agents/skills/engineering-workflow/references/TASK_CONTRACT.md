# 任务契约与状态协议

## 开工前冻结完成边界

契约由 Orchestrator 起草，由有权决定目标的 Owner 或其授权人确认。写明稳定任务 ID、契约版本、模块和阶段、目标、范围内外、强制约束、可观察的验收条件、实际验证方法与环境、角色、修复与复审预算、完成与停止条件、授权动作。每个验收条件分配 ID，关联执行方法、判定依据和证据位置。硬件前提、独立审查、Git 授权按实际任务分别明确。

普通短任务可在一个 Markdown 条目中合并这些字段，直接附上测试记录、问题与轮次。跨模块或跨会话时使用 JSON 契约与状态快照。两种形式遵循相同退出条件。项目正式规范和强制安全条件优先；发现遗漏时先停止受影响工作，记录旧版、新要求、原因、影响、授权人及授权依据，批准后升版。Reviewer 只能提议修订。预算按[收敛协议](CONVERGENCE_PROTOCOL.md)继承。

## 状态与转换

### Git 交付约定

**任务分支准入。** START、RESUME 和任务切换时先做只读检查。契约写明任务 ID、唯一任务分支、经批准的集成分支和派生基线 SHA。用 `git rev-parse --show-toplevel`、`git branch --show-current`、`git status --short --branch --untracked-files=all` 核对实际位置和未交付文件。按记录的基线运行 `git log --oneline BASE..HEAD` 与 `git diff --name-status BASE HEAD`，核对每项均属本任务。新任务通常从选定的 develop 提交开始。若当前为上一任务的 Feature、已承载其他里程碑，或上次任务仍待集成，停止在该分支追加开发。报告原任务交付状态，提出从集成基线另开短期分支的方案；由 Owner 授权建分支或记录有边界的例外。恢复同一任务时允许沿用原分支。

**集成交付。** 契约分别写明本次停止在本地提交、指定 Feature 交付、集成到 develop 或晋升固定 release 的哪一步。里程碑及关闭时核对已验收候选、约定目标 ref 与集成证据。有远端要求时先查实际远端 ref。普通合并用 `git merge-base --is-ancestor CANDIDATE TARGET` 核实；Squash 合并需定位具体集成提交，以其父提交、实际差异和任务范围核对内容，并验证该集成提交已在目标上。仅完成 Feature Push 时如实保留“集成交付待办”。目标、内容或授权缺失时，记录责任人及下一动作，等待对应授权。既有状态验证器可核对 Feature 交付记录；目标集成由 Orchestrator 以上述 Git 证据另行核实。

开工时区分无版本交付的实验、仅本地提交、指定远端 Feature 交付。短契约可用一行写清分支、远端、任务路径、交付节点、执行/验证角色、逐项授权及证据。Owner 可一次授予本任务的 stage、commit、push 中的指定动作；有效范围内直接派工。缺少 Push 授权时保留本地提交，等待 Owner 决定。Merge、main 晋升、Tag、Release 和历史改写仍各自单独授权。

结构化契约使用可选的 `git_delivery`。旧契约缺少此字段或值为 null 时沿用原有退出条件。有版本要求时按下例填写，`paths` 列出本次应交付的仓库相对文件（含新增、删除和重命名前后路径）。在原有 authorization.allowed / prohibited 中用精确动作名 stage、commit、push 登记 Owner 的授权和禁令，reference 定位原始授权。禁令优先。执行者负责将人类授权与项目限制准确映射到动作名，有歧义先暂停。缺少 Push 授权的远端交付要求也可记录。

```json
{
  "authorization":{"reference":"Owner 对本任务的授权记录","allowed":["stage","commit","push"],"prohibited":[]},
  "git_delivery":{"mode":"remote","branch":"feature/count","remote":"origin","paths":["src/count.c"],"executor":"implementer","verifier":"reviewer"}
}
```

本地提交使用 `mode: local`、`remote: null`。在开工、实现者交回功能、里程碑、结束或切换、恢复会话时均核对指定工作树。用 `git status --short --untracked-files=all`、工作树 Diff、整个暂存区 Diff、基线到候选的路径和提交记录区分任务内外成果。ahead/behind 仅描述提交。保留其他任务文件及日志，已有无关暂存项时暂停提交并协调索引。按可验证里程碑提交。

在 ACCEPTED 前，状态中的 `git_delivery` 记录实查结果。示例结构如下，SHA 占位符须换为完整真实值。逐项 `verification[].revision` 与 `candidate` 均指向交付提交；如测试先于提交，验证被测内容与该提交一致或在该版本复测。核对基线到提交的实际文件以及剩余任务内改动。对约定的远端和分支查询实时 ref（如 `git ls-remote --heads`），必要时取得对应对象，以相等或 `git merge-base --is-ancestor` 的成功结果证明包含关系。记录所查 tip、包含的提交和查询证据。若远端已经包含该版本，保存实查结果即可。如确有 Push，须登记执行角色及授权。

```json
{
  "branch": "feature/count", "commit": "<提交 SHA>",
  "committed_paths": ["src/count.c"], "pending_paths": [],
  "scope_evidence": "基线到提交的路径及工作树、索引检查记录",
  "actions": [
    {"operation":"stage","role":"implementer","actor":"实现者姓名","evidence":"暂存清单"},
    {"operation":"commit","role":"implementer","actor":"实现者姓名","revision":"<提交 SHA>","evidence":"提交记录"},
    {"operation":"push","role":"implementer","actor":"实现者姓名","remote":"origin","branch":"feature/count","evidence":"指定 Feature 推送回执"}
  ],
  "verified_by": {"role":"reviewer","actor":"审查者姓名","evidence":"核查记录"},
  "remote": {"name":"origin","branch":"feature/count","tip":"<远端 SHA>","contains":"<提交 SHA>","evidence":"远端 ref 及祖先关系查询记录"}
}
```

功能通过但交付待办时保留功能 PASS 和当前检查点，交付未齐不得转 ACCEPTED。状态验证器仅比对契约和记录；现场查询和证据真实性由执行、验证角色负责。

待办记录先填实际 branch 与已发生的 actions（可为空）；收口时补齐其余证据。actor 取自契约 roles 对应项，actions 汇总该候选各类操作及证据位置。无远端要求的任务省略远端证据。对于无版本交付的实验，仍在交接时说明工作树范围。

结构化远端交付门禁适用于仓库约定的 `feature/*`，特殊分支走相应的独立授权流程。记录完整的 git_baseline 提交 SHA；若提交与基线相同，其差异中不可能包含所声明的源码改动。

一次转换追加一条记录：序号、前后状态、执行者及角色、契约版本、理由及证据引用。初始状态 PLANNED。下表中的“受阻前状态”指已经保存的检查点。未列出的跳转应先提交决策，保留原记录。

| 从 | 到 | 条件与必要证据 |
|---|---|---|
| PLANNED | IMPLEMENTING | 契约已确认；记录 Git 基线、授权范围、实验前提和预算，并按[角色部署协议](ROLE_SKILL_DEPLOYMENT.md)核对本次必需能力 |
| IMPLEMENTING | FUNCTION_VALIDATION | 最小实现或设计产物可验证；标识候选 Diff 或产物版本和执行步骤 |
| FUNCTION_VALIDATION | QUALITY_CHECK | 功能验收项有当前候选的 PASS 证据；S0 可用契约约定的设计试验 |
| QUALITY_CHECK | REVIEWING | 当前阶段强制规范、保护及适用测试均有证据；明确本次审查者与范围 |
| FUNCTION_VALIDATION、QUALITY_CHECK、REVIEWING | REPAIRING | 确认当前阻断、根因簇、候选修法和可用预算；保留发现来源与轮次 |
| REPAIRING | FUNCTION_VALIDATION | 修改已落地，进入同轮验证；范围覆盖原问题及受影响接口，已有且仍适用的证据可引用 |
| REVIEWING | ACCEPTED | Orchestrator 核对全部验收 ID、约束和实际结果，所有 BLOCKING 已关闭，影响验收的决策已解决；按契约取得必要独立 Review，记录结论及停止依据 |
| 任一未完成状态 | BLOCKED | 缺环境、授权、硬件或可用修复预算；记录阻断、未执行项、恢复条件和受阻前状态 |
| 任一未完成状态 | DECISION_REQUIRED | 要求或路线不明确；列出选择、影响、决策责任人和待恢复状态 |
| 验证、质量检查、审查、修复或 BLOCKED | REASSESSMENT_REQUIRED | 两轮未收敛、关键假设已被推翻，或共享预算耗尽且需重审；引用根因簇及轮次证据 |
| REASSESSMENT_REQUIRED | DECISION_REQUIRED 或 BLOCKED | 提交架构复审报告及最小试验；等待路线批准或外部条件 |
| BLOCKED、DECISION_REQUIRED | 受阻前状态或 PLANNED | 提供解除阻断的证据或明确决定。回到 PLANNED 须记录修订授权；若回 S0，显式更新模块阶段。保留原账本 |
| ACCEPTED | REVIEWING | 仅限出现真实新证据或相关代码变化，记录重开的问题、授权范围与受影响验收项；沿用剩余预算，按增量范围复核 |

修复后的 FUNCTION_VALIDATION、QUALITY_CHECK、REVIEWING 均属于原轮次。首次进入 REVIEWING 执行契约内的完整审查；已用完整审查额度后只做增量复审。必要项 FAIL 或 NOT RUN 时禁止进入 ACCEPTED。已满足全部条目且没有阻断时停止。可选建议不启动新一轮开发。

## 中断与恢复

持久记录至少包括任务 ID、契约版本、阶段、Git 基线和候选标识、状态、当前审查范围、验收项结果、证据、问题/根因、轮次、预算上限与余额，以及上次完成的动作和下一步。执行者在修改前记轮次，验证后补充结果；用递增序号与上次快照核对，防止旧会话覆盖新进展。

接手者读取契约、快照与最后事件，核对 Git 状态、候选 Diff、问题簇、轮次消耗和证据位置。若记录冲突、基线漂移或证据不可读取，暂停受影响工作并记录 BLOCKED；查明差异后只复核受影响项。恢复先前未完成的一轮，不能重新初始化 PLANNED、清空已用预算或重新审查全部未变代码。状态只记录证据的索引；真实性由实际执行和独立核查支持。
