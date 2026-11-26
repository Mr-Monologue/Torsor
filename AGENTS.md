# Torsor 工程入口

- 开始工作前检查仓库现状、已有规范和本次任务范围，保留已有改动。
- 涉及 Git 分支、暂存、提交、推送、PR、合并、Tag 或发布时，先阅读 [Git Governance Skill](.agents/skills/git-governance/SKILL.md) 和其[完整规范](.agents/skills/git-governance/references/GIT_GOVERNANCE.md)。该规范是 Git 治理规则源；各操作按实际授权执行。
- Codex 负责工程管理、工程文件实现、集成、版本管理和验收；手写固件代码在 Cursor 中完成。用户负责 CubeMX 的 MCU 选择、外设配置和代码生成。
- CubeMX Project Location 为 `G:\Torsor\firmware\cubemx`，Project Name 为 `Torsor_Board`，项目预期位于 `firmware/cubemx/Torsor_Board/`。生成区由 CubeMX 管理；手写板级适配、自研 FOC 内核和应用代码分别放在 `firmware/board/`、`firmware/foc/` 和 `firmware/app/`，避免重生成覆盖。生成后检查实际路径与 .ioc，再配置工程文件、Cursor 工作区和构建入口。
- 构建、测试与验收结果必须报告实际执行情况；未运行不得写为通过。
