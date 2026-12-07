# 代码审查报告

## A. 审查范围

任务 / 阶段 / 验收 ID；模式；Reviewer 与独立上下文或 SELF_REVIEW；契约版本；工作树；实际 Base → Head（含 index / worktree 状态）；文件清单、纳入与排除的类型。增量复审写明上次候选、开放问题及继承的轮次。

## B. 变更摘要

按验收项说明改变的行为、直接调用方和关键接口。

## C. 有效发现

逐项填写，或写“无有效 Finding”并注明覆盖范围。

| 字段 | 记录 |
| --- | --- |
| id / requirement | 稳定 ID / 任务要求或强制约束 |
| location / trigger | 候选或基线、文件及行号 / 可观察的触发条件 |
| observation / impact | 预期、实际行为 / 影响哪项验收或哪些调用方 |
| evidence / evidence_status | 实测或推导链及引用 / VERIFIED、STATIC_INFERENCE 或 HYPOTHESIS |
| hypothesis / direction | 根因或待证假设 / 最小验证或修改方向 |
| proposed_classification / reason | 建议分类 / 与本次契约的关系 |
| cluster / round_ids / reopen_if | 关联既有 ID、根因簇、轮次 / 新证据条件 |

## D. 延后事项

有依据的暂缓项、影响、适合处理的阶段与重开条件；可选建议单列。

## E. 验证证据

| 验收 ID、候选及环境 | 来源（本人实测、他人报告、静态推断） | 方法、预期 / 实际、证据位置 | PASS / FAIL / NOT RUN |
| --- | --- | --- | --- |

## F. 审查结论

当前阻断、缺少的外部验证或待决事项、负责决定的人及停止点。分类和预算交原工作流处理。

## G. 变更理解

按需给出一个输入到输出的调用链、接口或状态变化、关键假设及未验证行为。
