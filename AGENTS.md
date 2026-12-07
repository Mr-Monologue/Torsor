# Torsor 工程入口

## Engineering System

- 项目根同时供 Codex 与 Cursor 使用；Skill 安装于 `.agents/skills/`，版本锁为 `.agents/skills.lock.json`。
- 本仓库已纳管 **Engineering System v3.1.0-rc.4**（源提交 `98cccf0aa99f6a0aae1a1f76de595560244f4863`）。更新策略为 **notify**。
- 可信 Bootstrap / Catalog 位于 `.agents/bootstrap/cloud-bootstrap.pyz` 与 `.agents/bootstrap/bootstrap-v1.json`。Owner 独立批准摘要：
  - runner SHA-256：`fbaa15de3434036965e31be3cae78dc67fdf79284d72cfa71eefbad04a9635e5`
  - catalog SHA-256：`6901794375ad26d8538ffd2bc019a70e1508a36193ee87169173272e0131e8d4`
- 工程打开、START、RESUME、交接、COMPLETE 或任务切换时，先从项目根运行 Workflow 事件 Preflight（见下）。缺省就绪记录：`.agents/readiness.json`。
- Preflight 调用须成对传入上述 `--runner-sha256` 与 `--catalog-sha256`；不得用项目内自举输出替换这两项外部批准摘要。

```text
python -I -B .agents/skills/engineering-workflow/scripts/preflight.py .agents/readiness.json --project . --event project --json --runner-sha256 fbaa15de3434036965e31be3cae78dc67fdf79284d72cfa71eefbad04a9635e5 --catalog-sha256 6901794375ad26d8538ffd2bc019a70e1508a36193ee87169173272e0131e8d4
```

### 工程任务协作

第一次打开工程或收到普通工程任务时，先按本工作树已安装的 engineering-workflow 运行只读角色与版本 Preflight，再处理功能。开始、恢复、角色交接、完成和任务切换分别使用对应事件及当前任务的就绪记录。记录必需能力是否可用及下一步；若需执行版本操作，由统筹者核对授权并派给 Implementer。

从项目根的 `.agents/skills/engineering-workflow/SKILL.md` 进入工作流。首次开工、恢复及任务切换时，先执行包内 `references/TASK_CONTRACT.md` 的任务分支准入。里程碑按契约的实际集成目标核查提交。Git 操作读取 `.agents/skills/git-governance/SKILL.md` 和其中引用的完整规范，独立审查或解释变更时读取 `.agents/skills/agent-code-review/SKILL.md`。

接手任务先确认模块、工程阶段、当前角色及授权，调用 engineering-workflow，读取当前任务契约和检查点。以实际功能和强制约束为验收依据。首次完整审查后仅定向修复与增量复审；默认同根因两轮不收敛或任务额度耗尽仍有阻断时，停止局部修补并进入架构复审。达到当前验收条件后停止。Git 操作服从 Git Governance、项目正式规则及用户当次授权。

任务启动、实现者交回功能、里程碑、结束或切换、会话恢复时，主动调用 engineering-workflow 的版本交付检查点。统筹者核对契约范围、工作树与索引、交付版本和指定远端，安排实现者完成已授权的交付；验证角色核对候选和实测证据。必需交付待办时保留功能结果，暂缓整体验收。

### C/H 开发

创建或维护项目手写 C/H 时，先读取项目正式规范及项目内 `.agents/skills/embedded-c-module/SKILL.md`，由该入口定位规范副本和工具。记录项目采用的 C 版本、手写源码目录、生成区和项目覆盖项。随实现维护接口契约，交付时报告格式、文档、编译和测试的实际结果。

## Torsor 项目约定

