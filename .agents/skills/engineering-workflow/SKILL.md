---
name: engineering-workflow
description: 按工程任务契约启动、分工、审查、定向修复、架构复审和交接。当用户要求推进工程任务、统筹 Agent、恢复已有任务或判断是否可以验收时使用。
metadata:
  version: "0.1.1"
  status: "draft"
---

# 工程工作流

工程打开、START、RESUME、角色交接、COMPLETE 或任务切换时，**先从当前项目根运行本包只读 `scripts/preflight.py`**。读取当前任务的角色就绪记录，按[部署协议](references/ROLE_SKILL_DEPLOYMENT.md)选用对应事件。根据实测结果决定继续、保留冻结、安排 Implementer 执行获准操作或请 Owner 决定；具体参数见 [README](README.md)。将必要的版本准入结果带入当次任务，随后再处理功能。

开工、恢复及切换任务前先执行[任务分支准入](references/TASK_CONTRACT.md)，记录实际分支、任务基线和集成目标；验收时核实该目标上的交付证据。

先确定当前模块、阶段 S0–S4、本人角色和用户授权。根据[阶段标准](references/ENGINEERING_WORKFLOW_STANDARD.md)写下当前必须跑通的功能及必要保护。以下动作用自然语言触发，执行者按需运行本包中的脚本。

1. **START**　按[任务契约](references/TASK_CONTRACT.md)让目标、范围内外、正式约束、验收 ID、验证方法、权限、修复预算和停止点可见。短任务填写[单页契约](assets/task-contract.md)。跨模块或跨会话时复制[契约](assets/task-contract.json)和[状态](assets/task-state.json)，用实际姓名、基线及授权替换示例值。执行[角色就绪检查](references/ROLE_SKILL_DEPLOYMENT.md)，确认当前工作树和会话能取得所需能力，先处理影响本次动作的缺口。
2. **DELEGATE**　Orchestrator 给 Implementer 一段可单独执行的任务说明，带上契约版本、阶段、本轮功能、允许修改的范围、质量底线、实际验收步骤、范围外事项及停止位置。Implementer 先跑通最小链路，再报告候选 Diff、实测输入输出和未执行项。
3. **REVIEW**　Reviewer 从实际基线取得 Diff，独立核对契约、相关接口及验证原件，提出可复现的问题。按[角色协议](references/AGENT_ROLE_PROTOCOL.md)写问题 ID、证据、要求、根因假设、分类依据、状态、轮次及重开条件。Orchestrator 确认 BLOCKING、DEFERRED、SUGGESTION 或 DECISION_REQUIRED。延后问题按根因查重并存入[队列](assets/backlog.md)。验收边界的改变交 Owner 批准。状态工具只做记录一致性检查，语义审查由具备相应能力的 Reviewer 承担。
4. **REPAIR**　给已确认的阻断问题派发定向修复，注明任务和根因簇剩余额度、修前基线和预期验证。落地修改时登记轮次、问题及根因，多个问题同批只记一轮。补实改、验证、增量复审及遗留阻断。已有完整审查后只核对新增 Diff、原问题、直接受影响行为及有证据的回归。
5. **REASSESS**　同根因两轮未收敛、任务预算耗尽仍有阻断，或关键假设已被推翻时，停止局部修改并记录 REASSESSMENT_REQUIRED。按[收敛协议](references/CONVERGENCE_PROTOCOL.md)填写[架构复审报告](assets/architecture-reassessment.md)。对照各轮证据检查算法、接口、状态所有权、并发和外部条件，列出可保留成果、替代路线及最小试验。重大调整等待授权。
6. **COMPLETE / RESUME**　完成前逐项核对当前候选的必需验证、质量底线、独立证据、外部决策及开放阻断。对结构化记录运行验证器，附证据定位、暂缓项及剩余预算，符合契约即停止。恢复时对照契约、相邻检查点、实际工作树、Diff 与证据，继承根因和任务账本。漂移时只重验受影响范围。缺少硬件或授权时记录 BLOCKED 或 DECISION_REQUIRED。

[使用示例、预检输入和 Agent 内部入口](README.md)

**主动版本交付检查点**　在 START、Implementer 功能交接、里程碑达成、结束或任务切换、RESUME 时，主动执行[契约的 Git 交付约定](references/TASK_CONTRACT.md)。识别本次源码的未暂存、暂存、未跟踪和已提交部分；按约定查询实际远端及版本证据。Orchestrator 发现缺口时派给契约指定的执行者，默认 Implementer。写操作逐项核对授权，保留无关文件与日志；版本条件未齐时报告“功能通过，交付待办”并给出下一步。
