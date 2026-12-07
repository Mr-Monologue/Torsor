## 工程任务协作

第一次打开工程或收到普通工程任务时，先按本工作树已安装的 engineering-workflow 运行只读角色与版本 Preflight，再处理功能。开始、恢复、角色交接、完成和任务切换分别使用对应事件及当前任务的就绪记录。记录必需能力是否可用及下一步；若需执行版本操作，由统筹者核对授权并派给 Implementer。

从项目根的 `.agents/skills/engineering-workflow/SKILL.md` 进入工作流。首次开工、恢复及任务切换时，先执行包内 `references/TASK_CONTRACT.md` 的任务分支准入。里程碑按契约的实际集成目标核查提交。Git 操作读取 `.agents/skills/git-governance/SKILL.md` 和其中引用的完整规范，独立审查或解释变更时读取 `.agents/skills/agent-code-review/SKILL.md`。

接手任务先确认模块、工程阶段、当前角色及授权，调用 engineering-workflow，读取当前任务契约和检查点。以实际功能和强制约束为验收依据。首次完整审查后仅定向修复与增量复审；默认同根因两轮不收敛或任务额度耗尽仍有阻断时，停止局部修补并进入架构复审。达到当前验收条件后停止。Git 操作服从 Git Governance、项目正式规则及用户当次授权。

任务启动、实现者交回功能、里程碑、结束或切换、会话恢复时，主动调用 engineering-workflow 的版本交付检查点。统筹者核对契约范围、工作树与索引、交付版本和指定远端，安排实现者完成已授权的交付；验证角色核对候选和实测证据。必需交付待办时保留功能结果，暂缓整体验收。