- 开始工作前检查仓库现状、已有规范和本次任务范围，保留已有改动。
- 开工、恢复和切换任务时按 [Engineering Workflow](.agents/skills/engineering-workflow/SKILL.md) 核对唯一任务分支、基线 SHA 和约定集成目标。Cursor 执行本任务已授权的 Git 写操作，Codex 用 [Agent Code Review](.agents/skills/agent-code-review/SKILL.md) 定向核实候选与目标远端的交付证据。功能通过但约定 Git 交付未齐时，保留待办状态。
- 涉及 Git 分支、暂存、提交、推送、PR、合并、Tag 或发布时，先阅读 [Git Governance Skill](.agents/skills/git-governance/SKILL.md) 和其[完整规范](.agents/skills/git-governance/references/GIT_GOVERNANCE.md)。该规范是 Git 治理规则源；各操作按实际授权执行。
- Codex 对整个功能交付负责，包括工程规划、设计取舍、工程文件、集成、版本依据和独立验收。Cursor 实现手写固件、运行共用验收并构建候选制品。用户负责 CubeMX 的 MCU 选择、外设配置和代码生成。
- 用户负责实板接线、烧录、调试器、复位和功率试验触发。Codex 通过 COM3 完成已授权的查询、采集、保存和分析，并用本地制品、实际下载文件及 Verify 记录关联板上版本。
- 本轮已指定烧录制品时，用户回报“已烧录”即按该制品推进。Codex 自行归档已有下载日志和哈希，仅在有具体证据冲突且会影响验收结论时请用户核对。
- 新占用 MCU 外设或更改时钟、外设模式、NVIC 等静态配置前，Codex 先对照当前 `.ioc` 核实已启用资源，列出用途、占用、冲突与所需字段，由用户决定并在 CubeMX 中生成。Cursor 基于生成结果接入运行时逻辑，Codex 核对中断入口唯一且重新生成后仍能构建。此规则也适用于写在生成区之外的板级代码。
- CubeMX Project Location 为 `G:\Torsor\firmware\cubemx`，Project Name 为 `Torsor_Board`，项目预期位于 `firmware/cubemx/Torsor_Board/`。生成区由 CubeMX 管理；手写板级适配、自研 FOC 内核和应用代码分别放在 `firmware/board/`、`firmware/foc/` 和 `firmware/app/`，避免重生成覆盖。生成后检查实际路径与 .ioc，再配置工程文件、Cursor 工作区和构建入口。
- 构建、测试与验收结果必须报告实际执行情况；未运行不得写为通过。
- 开工前由 Codex 在现有任务卡写清用户要观察到的结果、允许的硬件行为、完成条件，以及依赖该能力的下一项工作。分别定义正常工作目标和保护上限，列出单位、计时起止、来源、精度和验证办法。保留已约定的保护上限。
- 每个功能只有一个共用验收入口。将已经复现的独立用例原样纳入，先在标识清楚的失败基线上运行并留证。Cursor 交付前须亲自运行全套通过，提交源码状态、构建制品哈希和运行记录。Codex 对相同源码、用例及制品的候选独立复验一次。任一已知用例仍失败，工作项保持“开发中”。
- Codex 先定清状态与职责，特别是使能归属、撤销的生效点、截止时钟及关断执行者。对称流程复用同一个受保护动作。Cursor 按此设计集中实现；收回同一工作项统一验收。
- 同一根因再次出现时停止原修法。由 Codex 说明设计冲突、对实板结果的影响和一个推荐取舍。会误通电、关断超限或导致核心结论不可信的发现可凭可信源码路径或主机复现阻断；记录违反的约定、可达条件及受阻步骤。其余改进归入待办。
- 中间日志、失败回放、已确认能力及后续安排统一留在同一工作项。对用户只报告“可上板，下一步需要我做什么”或“有一个需要我决定的取舍”。普通实施由 Codex 统筹；硬件操作、功能取舍和验收标准变化按用户授权执行。
- 每张任务卡同时列出工程验收和个人掌握目标，分别记录结果与证据。工程项注明版本、工况和实测范围。个人项由用户先预测、再验证并独立复述后记录。学习复盘集中在功能版本收口时进行。
- 每个涉及的手写函数注明源码入口、调用时机、输入输出与单位、关键参数来源和失败现象。核心算法安排独立推导或伪代码重写，外设路径对应到 CubeMX 配置、寄存器或波形。每个模块各出一道预测题、故障定位题和面试追问，优先引用项目证据。
