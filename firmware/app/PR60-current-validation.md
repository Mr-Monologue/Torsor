# PR60 三相电流反馈验证

**本轮状态**　原诊断固件构建与主机测试已通过。上轮 Z 收到 20 对查询，其中 9 对为新样本，累计峰值曾与三路零码吻合。Z2 对照时 U 相电机线已拔。Z2 已完成空闲设频对照：5.000→0.100 Hz，设定前后累计峰值同为 274/245/270 mA。随后在关电对照中，从新样本读到三相 raw=0/1/0，累计峰值精确复现 Z2 的零码换算值。恢复 22 V 后取得两组齐套新样本，均回到各相零偏附近，空闲恢复对照完成。2.500 Hz 开环两次运行各取得一组齐套新样本，第一次超时停机，第二次命令停机。串口接入验收已收束。用户确认恢复 22 V 后，COM3 停机基线通过（5 组新样本、3 组保留值）。该停机基线已结项。2026-12-02 16:34 版启动保护已通过四条规则的主机工程验收。相线限流落实前，实板仅允许停机查询。V/W 极性及增益待定向通流实测。16:34 版曾烧录并校验通过，随后同板读回与 CubeIDE Release 的加载节一致。用户确认 PA4 心跳，19:51–19:53 的 COM3 停机查询三次均有同 id 回包，当时校零为 WAIT。用户随后确认母线 22 V，复查 11 对回包全部 READY，4 组新样本回到零偏附近。当前板上镜像哈希待关联。工程目标是在同一固件、接线和工况下复测相别、极性与幅值误差；个人目标是在版本复盘时用原始码独立解释结果及采样时间边界。首个受限的静止电流闭环阶跃在反馈验证通过后另立任务。

## 当前里程碑与依赖

| 交付能力 | 可观察的验收 | 结果供哪一步使用 |
|---|---|---|
| 两个入口可信启动 | 16:34 版主机验收通过。失效或提交前有停止请求时使能次数为零，恢复后须新命令，健康请求使能一次，原 OC 可追溯。已知误使能统一在[启动保护卡](PR60-current-start-guard.md)收口。 | 16:34 版保留为历史记录。当前板上版本及停机回包见下方 19:56 Release 记录。 |
| 读出并解释三相反馈 | 已回放 10 对实板记录，并在主机走通 ADC 读值、去偏、换算与发布。新样本、保留值和削顶对照的结果见下文。 | 为 V/W 定向通流提供逐相原始码、软件符号和零点对照。 |
| V/W 双向判向 | 19:56 Release 已接入 CubeMX 的 htim6。用户烧录，J-Link 七段 Verify 通过。20:25 实板停机查询 4/4 对同 id 回包，3 组齐套新样本接近零偏。 | 带功率触发等待 20 ms 时限依据、相线限流和工况确认，实物方向与增益待测。 |

### 停机母线电压观测（2026-12-06）

**Git 交付检查点。** 功能与实板证据已核对。母线候选尚无对应提交 SHA，整体任务待交付。冻结的源码范围、执行角色、远端检查与恢复条件见[任务契约](../logs/handoff/PR60-vbus-182804/task-contract.json)和[交付状态](../logs/handoff/PR60-vbus-182804/task-state.json)。

基线 `3f73318`。工程目标为停机、硬件 MOE=0 时，一次 `?` 同时读到母线原始码、标称电压、有效状态，并能从相同工况的查询中看到三相注入采样继续更新。此项独立于磁编和 V/W 通流，可给后续调制母线输入评估提供依据。18:28 Release 已烧录并 Verify OK。22.00 V 实板工作点的停机观测与同期三相更新通过，固件读数高 223 mV，绝对精度待标定。个人目标为独立推导 mV/count 并解释母线样本年龄与查询时刻的关系，独立复述待版本收口。

**硬件依据。** 用户的 `K:/下载/reborn-V1.pdf` 标题栏为 P1.1、V1.0、2026-11-04，文件 SHA-256 为 `8D516259D761C80D10D34C66C66C80B86502E34F7F813223EE2663EE285974E6`。第 2 页“供电电压采集”由 POWER 经 R69（10 kΩ）到 ADC_POWER，再经 R83（1 kΩ）到 GND。C91（100 nF）自采样点接地。第 1 页 ADC_POWER 进 U1 第 11 脚 PA3；VCC3.3 经 R15（10 Ω）给 VDDA 去耦，VREF+ 与 VDDA 相连。独立的 EDA 工程 `O:/reborn大侠FOC硬件资料/硬件资料/PCB工程/PCB工程/G4-V1电机驱动器.epro` 给出相同的位号和阻值，两只电阻物料分别为 RT0603BRD0710KL、RT0603BRD071KL，均标称 ±0.1%。先前实测 VREF+、VDDA 均为 3.3 V，对应历史 OC_U 工况。本轮换算使用标称 VREF+=3300 mV。[历史参考电压](PR60-baseline.md)

**换算示例（理论）。** 采用工程 LL 的 12 位满码 4095 约定。采样点电压为母线的 1/11，计算 `bus_mV=(raw*36300U+2047U)/4095U`，仅在最后一步取整。每码对应母线约 8.86447 mV。若 POWER 为 22.000 V，ADC_POWER 理想为 2.000 V，原始码约 2482，串口应为 22002 mV。电阻两端取反向容差时还原倍率范围为 10.98002～11.02002；单看分压对 22 V 的影响约 ±40 mV。对照台源时另计参考电压、ADC 和参考仪表的误差。U20 的 ±2% 规格有 25 °C、100 mA 等条件，且 R15 在 VDDA 供电路径上；实际工作点可用同期 VREF+ 测值及仪表精度约束这一项。精度依据不足时，仅判读数与注入链路是否通过，电压精度记待定。[LL 换算](../cubemx/Torsor_Board/Drivers/STM32G4xx_HAL_Driver/Inc/stm32g4xx_ll_adc.h#L3349) · [U20 厂商电气特性第 4 页](https://xonstorage.z8.web.core.windows.net/pdf/changjingelectronicstechnology_cj6109a33p_apr22_xonlink.pdf#page=4)

**软件与共用验收。** ADC1 规则 Rank 1 为 IN4，单次软件启动、12 位右对齐、47.5 周期。停机后台发起规则转换，完成时读取 DR 并缓存；查询冻结缓存，原 STATUS 和 I_OBS 成对输出，再单列 VBUS。保护和后台轮询必须能持续运行。起动、失败、超时和恢复各路径均只处理规则组，保留 TIM1 触发的三路注入通道与信号。此 HAL 的 `HAL_ADC_Stop` 会停止两组；实现仅用 `HAL_ADC_Start` / 读 DR / 必要时 `HAL_ADCEx_RegularStop`。旧查询回放 id=2042093 有一对 STATUS/I_OBS 和齐套注入样本，无 VBUS。Cursor 共用入口 `firmware/tools/vbus_obs_test.c`：2026-12-06 **48/48**、退出码 0。同候选 `vwtest_acceptance.py` **HOST PASS**；`app_openloop_cmd_test` **273/273**。[ADC 配置](../cubemx/Torsor_Board/Src/adc.c#L100) · [HAL 停止路径](../cubemx/Torsor_Board/Drivers/STM32G4xx_HAL_Driver/Src/stm32g4xx_hal_adc.c#L1365) · [基线原始回包](../logs/serial/20261203-202530-998-COM3-0d74efc5/wire.jsonl)

**Release 候选（2026-12-06）**　目录 [`../artifacts/PR60-vbus-release-20261206-182804`](../artifacts/PR60-vbus-release-20261206-182804)。HEX SHA-256 `2E04CF71C5631861C7108D3ACFDA0968AA473E419B5C3AA10150ADC0F5154316`，ELF SHA-256 `4F3D23B9FF8F72D21508723CC64766714DAF476B1D77BB9ECA412BB3DA8DC33F`。构建日志见同目录 `BUILD_make.log`。时间判定：超时后才处理的 EOC 记 `TIMEOUT`（不得恢复 valid）；100 ms 周期用 uint32 经过时间，可跨 tick 回绕。`vbus_obs_test` **52/52**；`vwtest_acceptance` HOST PASS；`app_openloop_cmd_test` 273/273。源码相对 `3f73318` 未提交。

**18:07 候选独立复验，待修后烧录。** HEX、ELF 哈希与交付一致，ELF 可加载节的 40612 个 Flash 字节与 HEX 逐地址一致。GCC 13.1 重新编译后原母线入口 48/48、旧命令入口 273/273 通过；按候选随附清单比对的 VW/串口共用回归 9/9 通过。规则组读取 DR，板级超时调用本工程 HAL 的 regular-only 停止路径；注入组在目标板持续更新仍待实测。[同候选复验](../logs/host/PR60-vwtest-acceptance/20261206-181612-jner8_vf/result.json) · [命令回归](../logs/host/PR60-vwtest-acceptance/20261206-181612-jner8_vf/app_openloop_cmd_test-review.txt)

对时间判定做了两组主机回放，保留在原母线入口，扩展后 50/52、退出码 1。第一组保持 IDLE、MOE=0，1000 ms 启动转换，1001 ms 就绪，后台到 1601 ms 才读取，查询实际返回 `raw=2482 mV=22002 valid=1 age_ms=0 reason=OK`。现有 WAIT 分支先接受 EOC 并用读取时刻重记样本，绕过 5 ms 超时，600 ms 旧样本也通过 500 ms 判龄。此项阻断把电压与同期台源工作点配对。第二组在毫秒计数回绕前 40 ms 读样，1 ms 后即再次发起转换，违反 100 ms 周期。两者交 Cursor 一次修正。复验要求超期结果不充当新样本、新转换恢复、跨回绕按周期启动。实板仅在修正候选复验后安排一次烧录。[母线共用入口](../tools/vbus_obs_test.c) · [两项失败回放](../logs/host/PR60-vwtest-acceptance/20261206-181612-jner8_vf/vbus_obs_test-review.txt)

**18:28 修正版独立复验通过。** Codex 核对了上述两件制品的 SHA-256，ELF 加载到 Flash 的 40668 个字节与 HEX 逐地址一致。从当前源码重编，母线观测 52/52、旧命令 273/273 通过。600 ms 后才处理的 EOC 返回 TIMEOUT，下一次及时完成的新转换恢复有效。计时回绕后仅过 1 ms 时启动计数保持原值，满 100 ms 时恰好新增一次。VW 与串口共用入口按本候选随附记录比对，9/9 组通过，三项均以 0 退出。[母线回放](../logs/host/PR60-vwtest-acceptance/20261206-183848-1aql1gpe/vbus_obs_test-review.txt) · [旧命令回归](../logs/host/PR60-vwtest-acceptance/20261206-183848-1aql1gpe/app_openloop_cmd_test-review.txt) · [共用入口结果](../logs/host/PR60-vwtest-acceptance/20261206-183848-1aql1gpe/result.json)

**22.00 V 实板验收（2026-12-06）。** 用户确认烧录 18:28 Release、Verify OK，台源实读 22.00 V。关联 HEX 的 SHA-256 为 `2E04CF71C5631861C7108D3ACFDA0968AA473E419B5C3AA10150ADC0F5154316`。原始串口日志头的 `local_sha256` 由脚本从本地 Debug 路径读取，烧录关联依据为指定 Release 和用户的 Verify 回报。

COM3 每次只发送一个 `0x3F`。六次 STATUS / I_OBS / VBUS 均按相同 id 配齐，均为 IDLE、moe=0、cal=READY，指令电压 V=0.000 V。六笔母线读数均为 raw=2507、22223 mV、valid=1、reason=OK。各次间隔均超过 100 ms 采样周期，固件报告的母线样本年龄为 45～85 ms。三笔 I_OBS 是齐套新样本，另三笔是保留值。下表时间为主机采集时间（UTC+8），拍归属另验。

| 原始回包 | 三行共同 id | VBUS 年龄（ms） | I_OBS upd / jeoc |
|---|---:|---:|---|
| [18:44:02](../logs/serial/20261206-184402-226-COM3-9d3dce62/wire.jsonl) | 1473180 | 59 | 1 / 0x07 |
| [18:44:20](../logs/serial/20261206-184420-521-COM3-db3ebf9a/wire.jsonl) | 1837474 | 74 | 1 / 0x07 |
| [18:44:25](../logs/serial/20261206-184425-905-COM3-77645ca5/wire.jsonl) | 1945697 | 85 | 0 / 0x00 |
| [18:44:31](../logs/serial/20261206-184431-066-COM3-4a1eff84/wire.jsonl) | 2049129 | 56 | 0 / 0x00 |
| [18:44:36](../logs/serial/20261206-184436-083-COM3-18f0abaf/wire.jsonl) | 2149431 | 72 | 0 / 0x00 |
| [18:44:41](../logs/serial/20261206-184441-154-COM3-6c63a325/wire.jsonl) | 2250902 | 45 | 1 / 0x07 |

**实测换算与判定。** PA3 的 ADC_POWER 读到 2507 码，按标称参考还原为 `2507 × 3.300 / 4095 ≈ 2.0203 V`，再乘分压倍率 11。固件按整数 mV 四舍五入得到 22223 mV，与六次回包逐笔相符。相对台源 22.00 V，偏差为 +223 mV（+1.014%）。停机读数及注入持续更新通过。此偏差大于两只电阻容差单项可解释的约 ±40 mV。本次缺少同期 VREF+ 实测值和台源读数精度依据，整链绝对精度待定；固件继续使用标称换算系数。

### MT6835 A/B 停机手转

**分支准入。** 独立检出 `G:\Torsor_mt6835_ab`，任务分支 `feature/mt6835-ab-handturn`，基线 `37e18b5fa162b25d749e9d28901750ecef566c3e`（`origin/develop` 母线合入 tip）。开工时 HEAD=基线、工作树干净、`BASE..HEAD` 无差异。原现场 `G:\Torsor` 保留不动。已恢复 TIM3 生成项与编码器主机/判读工具；本轮止于主机交付。

从已验收的 18:28 母线观测 Release 起步。目标为在同一次上电、全程停机的手转试验中，确定观察侧与增计方向、一机械圈的实际 counts、回到起点标记的有符号偏差。三项结果供后续机械角换算使用。当前处于主机开发阶段，线束到货后再烧录、接线和采集。

| 环节 | 约定与验收 |
|---|---|
| CubeMX | 现工作树已生成 `MX_TIM3_Init()`，先于应用初始化执行。PB4/AF2 → TIM3_CH1（A），PB5/AF2 → TIM3_CH2（B），TI12 x4，PSC=0，ARR=65535。Z 本轮留空。沿用已生成配置。[TIM3 参数](../cubemx/Torsor_Board/Src/tim.c#L130) · [管脚](../cubemx/Torsor_Board/Src/tim.c#L243) |
| Cursor 固件 | 在应用初始化后启动已配置的 TIM3 两个编码器通道并以首次 CNT 为基准。后台持续读取 16 位 CNT，扩展为有符号累计 counts。相邻读取间实际位移须小于 32768 counts；说明轮询间隔和适用手转速度，恰好半圈计数器量程时方向不可判。读数无效在查询中可见。初始化、读取和复制快照的调用点、单位、计数范围与失败表现随接口注明。 |
| 查询与回归 | 每个 `?` 冻结一次快照，保留 STATUS、I_OBS、VBUS，加一行 `APP: ENC id=<同查询 id> cnt=<0..65535> total=<有符号累计 counts> valid=<0或1>`。valid 表示计数链可用，无法用它检测线束是否接上。后台发送，重复查询保留累计值。主机覆盖静止、双向、双向过零、累计超 65535、无请求期间多次轮询、启动失败、TX 忙期间的四行一致性及零次功率使能。Cursor 构建 Release 并交付源码状态、HEX/ELF 哈希和共用入口结果。 |
| 实板 | 线束到货后，由用户固定模块、做机械标记，同一次上电全程 MOE=0。从磁石侧朝传感器看，记录实际去程是顺时针还是逆时针。在起点、沿去程方向一整圈、反向回标记三处各停稳，Codex 各采一次 COM3 `?` 保存原始字节。累计值记为 C0/C1/C2，去程 C1−C0 决定增计方向，一圈计数取其绝对值，回零误差为 C2−C0。实际反程应有相反符号；无计数或数据不完整时记录未判定。 |
| 个人掌握 | 版本收口时用实板三行 ENC 独立解释结果。预测 CNT 从 65534 到 2 的增量；定位手转但 CNT 恒定时从接线、AF 到 TIM3 启动的检查路径；说明为何查询很慢仍可正确累计，以及两次读取相差半量程时的歧义。独立复述待验。 |

**主机交付（2026-12-07）。** 独立检出已实现 `board_encoder`、查询第四行 `APP: ENC`，并用共用入口验证静止/正反向/双向跨零/累计超 65535/查询间多次轮询/启动失败/TX 忙；四行 id 一致且功率使能次数为零。`vbus_obs_test` 52/52；`encoder_obs_test` 19/19；整套 `vwtest_acceptance` HOST PASS（含 serial-readout 判读）。Release 编译输入来自本检出 `G:/Torsor_mt6835_ab`。制品见 `firmware/artifacts/PR60-mt6835-ab-handturn-release-20261207-134642/`。[本轮结果](../logs/host/PR60-vwtest-acceptance/20261207-134702-i3hw96ft/result.json)

**开发起点复验（归档）。** 在保留 18:28 母线功能、已生成 TIM3 的工作树运行共用入口。11 组中有 10 组通过，唯一未过的是新增的编码器查询。该用例中原三行 id 一致且功率使能次数为零，固件尚未返回 ENC。母线用例 52/52；串口判读 9 项通过，其中 3 项为编码器离线用例。用 18:44 的原始母线回包回放，判读器报告缺 ENC。[基线回放](../logs/host/PR60-vwtest-acceptance/20261206-193529-hss3c9jy/result.json) · [固件缺项](../logs/host/PR60-vwtest-acceptance/20261206-193529-hss3c9jy/encoder-obs.txt)

实板取证复用 `pr60_serial.ps1 status -Port COM3`。三个标记点的原始文件按顺序交给 `python -B firmware/tools/pr60_handturn.py --view "磁石侧朝传感器看" --outward CW 起点/wire.jsonl 一圈/wire.jsonl 回标/wire.jsonl`，若去程为逆时针填 `CCW`。保留各点 id、CNT、total 和原始文件路径，计数结果写回本节。同一次上电与机械圈数由现场确认，串口只能证明三个记录点的读数。

### VWTEST 双向判向 · 当前设计与共用验收

**2026-12-03 烧录后实板停机查询**　用户已烧录本轮指定的 19:56 Release。J-Link 对七段共 39220 字节逐段报告 `Verified OK`，下载地址和长度覆盖该 HEX 的全部数据，随后记录 `Starting target CPU...`。本地 HEX 的 SHA-256 为 `7F3C43F33A06DBDB32CFA9C8099C080F61C6B0464FAFD0120FB2B042E881EC20`。下列 COM3 日志保留原始内容，日志头的 `local_sha256` 是采集工具记录的本地 Debug 文件哈希。本次板端关联依据为用户烧录回报、指定制品和下载校验记录。[Release HEX](../artifacts/PR60-vwtest-tim6-release-20261203-195651/Torsor_Board.hex) · [J-Link 原始下载日志](../logs/flash/PR60-vwtest-tim6-195651-20261203/jlink-download.log)

| 主机接收时间（UTC+8） | STATUS/I_OBS 同 id | upd / jeoc | raw U/V/W（码） | Iu/Iv/Iw（mA） | 原始串口 |
|---|---:|---|---|---|---|
| 20:25:31 | 2042093 | 1 / 0x07 | 2048/2046/2052 | −46/−4/+9 | [记录 1](../logs/serial/20261203-202530-998-COM3-0d74efc5/wire.jsonl) |
| 20:25:38 | 2178149 | 1 / 0x07 | 2054/2047/2043 | +1/+3/−62 | [记录 2](../logs/serial/20261203-202537-955-COM3-d78fed94/wire.jsonl) |
| 20:25:45 | 2313544 | 0 / 0x00，保留值 | 2042/2045/2053 | −94/−12/+17 | [记录 3](../logs/serial/20261203-202544-697-COM3-88910916/wire.jsonl) |
| 20:25:51 | 2448839 | 1 / 0x07 | 2058/2052/2057 | +33/+43/+49 | [记录 4](../logs/serial/20261203-202551-445-COM3-06ff793d/wire.jsonl) |

**20:39–20:40 功能复测**　同一 19:56 Release 的共用入口重跑 9/9 组通过。20 kHz 主机用例正反各 320 拍（16 ms），各留 4 组三相样本，合计使能 2 次，最终 MOE=0。停顿用例在模型的 20 ms 处 MOE=0，末拍被截止后恢复仍只有 1 次使能。[本轮主机结果](../logs/host/PR60-vwtest-acceptance/20261203-203909-d5k3i0g5/result.json)

COM3 实板分别发送一次 `0x3F`。两次均收到完整的同 id 配对，均为 IDLE、MOE=0、cal=READY、stop=NONE。id 18884910 和 19795156 均为 upd=0、jeoc=0x00，按保留值登记。两次回包均无 VW_SEG 或 VW_SAMP，本轮 V/W 实物方向未判定。[第一次原始回包](../logs/serial/20261203-203932-007-COM3-112d418c/wire.jsonl) · [第二次原始回包](../logs/serial/20261203-204017-447-COM3-f5d310e1/wire.jsonl)

COM3 枚举为 JLink CDC UART，115200 8N1，每次仅发一个 0x3F。四次均为 IDLE、moe=0、cal=READY、stop=NONE、ocSnap=0；12 个电流值均能由各自 raw、off_mCnt（2053764/2046513/2050785）及 scale_uA=8000 复算。三组新样本与各自零偏最大相差 7.785 码，电流最大绝对值 62 mA。各次 sameTrig=0，PWM 周期归属待证。当天此组查询的 22 V 母线、独立模拟供电状态另无同期实测；停机输出已核对，TIM6 截止时长及 V/W 带功率判向留待后续试验。

**19:56 TIM6 候选独立验收（2026-12-03）**　`feature/pr60-openloop-drag`，HEAD `33317df8` 加未提交工作树。复算 HEX SHA-256 `7F3C43F33A06DBDB32CFA9C8099C080F61C6B0464FAFD0120FB2B042E881EC20`，ELF SHA-256 `AEA730F757629FF9ADE375493D8B67DBB8D6B31F06CA059F21187C02F98A8EBC`。HEX 与 ELF 的 39220 个 Flash 字节逐地址一致。构建日志 46 条编译/汇编命令覆盖链接清单全部对象，链接一次。TIM6/DAC 向量指向候选的强中断入口；Release 含 HAL 更新分发、板级回调、VW 截止和 BDTR 清 MOE 路径。按 Cursor 同一 result.json 执行 `--compare`，8 组通过。[制品核对](../logs/host/PR60-vwtest-acceptance/20261203-200427-t1dlkmqs/artifact-review.json) · [同候选复验](../logs/host/PR60-vwtest-acceptance/20261203-200427-t1dlkmqs/result.json)

生产参数在主机模型中正反均为 320 拍、各 4 组，en=2、最终 MOE=0。正段末拍截止的两种交错均为 STALL_TO，恢复后 en=1、MOE=0。Codex 将同一 `board_deadline.c` 的板级分支与测试用 HAL/寄存器替身联编，复核首次装载、正常取消、反向重装、旧标志、其他定时器回调、截止只消费一次及 Start_IT 错误时撤销许可；扩展入口 9/9 通过，固件未改。该回放只验证软件行为。[适配回放](../logs/host/PR60-vwtest-acceptance/20261203-200705-y_hehfgg/tim6-adapter.txt) · [扩展入口](../logs/host/PR60-vwtest-acceptance/20261203-200705-y_hehfgg/result.json)

**上板范围**　烧录、下载校验和停机查询已完成。本候选的实板通电时长待测。19.202 ms 是采用慢钟 1% 和更新事件至清 MOE 最长 10 µs 的条件预算；-1% 时 20 ms 上限给后者留下约 808 µs。Release 显示该路径在写 BDTR 前经过 HAL 分发和停表，交付未给适用温度/电压的慢钟下界或屏蔽至写 BDTR 的最坏延迟证明。用有效工况下的上界使总和 ≤20 ms 即可。ST 的 HSI16 基准偏差、温漂、电压漂移应按工况考虑。功率通流仍需确认相线限流与允许工况，现有台源 1 A 是母线限流。[候选预算](../artifacts/PR60-vwtest-tim6-release-20261203-195651/BUILD.txt) · [ST 表 43](https://www.st.com/resource/en/datasheet/stm32g473cb.pdf#page=118)

**TIM6 生成后核对（2026-12-03，源码范围）**　当前 .ioc 的 APB1 定时器时钟为 170 MHz，PSC=16999 生成 10 kHz 计数。ARR=189 对应标称 19.0 ms 报警，给时钟误差和更新中断到清 TIM1 BDTR.MOE 的路径预留 1 ms 标称余量。正常目标仍为 320 拍（16 ms），实际 MOE 高电平上限仍为 20.000 ms。举例沿用先前的慢钟 1% 和累计关断延迟 10 µs，189 对应 19.202 ms，199 对应 20.212 ms；这只是条件预算，实板未测。main 已在应用初始化之前调用 MX_TIM6_Init。生成代码设置 OPM、TRGO Reset 和共享 IRQ 优先级 (0,0)，TIM1 更新为 (1,0)，ADC1/2/3 继续使用 TIM1 TRGO2。[定时器配置](../cubemx/Torsor_Board/Torsor_Board.ioc#L300) · [初始化调用](../cubemx/Torsor_Board/Src/main.c#L99) · [生成中断入口](../cubemx/Torsor_Board/Src/stm32g4xx_it.c#L205)

**TIM6 接入派工（19:56 交付前）**　Cursor 复用生成的 htim6 和 HAL 更新中断回调，仅在 TIM6 更新时消费当前段的一次截止。两段分别在 MOE 置位前清旧更新标志、复位计数并装载，装载失败时消费请求、保持关断。正常关段清 MOE 后再取消截止，截止先到则撤销整次试验并清 MOE，旧中断或回调不得影响后段、改写原因或再使能。板级装载接口沿用 CubeMX 的 189，应用的 20 ms 表达实际功率上限。共用入口保留无资源、故障原因和既有回放，覆盖真实适配的装载/取消/二次装载和截止交错，归档完整 Release 构建及镜像哈希；放行需给出适用工况下的最慢时钟及最坏中断延迟预算。当前没有已验收的 TIM6 接入版或对应的实板测试。

**19:16 候选收口（2026-12-03）**　同一制品、源码输入和编译器独立执行 `--compare`，8 组通过。无截止资源时，校零和采样健康，完整 VWTEST 被消费，随后 80 次 PWM 回调与 Poll 均未使能。已有 OC_V 时，后续查询为 `STOPPED moe=0 stop=OC_V ocSnap=1`，快照 id 保持 1，PWM 使能调用为 0。原 19:07 回归已关闭。主机串口中“截止资源未配置”出现一次，命令解析层仍追加一行通用拒绝提示，列入后续诊断文案合并。个人复述随 V/W 功能收口集中进行。[独立验收](../logs/host/PR60-vwtest-acceptance/20261203-192738-p4lz18aq/result.json) · [拒启与 OC 回放](../logs/host/PR60-vwtest-acceptance/20261203-192738-p4lz18aq/no-deadline.txt) · [主机串口原文](../logs/host/PR60-vwtest-acceptance/20261203-192738-p4lz18aq/reject-wire.txt)

分支 `feature/pr60-openloop-drag`，HEAD `33317df8` 加未提交改动。复算 HEX SHA-256 `4E831FDBDAB10DB159258A9F5FCA7A304B7FDADCB56A54E88C1FBF97849DEBC6`，ELF SHA-256 `3FC6014ACA92D774F3B0F7115D44B5191E4F1E9E86D356CF99CE89AD251A568D`。构建日志中 46 条编译/汇编命令覆盖链接清单的全部 46 个对象，另有 1 条链接，text/data/bss 为 38024/104/5632 B。当前 .ioc 与 HEAD 一致，只声明 TIM1。HEX 与 ELF 中的 TIM1 更新向量指向应用，TIM6/DAC 指向默认入口，板级截止可用性函数直接返回零。此版烧录、板端回包与相电流均未验证。[制品核对](../logs/host/PR60-vwtest-acceptance/20261203-192738-p4lz18aq/artifact-review.json) · [Release 构建日志](../artifacts/PR60-vwtest-nodeadline-release-20261203-191657/BUILD_make.log)

**19:07 候选独立复验（2026-12-03）**　原交付共用入口 `--compare` 的 8 个实际结果全部通过（7 个 C 组及 1 个串口判读组）。无截止用例在校零、采样均健康时发送完整命令，再执行 80 次 PWM 回调和 Poll，记录 en=0、MOE=0、active=0，收到“截止资源未配置”。构建候选 HEX SHA-256 为 `82EF8F1549EA251CCC97082BAFCA94BBA68E7B7FCE50F4AA67B865FDC6276CAB`，ELF 为 `FB9FC80791C87ECDC867D3DA57991E826B9F753C398CA688CE424827443B6738`。与 HEAD 对照，.ioc 内容一致且只列 TIM1。从 ELF 符号及 HEX 向量核得 TIM1 更新入口为强符号，TIM6/DAC 指到弱默认入口；两种制品中截止可用性函数均直接返回 0。构建日志含 4 个编译命令及重新链接，尺寸 38012/104/5632 B，全量重编和本候选实板烧录尚无记录。[同候选复验](../logs/host/PR60-vwtest-acceptance/20261203-191045-_d3f_x97/result.json) · [制品核对](../logs/host/PR60-vwtest-acceptance/20261203-191045-_d3f_x97/artifact-review.json) · [构建记录](../artifacts/PR60-vwtest-nodeadline-release-20261203-190736/BUILD_make.log)

**同一拒绝路径的诊断回归**　预置 STOPPED/OC_V 和可读快照 id=1，恢复健康采样，发送 VWTEST 再查询。实测 STATUS 为 `stop=CMD ocSnap=1`，使能次数仍为零，旧故障快照仍为 id=1、OC_V。原因是无资源分支直接赋值 APP_STOP_CMD。拒启没有发生新的停止事件，应保留原过流停机原因。原无资源用例保留，新增场景已经纳入同一入口；扩展后只有 no-deadline 组失败。Cursor 合并修正停机原因，拒因由后台打印一次，使用完整 Release 构建记录和同一候选复验。外设归属纠正已验收。中断资源建议为用户在 CubeMX 中分配 TIM6 内部时钟单次计数，TIM6/DAC 共享 IRQ 优先级拟为 0（当前 TIM1 更新为 1，工程未声明 DAC），不占电机引脚；ADC 仍用 TIM1 TRGO2。用户确认资源后再生成，届时按板级时钟和中断延迟预算选择实际装载值，16 ms 正常、20 ms 硬上限。相线限流与实物判向仍待台架确认，个人复述待功能版本收口。[拒绝诊断回放](../logs/host/PR60-vwtest-acceptance/20261203-191336-175uz8z3/no-deadline.txt) · [扩展入口结果](../logs/host/PR60-vwtest-acceptance/20261203-191336-175uz8z3/result.json)

**19:07 无资源拒启任务（19:16 已验收）**　先交付按现有 CubeMX 工程可构建的固件。Cursor 在 `board_deadline.c`、`app_vw_probe.c` 和原有 IRQ 的 USER 区撤去未经配置的 TIM6 时钟、NVIC 初始化和自定义 TIM6 中断入口，保留 TIM1 的原有入口。当前无合规截止资源时，完整 `VWTEST\r` 请求须在第一次使能前明确拒绝并消费，PWM 使能调用数为零，MOE 保持零，后续 Poll/ISR 不得续跑。启动和拒绝路径均不访问 TIM6。保留普通强拖、校零、过流及历史快照、心跳和 `?` 同 id 回包。原七组保留为已装备截止模型时的主机回归，同一入口增加无截止资源的真实命令路径用例。Cursor 全量构建 Release 后回传源码状态、HEX/ELF 哈希、共用结果和 map 中的中断归属。

现有 TIM1 的三对互补输出驱动电机，TRGO2 触发三个 ADC。SysTick 优先级 15，TIM1 更新中断设为 1，现有 SysTick 不能抢占停在 TIM1 ISR 内的执行流。若需独立外设，由 Codex 列用途、时钟、与其他外设共享的 IRQ、静态字段、对既有功能的影响及 20 ms 预算，用户决定并生成后 Cursor 才接入。届时 Codex 核对实际生成差异、中断入口唯一、干净构建和关断时间上界。前置修复可独立完成，带功率 V/W 判向继续等待截止方案与相线限流条件。工程验收与版本收口时的个人复述分开记录。

共用入口现将 `.ioc` 和中断源文件随候选核对，并检查手写板级、应用和 FOC 模块直接启用的定时器时钟是否已在 `.ioc` 声明。该检查覆盖本次私开 TIM6 的写法。其他时钟写法、NVIC、引脚、DMA 和共享中断仍须审查实际变更。[验收入口](../tools/vwtest_acceptance.py) · [17:31 候选配置反例](../logs/host/PR60-vwtest-acceptance/20261203-190336-d6d6hwrt/result.json)

**17:31 候选独立复验（2026-12-03）**　Codex 用 Cursor 的原 `result.json` 执行同候选 `--compare`，七组均通过，输入前后一致。原档与制品内报告逐字节一致，工作树为 `feature/pr60-openloop-drag`、`33317df8` 加未提交改动。复算 HEX 为 `155F876756179894A05D550223BC3347CF2786ABFE1C1331DE4D008CFEBBDE21`，ELF 为 `A782CDFDDF552FE3424390B4227C76589EF9F7E695B18EC306E00F48075F2A79`。生产默认正反各 320 拍、各 4 组，正常累计使能 2 次、最终 MOE=0。正段末拍的两个截止交错均保留 STALL_TO，恢复后累计使能 1 次、MOE=0。该候选的实际烧录及实板时长均待核实。[独立结果](../logs/host/PR60-vwtest-acceptance/20261203-175548-fkpz1qte/result.json) · [生产默认](../logs/host/PR60-vwtest-acceptance/20261203-175548-fkpz1qte/production-default.txt) · [硬截止](../logs/host/PR60-vwtest-acceptance/20261203-175548-fkpz1qte/hard-cutoff.txt)

**板级放行条件**　当前候选的 TIM6 装入 200 个标称 0.1 ms 计数。采用交付报告的慢钟 1%、中断至清 MOE 共 10 µs、预装提前量按零，预算为 `20 / 0.99 + 0.010 ≈ 20.212 ms`。此为条件预算，实板时长待核实。原七组证据保留。正常 16 ms、各段 4 组新样本、MOE 实际高电平最长 20.000 ms 继续作为验收条件。[候选预算](../artifacts/PR60-vwtest-deadline-release-20261203-173157/BUILD.txt)

**外设归属纠正**　撤回直接调整 TIM6 到 19 ms 的派工。现有 `.ioc` 的 TIM 外设只有 TIM1。当前候选从应用初始化进入 `Board_Deadline_Init`，手写代码使能 TIM6 外设时钟并配置共享中断；进入试验后才启动单次计数。`board_deadline.c` 位于生成区外，中断函数位于 `USER CODE BEGIN 1`，当前 `KeepUserCode=true`。如果随后让 CubeMX 生成 TIM6 中断，同名函数可能重复。新增 TIM6 的资源选择及静态配置均需先由用户确认。选定方案后，由用户生成，Cursor 仅接入运行时逻辑，Codex 核对生成结果、唯一中断入口、构建和 20 ms 预算。当前工作树作为审查依据保留。[受管外设](../cubemx/Torsor_Board/Torsor_Board.ioc#L50) · [板级初始化](../board/board_deadline.c#L15) · [现有中断入口](../cubemx/Torsor_Board/Src/stm32g4xx_it.c#L216)

**16:51 候选独立复验（2026-12-03）**　分支 `feature/pr60-openloop-drag`，HEAD `33317df` 加未提交改动。HEX SHA-256 `2C4C456FD5A108A21FDFD90978D77FB7BFE4BCF23466046C80CAB6E137584E39`，ELF SHA-256 `C911D86E88E224591EFEA1C379CE7030B629090B70ED0A3D17A6A9193A28FB39`。两种格式所含的 38248 个 Flash 字节逐地址一致，下载映像中的 TIM6_DAC 向量指向本版处理函数。用 Cursor 归档的 result.json 执行同候选 `--compare`，原六组全部通过。默认正反各 320 拍、各 4 组、en=2、最终 MOE=0。无新烧录和带功率验证记录。[同候选复验](../logs/host/PR60-vwtest-acceptance/20261203-170118-2_1yp3cl/result.json) · [制品核对](../logs/host/PR60-vwtest-acceptance/20261203-170118-2_1yp3cl/supplemental/artifact-check.json)

扩展后的同一入口已在 16:51 候选上全量运行。原六组通过，新增 `hard-cutoff` 编译成功、用例退出 1，总结果为 `DEVELOPMENT`。[共用入口完整结果](../logs/host/PR60-vwtest-acceptance/20261203-170721-gd2luwbj/result.json)

| 同一条截止规则的回放 | 实际可观察结果 |
|---|---|
| 独立定时事件推进到 20 ms，TIM1 与 Poll 均无进展 | 生产默认的普通停顿正确清 MOE 并消费请求。400 拍夹具在同一时刻仍为 MOE=1、active=1。主机覆盖函数将截止改为 21 ms，原缺拍断言只检查 25 ms 时已关断。21 ms 是主机回放观测值。[原关断日志](../logs/host/PR60-vwtest-acceptance/20261203-170118-2_1yp3cl/shutdown.txt) |
| 生产默认参数，正向末拍在写矢量时停顿，独立截止先到 | 回调清 MOE；旧 PWM 执行流恢复后把正段记为 MAX。只给健康零流、没有新命令，累计 en=2、MOE=1。第二种交错停在正常清 MOE 前，此时已取消 TIM6，20 ms 处仍为 MOE=1，恢复后也进入反向。均为主机链接真实应用代码的回放。[定向输出](../logs/host/PR60-vwtest-acceptance/20261203-170118-2_1yp3cl/supplemental/hard-cutoff.txt) · [回放源码](../tools/vwtest_deadline_test.c) |

**合并给 Cursor 的改动**　确认 MOE 已清才允许退出截止保护。正常完成与硬截止对同一段只能有一个结果，截止先发生就锁存故障、消费整次请求，任何被抢占后恢复的代码均不得覆盖为 MAX 或转入反向。原 400 拍夹具只设置正常拍数，保护上限与生产同为 20 ms。新的 `hard-cutoff` 已接入原命令。板级给出从 MOE 置位到清零的上界，计入最慢计时频率和屏蔽、抢占、IRQ 到写 BDTR 的最大延迟，只可抵扣可证明的最小预装提前量。TIM6 的 20 ms 标称定时加未量化 IRQ 延迟还不能证明该上界。按现有分工回传 TIM6 时钟、OPM、共享 IRQ 优先级等 CubeMX 字段及依据，静态配置由用户管理。此项解除前维持停机。[末拍取消截止](app_vw_probe.c#L452) · [截止回调](app_vw_probe.c#L354) · [主机覆盖值](app_vw_probe.c#L826)

**工程交付**　U 开路且绝缘。用户一次完整触发后，应能在关断状态反复查到同一试次的正向、回零和反向结果。两段各留下 4 组分布在有效激励期间的三相齐套新样本，含试次、方向、拍号、有效 CCR、raw、各相零偏和有符号 mA。以独立确立的实物方向核对两段的 ADC 变化和控制层符号。正常完成只使能两次，最终硬件 MOE=0。零流基线沿用已通过的记录。

| 工况 | 用户应能观察到的结果与依据 |
|---|---|
| 正常采样目标（2026-12-03 用户确认） | 正反两段各按 320 拍、20 kHz 正常激励 16 ms。跳过切换边界，每段保留 4 组分散覆盖平台及后段的齐套新样本。与 20 ms 硬上限之间留 80 拍、名义 4 ms 余量。实测信号落在零流噪声内记“未判定”。生产默认值直接经完整串口命令验收，同时保留同一执行路径的原 400 拍边界回放。 |
| 允许的功率行为与硬上限（2026-12-03 用户确认时限） | 每段从 TIM1_BDTR.MOE 实际置位到清零，最长 20 ms（400 / 20000），台架另有更短限值时取较小值。此项是验收要求，实际最长时间仍待验证。计入时钟误差、触发偏差和关断最坏延迟。仅用户在确认相线限流、工况和实际下载版本后触发完整 `VWTEST\r`。两段共用 ±π/2 固定矢量，幅值上限 0.250 V，保留 400 拍保护。按 24 V 归一化、实供 22 V，理想平均 V−W 电压约 ±0.39 V，实际电压待测。台源 1 A 登记为母线限流。 [参数](app_config.h#L54) · [TIM1 配置](../cubemx/Torsor_Board/Src/tim.c#L47) |
| 正反切换和异常 | 正段 V、W 各至少两组超出 ±0.20 A 噪声带，关断后 100 ms 内至少连续三次齐套回零，在反向使能拍再核对一次。无通流或回零失败即结束。停止、削顶、完整样本年龄超过 50 ms、过流或截止路径异常均撤销本试次，恢复须新命令。软件相电流保护保留 3.0 A 和现有 OC 快照语义，其物理安培值受待标定增益影响。 |
| 判向与后续 | 每组排除旧值、转换跨切换边界和削顶，核对 U 在零流噪声内、V/W 响应成对且换向后反转。实物 V 入 W 出时，P1.1 预计 raw_v 下降、raw_w 上升，控制约定 Iv 正、Iw 负，反向相反。当前正斜率换算可能与约定相反，按读数如实登记。只在独立确认电流路径和方向后给相别、极性结论。信号落在零流噪声内记“未判定”。绝对增益另需独立的相线电流幅值。历史 pk、停机瞬时值、主机收包时间均不作为段内证据。判向通过后进入增益核对。 |

**Cursor 的一项实现任务**　22:50 的使能与中止分别由可互相打断的路径修改。Poll 清 MOE 后、试次仍有效时恢复一次 ISR，会再使能一次。另外以整数毫秒差截断健康的 400 拍窗口，会丢掉反向数据；只数已执行的回调在缺拍时又会延长通电。按以下三处职责集中修改，停止在不同回调里逐个加判据。

1. `App_VwProbe_Request` 只准备试次和两个记录槽。正反段都交给同一个限时通流动作，输入为试次与段代号、方向、采样目标拍数和硬截止，输出为一次使能结果及同段记录。只有该动作在 PWM 边界有权置 MOE。提交前须已预置有效的独立截止，最终检查试次许可、停止、OC、样本和段条件，通过后只置一次 MOE。若截止抢在实际使能前发生，该段失去置位资格。比较值生效、采样窗口与实际 MOE 对齐。[请求与 PWM 执行入口](app_vw_probe.c#L487) · [板级 MOE](../board/board_pwm.c#L82)
2. 拒绝或中止的生效点是撤销该代许可。它与清硬件 MOE 对使能路径构成一次不可分割的操作，先使旧许可失效，退出临界区前已关断。随后写中点、发布 STOPPED 和诊断；已排队的回调须在提交前复核代号。任一路中止只允许关断，不得在同一试次续跑或再使能。两段之间的正常关断只消费该段许可，反向按回零规则取得新段许可。[原中止路径](app_vw_probe.c#L397)
3. 由每段使能前已装载的独立单次定时截止负责最晚关断，采用不依赖 PWM 回调或主循环进度的计时与关断路径；健康段达到正常拍数可提前关断。截止事件仅对装载它的段有效。Cursor 交回具体定时器、时钟频率、触发至清 MOE 的最坏延迟和时序依据。要用中断清 MOE，必须把最大屏蔽和抢占延迟计入预算并证明有界。若需变动 CubeMX，由 Cursor 列出准确字段和资源占用，用户配置。主机覆盖正常、间歇缺拍、回调及 Poll 停顿；取得板级计时或输出证据后登记实测上限。当前 Break、Break2 和自动输出均关闭。[原 Poll](app_vw_probe.c#L582) · [TIM1 BDTR 配置](../cubemx/Torsor_Board/Src/tim.c#L93)

**共用入口**　在仓库根目录运行。入口已包含全部原回放和 16 ms 生产默认用例。Cursor 将独立截止的主机时序用例接入第一行，全套通过后交回报告、Release HEX/ELF 哈希、源码状态及最坏关断时间的依据。Codex 使用第二行对同一候选独立复验一次。任一已知回放失败即保持开发中。

```text
python firmware/tools/vwtest_acceptance.py <候选制品目录>
python firmware/tools/vwtest_acceptance.py <同一候选制品目录> --compare <Cursor通过的result.json>
```

22:50 基线已实跑。工程套件 271/0，首批独立断言 12/0，状态回放 4/6，关断回放 1/2，健康相位扫描 0/20，共用命令退出 1。入口核验原回放源码指纹。源文件、编译命令、分项输出与 HEX/ELF 指纹随该次运行保存。实际板上版本仍待用户下载记录关联。本项工程验收保持开发中，个人掌握待功能收口时一次复述“谁使能、何时失去许可、谁保证截止、两段样本能证明什么”。[共用入口](../tools/vwtest_acceptance.py) · [本次基线证据](../logs/host/PR60-vwtest-acceptance/20261203-135409-7mzo_7v5/result.json)

16/20 ms 决定后，Codex 在同一 22:50 基线上从完整串口命令进入，使用生产默认参数。主机板级模型观测到正反段 MOE 置位 400/396 拍、齐套样本 4/3 组，新增用例退出 1。候选需达到 320/320 拍、4/4 组和最终 MOE=0。实板最长通电时间另以截止路径和板级证据核对。[默认参数用例](../tools/vwtest_default_test.c) · [原始输出](../logs/host/PR60-vwtest-acceptance/20261203-155736-b920bafv/production-default.txt)

COM3 的现有状态查询现可在 `report.json` 的 `vw_readouts` 中保留同次查询的正反段，核对采样拍、样本 id、CCR、去偏方向和上报电流。断开、缺行、削顶或低于噪声的回包只能得到未判定。独立相线方向、增益与实际最长通电时间各自待台架证据。6 个离线判读用例通过，46 份历史串口记录的 STATUS/I_OBS 配对及查询结果一致。共用入口已纳入判读回归，22:50 固件仍处于开发中。[解析回放](../logs/host/PR60-vwtest-acceptance/20261203-163622-3qmfz5wc/serial-readout.txt) · [共用验收记录](../logs/host/PR60-vwtest-acceptance/20261203-163622-3qmfz5wc/result.json)

### 22:50 VWTEST Release 复验（2026-12-02）

工作树为 feature/pr60-openloop-drag、HEAD 33317df8c572142d6a13229877450073309612b3 加未提交改动。HEX SHA-256 `C2C7F38F145E35BE9A54993F095D974A2F6A176B6541CC0BC394CD72D4EB51DB`，ELF SHA-256 `DD5AAA9537D22D3DB5204A02A6D3B79BAF6413DD8B3B8716790329EC231F3801`。本地 Release ELF 与归档一致，两种格式中 37584 个 Flash 加载字节及地址吻合。ELF 的 text/data/bss 为 37480/104/5616 B。本轮均为主机复验，实际板上固件哈希未知。[制品核对](../logs/host/PR60-vwtest-225023/artifact-check.txt)

| 已约定行为 | 22:50 实际结果 | 工程判定 |
|---|---|---|
| 错行应拒启；健康试次、样本与 OC 历史可读 | 工程套件 271/0，旧独立表 12/12。XVWTEST 加回车 en=0；后续独立合法行获准。平台样本 4/4，新 OC 更新 id。 | 对应反例通过。[主机输出](../logs/host/PR60-vwtest-225023/baseline.txt) |
| 间歇缺拍也要限时关断 | 100 µs 才处理一次 PWM 回调时，到 20 ms 已 MOE=0，本次正段报告 20 ms。 | 本用例通过；板上 Poll 检查间隔与最坏通电时间仍待实测。[缺拍输出](../logs/host/PR60-vwtest-225023/shutdown.txt) |
| 过期中止不能再次使能 | 正向待启动期间 Poll 判过期并清 MOE，在撤销试次许可前，恢复的新鲜 PWM 回调仍调用一次 EnableOutput。Poll 返回时 STOPPED、MOE=0，随后 500 拍保持关闭，但使能计数从 0 变为 1。 | 仍阻断。验收须核对使能计数和硬件 MOE。试次许可撤销与硬件关断需要一个对 ISR 不可分割的提交点。[交错回放](../logs/host/PR60-vwtest-225023/shutdown.txt) |
| 健康的两段均应以 MAX 在 400 拍完成 | 22:16 的原六项回放本版通过 4 项。在 20 kHz、每拍有齐套新样本且随后执行 Poll 的模型中，再按 50 µs 间隔扫满一个毫秒。0 µs 起点正段 400 拍 MAX、负段 396 拍 STALL_TO；其余 19 个起点均在正段误报 STALL_TO，反向未使能。两段均满 400 拍并报 MAX 的起点为 0/20。 | 仍阻断。毫秒 tick 取整可使 20 ms 差值早于第 400 拍。兜底时限需计入量化误差，并与间歇缺拍用例一起验收。[原六项](../logs/host/PR60-vwtest-225023/transitions.txt) · [相位扫描用例](../logs/host/PR60-vwtest-225023/phase_sweep.c) · [扫描输出](../logs/host/PR60-vwtest-225023/phase_sweep.txt) |

本次未烧录或触发。台源 1 A 继续作母线限流记录；实物 V/W 方向、相线幅值和个人复述均待验。

### 22:36 VWTEST Release 复验（2026-12-02）

当前源码为 feature/pr60-openloop-drag 分支、HEAD 33317df8c572142d6a13229877450073309612b3 加未提交改动。复算 HEX SHA-256 `757037FBE26F7097BF78B4D9EE0F3334D6CAF707B57F263B3E85A4ACFEF3DEC0`、ELF SHA-256 `A4CF45A3825592619AB0F0B3557971660F190A339CE20492EE2C19ADD889A59D`。两者 Flash 加载节的 37492 个字节及地址一致。ELF 的 text/data/bss 为 37388/104/5616 B。主机联编工作树，实际板上版本仍未知。[制品核对](../logs/host/PR60-vwtest-223601/artifact-check.txt)

原工程 258 项通过；21:57 原样回放 11 项通过、1 项失败。22:16 原样回放 6 项通过。健康模拟从毫秒内 0/500/950 µs 起步均得到正负各 400 拍、每段 4 组，最终 MOE=0。正向待使能和回零时停回调 60 ms、先让 Poll 完成中止再恢复，两种情况均守住原使能次数。实板停机噪声 id=16237694 的回放得到 NO_FLOW。上述数据均为主机结果。[工程套件与独立表](../logs/host/PR60-vwtest-223601/vw_host_review.txt) · [时序与噪声](../logs/host/PR60-vwtest-223601/vw_transition_review.txt)

| 违反的约定 | 可达到的条件与观察 | 最小复验条件 |
|---|---|---|
| 只有完整试验命令才置 MOE | 已校零、停机，原反例 XVWTEST 加回车仍 en=1、MOE=1。App_FeedUartByte 在空闲解析时略过 X，随后才从 V 开始收行。 | 原样输入错行 en=0；紧接独立合法行可启动。回归原有独立单字节命令和行内停止优先。 |
| 终止请求后输出关闭、恢复须新请求 | 正向待使能 60 ms 后 Poll 已判过期。主机在 Poll 清 MOE、写完中点占空、尚未消费请求时恢复一次 PWM 中断并发布健康样本。中断使能一次。Poll 返回后 STOPPED、active=0、MOE=1，继续 500 拍及 Poll 仍为 1。中断插入点位于板级桩，应用源码未改。 | 中止时撤销使能资格与清 MOE 对 ISR 一致可见；覆盖正反向待使能边界。已中止试次 en 不再增加，停止态硬件 MOE=0。 |
| 每段通电时长有据可核 | 模拟 TIM1 仍为 20 kHz，但每隔一个更新才处理一次 ISR；每 100 µs 有齐套新样本并执行 Poll。回调间隔始终小于 2 ms，墙钟截止保护没有触发。20 和 25 ms 时 MOE 仍为 1；400 次回调、40 ms 才清 MOE。 | 让通电上限覆盖间歇缺拍。回传包含时基量化与检查间隔的最坏关断界限，同时保持健康双向、全停回调和停止优先均通过。 |

以上两组新增用例只在主机执行。[关断边界回放](../logs/host/PR60-vwtest-223601/vw_shutdown_review.c) · [原始输出](../logs/host/PR60-vwtest-223601/shutdown.txt)。本次没有烧录或实板通流。台源 1 A 仍登记为母线限流，个人掌握留待版本收口时复述。

22:45 原样重试。22:44 的本地 Release ELF 与 22:36 归档 SHA-256 相同，HEX 和 ELF 的 37492 个 Flash 字节及地址一致。重新编译主机用例，工程套件 258/0，独立表 11/12，时序与噪声回放 6/6。错行使能、STOPPED 后 500 拍 MOE 仍为 1、间歇缺拍时通电 40 ms 三项均再次复现。带功率触发继续阻断。[版本比对](../logs/host/PR60-vwtest-retry-20261202-224533-863/images.txt) · [命令与独立表](../logs/host/PR60-vwtest-retry-20261202-224533-863/suite-and-acceptance.txt) · [时序](../logs/host/PR60-vwtest-retry-20261202-224533-863/transitions.txt) · [关断](../logs/host/PR60-vwtest-retry-20261202-224533-863/shutdown.txt)

### 22:16 VWTEST Release 复验（2026-12-02）

分支 feature/pr60-openloop-drag，HEAD 33317df8c572142d6a13229877450073309612b3 加未提交改动。已复算 HEX SHA-256 `0AF00557B1838969316CF79CCF8F5BAAC062623601D8BECB58AC4592C16D73A1`、ELF SHA-256 `20407FC0BF34E439CEF366DC46C5F439CBBFC7829CB23B879C4D33D143D0AD00`，归档和当前 Release ELF 一致。ELF 尺寸 text/data/bss 为 37236/104/5608 B。主机联编当前源码，原样复用 21:57 的独立验收程序。实际烧录哈希未知，本版实板方向未判定。[构建条目](../artifacts/PR60-vwtest-closeout-release-20261202-221604/BUILD.txt) · [原套件与旧反例输出](../logs/host/PR60-vwtest-221604/host-output.txt)

| 约定行为 | 已观察到的结果 | 复验判据 |
|---|---|---|
| 只有完整试验命令能使能 | 原 12 个独立断言现通过 11 个。剩余失败是停机时输入 XVWTEST 加回车仍 en=1、MOE=1。 | 错行整行消费，en=0。下一条合法请求仍可启动；保留单字节查询和停止。 |
| 试次在提交后可被中断一致地观察；发生失效即消费 | 段记录已提前准备。Release 反汇编中 active 的存储在 0x0800588E，ARM_POS 在 0x08005892，应用阶段与 OC 替换许可在其后提交，此段没有屏蔽 TIM1 中断。在正向待使能或关断等待回零时暂停 PWM 回调 60 ms、每毫秒继续 Poll，启动门控已报 STALE；恢复齐套后，同一请求分别出现首次和第二次使能。 | 覆盖试次提交前后可被抢占的边界；从接纳到结束保留试次内失效，恢复后只能接受新命令。 |
| 正常双向试验及两条截止路径 | 停回调、仍运行 Poll 时，既有停止和墙钟到期用例已通过。交错运行健康的 20 kHz ISR 与每拍后的 Poll，改变起始位置到毫秒内 500/950 µs 后，正段分别在相对第 390/381 拍被 Poll 终止，负段 0 拍。起始位置为 0 µs 时两段分别为 400/396 拍。 | 各起始相位下均能完成受限的健康双向试验；回调停顿时仍按时关断、取消余段并保留实际结束原因。额定每拍 50 µs，400 拍为 20 ms。板上 Poll 间隔与实际通电时长待测。 |
| V/W 的通流证据须能与零流区分 | 新鲜平台取样已由 0/4 变为 4/4，新 OC_W 将历史 id 从 1 更新为 2。但把已记录的停机新样本 id=16237694 作为一个正段取样点重放，I_mA=-101/-16/-1，其余点近零，仍 en=2。固件把任一相单次绝对值 ≥50 mA 作为通流。 | 已有停机噪声、仅 U 越线或单点异常均不能给反向许可；V/W 的多组新样本均有离开各自零流带的证据才可继续。极性和绝对增益另按实物对照验收。 |

上述时序和噪声项为主机复现。22:16 的采样分布、故障快照与失去回调时的通电关断进展已确认；本次没有烧录或发送实板命令。个人复盘留至工程版本收口。[定向回放源码](../logs/host/PR60-vwtest-221604/vw_transition_review.c) · [时序与零流回放输出](../logs/host/PR60-vwtest-221604/transitions.txt) · [停机参考原始串口](../logs/serial/20261202-200402-368-COM3-e858b986/wire.jsonl)

### 21:57 VWTEST Release 主机复验（2026-12-02）

分支 feature/pr60-openloop-drag，HEAD 33317df8c572142d6a13229877450073309612b3，工作树含未提交改动。已复算 HEX 0A0396443A448437C4AE1D9C86F400BC099560118FF308CED93746E3C5392F32、ELF 6A3A69C72ECF87B7880D4D5324B0D7061C84EF24BB781D4B4A08B5DDEEA848A2。归档与本地 Release ELF 哈希一致，map 含 app_vw_probe，ELF 尺寸为 text/data/bss 36756/104/5608 B。本轮未上板，实际板上哈希仍未知。[归档](../artifacts/PR60-vwtest-release-20261202-215746/BUILD.txt) · [复验用例](../logs/host/PR60-vwtest-215746/vw_host_review.c) · [完整主机输出](../logs/host/PR60-vwtest-215746/host-output.txt)

| 已约定行为 | 独立回放结果 | 后续验收 |
|---|---|---|
| 正常固定矢量及截止 | 联编现源码原套件 215/0。另用 20 拍/ms、每段 400 拍，正段第 399 拍仍使能，第 400 拍清 MOE；负段亦持续 400 拍，最终 en=2、MOE=0。 | 回归正常轨迹及可重复查询。该时间来自主机时基，台源 1 A 只限制母线。 |
| 停止和超时优先 | 置 MOE 后暂停 PWM 回调 80 ms，时钟和主循环照常运行，发送并处理 0 后模拟 MOE 仍为 1。 | 回调停顿期间由仍运行的路径关断，恢复回调不能续跑。说明关断延迟的依据与覆盖工况。 |
| 失效请求消费，回零后方可反向 | 正段 400 拍全部无新样本、回零时出现下轨削顶或 55 ms 超龄再恢复，三种路径均出现第二次使能。另在连续三次零流后让反向提交拍的 Iv/Iw 为 +1216/−1216 mA，仍 en=2。 | 任一失效锁存到试次结束，关断并取消余段。反向实际使能拍复核回零与样本。异常恢复后须新请求。 |
| 只有完整试验命令能启用 | 主机送入带多余前缀的 XVWTEST 加回车，仍 en=1。Release 的请求入口另在初始化段记录前已发布 active/ARM_POS，中断可见半初始化的试次。 | 错行 en=0。试次准备好后一次提交，停止优先；旧命令和旧查询回归。 |
| 结果可追溯 | 旧 OC_V id=1 后在 VWTEST 产生新 OC_W，当前停机原因为 W，历史仍为 id=1 的 V。两段四个槽位均在相对第 2–5 拍填完。另喂入前 20 拍零流、后 380 拍稳定非零的新样本，平台记录为 0/4。 | 新一次试验的首个真实 OC 应更新 id。取样应覆盖可判向的稳定段，用后段才离开噪声带的输入验收。 |

独立定向回放共 12 个断言，3 个通过、9 个失败，退出码 1。台架保持停机。个人掌握在版本收口时复述通电时限的时钟依赖、反向许可与激励样本归属。

## 图纸纠正与通道对照

依据用户重新核对的 P1.1 原理图第 1 页，AMP_IV 接 U1 第 13 脚 PA5，第 14 脚 PA6 标记 NC。上一版据二手图纸摘要给出的 PA6 结论有误。CubeMX 的 PA5.Signal=ADC2_IN13、ADC2 注入 Rank 1=ADC_CHANNEL_13 与生成代码一致。当前软件以 ADC2 注入 Rank 1 作为 raw 的第 2 项。继续沿用 PA5，实板相别由定向通流核实。[IOC](../cubemx/Torsor_Board/Torsor_Board.ioc#L146) · [ADC2 初始化](../cubemx/Torsor_Board/Src/adc.c#L152) · [V 相读样](../board/board_current.c#L449)

| 驱动相（正向为板端流入电机） | TIM1 输出 | 图纸和当前注入组 rank 1 | 软件读取 / JEOC 位 | 实测相别、极性、增益 |
|---|---|---|---|---|
| U | CH3/3N，PA10/PB15 | AMP_IU → PB0 / ADC3_IN12 | raw 第 1 项 / bit2 | 待测 |
| V | CH2/2N，PA9/PB14 | AMP_IV → PA5 / ADC2_IN13 | raw 第 2 项 / bit1 | 待测 |
| W | CH1/1N，PA8/PB13 | AMP_IW → PB12 / ADC1_IN11 | raw 第 3 项 / bit0 | 待测 |

### V 相配置依据、固件身份与停机基线

| 步骤 | 本轮依据和判定 |
|---|---|
| 走线 | 实板版次不明或通流响应异常时，再断开 22 V 和烧录器 3.3 V，待放电后核查 AMP_IV 到 PA5/PA6 的走线，记录测点、串联器件位置及 Ω/OL。 |
| ADC 配置 | P1.1 图纸与当前工程均指向 PA5 / ADC2_IN13、注入 Rank 1。走线实测吻合后登记为本板确认；读数同时指向两脚、两脚均不通或与图纸冲突时，先复核板版、U1 脚号方向和测点。确认差异后由 Codex 列出具体 CubeMX 字段和依据，由用户调整。 |
| 固件身份 | 12-01 历史回包的实际烧录件未知。12-02 本板两次 SWD 读回的版本依据见下表。 |
| 下一组状态 | 用户确认恢复 22 V 且保持停机后，Codex 已直接完成 COM3 停机查询。读数与外部供电证据分别登记，见本轮直采表。 |

### 2026-12-02 烧录、读回与 COM3 关联

| 本机时间 | 操作与可观察结果 |
|---|---|
| 17:44 | J-Link 69606085，SWD 1 MHz，VTref=3.320 V。目标 IDCODE=0x20036469，Flash=128 KiB，UID 三字为 0022003C / 4331500E / 20323059。烧录前 TIM1_BDTR=0x02002000（MOE=0）。[识别记录](../logs/flash/PR60-163421-20261202-174427-329914/identify.log) |
| 17:45:31 | 写入 16:34 归档 HEX，SHA-256 为 `4A8F5224F26C4B24612B2C6E11373A85F16A37AFA6682481609DDBCB81FC9951`。J-Link 两段 VerifyBin 均成功，独立读回有效数据 472 + 37100 = 37572 字节，全部匹配。校验完毕后用户接手烧录与复位。此前历史串口记录继续保留原有版本状态。[Verify](../logs/flash/PR60-163421-20261202-174427-329914/verify.json) · [烧录原始日志](../logs/flash/PR60-163421-20261202-174427-329914/program.log) |
| 17:47 | 收到 GDB 断开日志后，COM3 成功打开并仅发送一次 `3F`。4 秒窗口内 RX=0 B，无可配对的 STATUS / I_OBS。[原始收发](../logs/serial/20261202-174736-876-COM3-73cd64da/wire.jsonl) · [解析](../logs/serial/20261202-174736-876-COM3-73cd64da/report.json) |
| 17:48 | 对同一 UID 只读复查。0x0800406C 为 0xB142B098，与用户的 GDB 日志一致。16:34 HEX 在此为 0x4D1270E0，其有效区共 33875 字节与板上不同。对本地 CubeIDE Release ELF 的 33556 个可加载节字节逐一比对，全部相同。段内另有 8 个不同的对齐填充字节。SWD 观察时 S_HALT=1，TIM1.MOE=0。[SWD 读回](../logs/flash/PR60-163421-20261202-174427-329914/after-gdb.json) · [Release 比对](../logs/flash/PR60-163421-20261202-174427-329914/release-comparison.json) |
| 17:55、17:56 | 用户报告已运行后，COM3 先后打开成功，每次只发送 `0x3F`，分别等待 4 秒、8 秒，均收到 0 字节。当前运行版本、停机回包与三相电流尚待关联。[4 秒原始收发](../logs/serial/20261202-175551-379-COM3-207a014f/wire.jsonl) · [8 秒原始收发](../logs/serial/20261202-175654-523-COM3-3c6057d1/wire.jsonl) |
| 18:49 | 尝试纯接收时，Windows 拒绝打开 COM3（`UnauthorizedAccessException`）。本次未打开端口，TX/RX 均为 0。待释放端口后继续通过串口采集。[原始记录](../logs/serial/20261202-184949-581-COM3-3e4191d5/wire.jsonl) |
| 18:50 | 用户释放 COM3 后成功打开端口，仅发 `0x3F` 一次，5 秒内 RX=0 B。端口访问已恢复，仍无 STATUS / I_OBS。[原始收发](../logs/serial/20261202-185049-081-COM3-6cab05ef/wire.jsonl) |
| 18:51–18:54 | 在 115200、8N1 下纯接收 180 秒，TX=0、RX=0，正常结束并释放端口。窗口内的人工复位时刻待确认。[监听记录](../logs/serial/20261202-185128-540-COM3-cda3bf19/wire.jsonl) |
| 用户随后重新烧录（日志无时刻） | 用户的 J-Link GDB Server V9.78 日志逐段报 `Verified OK`，七段共 33556 字节。七段地址及长度、Reset_Handler=0x08003DCC 和 main 内 0x080039C6 的指令均与本地 CubeIDE Release ELF 一致。启动 CPU 后在该地址命中断点，位置早于 USART1 和应用初始化。随后 GDB 断开，日志未给出 CPU 此后继续执行的证据。登记为 Release 下载校验通过，应用运行和停机回包待证。此条依据为用户日志与本地 ELF 离线核对。 |

当前 Release 调试配置会下载 `Release/Torsor_Board.elf`。用户负责烧录、复位及调试操作，Codex 仅通过 COM3 采集和判读。17:45 的 Verify 对应该次烧录，17:48 的版本判定对应当次读回。用户随后报告已运行。端口已恢复，仍待目标板启动输出或停机查询回包。最近的串口日志尚不能与实际运行版本关联。[调试下载配置](<../cubemx/Torsor_Board/Torsor_Board Release.launch#L33>)

### 复位后无串口输出 · 主循环运行指示

用户再次手动复位后仍未见串口报文。Codex 离线核对当前 CubeIDE Release 指令清单，`main` 从 0x080039C6 调用 HAL_Init，依次初始化时钟、GPIO、USB、ADC1/2/3、TIM1、USART1 及应用，随后循环调用 Poll。USART1 为 PB6/TX、PB7/RX、115200 8N1。首条 `idle cal=WAIT` 在应用初始化末尾入队，实际发送依赖主循环。ADC 硬件校准或注入启动失败可在发报前进入 Error_Handler，零偏迟迟未 READY 本身不拦截首条消息或查询。主机从工作树重编命令回归 165/165，包括查询及发送重试。复位后实板停在哪一步仍待观测。[Release 启动反汇编](../cubemx/Torsor_Board/Release/Torsor_Board.list#L5529) · [应用初始化](app_openloop_drag.c#L1044) · [ADC 错误路径](../board/board_current.c#L379)

**Cursor 同一项改动**　复用 PA4 的 LED 推挽输出及现有初始化高电平。在 main 的 USER CODE BEGIN 2、应用初始化之前写低，作为已走过生成外设初始化的电平标记。每次主循环完成应用 Poll 后，用 HAL_GetTick 的无符号毫秒差分，在经过 500 ms 时翻转一次。翻转频率与校零状态、串口有没有收到字节无关。GPIO 和外设静态配置沿用当前工程。当前资料只证实初始电平，亮灭极性待观察。[PA4 配置](../cubemx/Torsor_Board/Torsor_Board.ioc#L138) · [初始电平](../cubemx/Torsor_Board/Src/gpio.c#L53)

**验收与后续**　Cursor 构建用户实际下载的 Release，交回制品、SHA-256 和查询回归。用户烧录并复位、保持停机。工程验收分两项登记：LED 是否连续多个周期每秒亮灭一轮，以及 COM3 是否取得同 id 的 STATUS/I_OBS、moe=0。仅 LED 有节律时，将问题缩小到串口收发路径。灯固定时仍需区分早期初始化、主循环进度、毫秒时基及 LED 本身。个人掌握留到版本复盘，说明主循环心跳能证明哪些代码已执行，以及中断心跳为何不能说明 Poll 正常。本次心跳与停机查询的功能验收均已通过，实际烧录件哈希待关联。

**本轮实板结果（19:51–19:53）**　用户确认 LED 正常显示心跳。Codex 对 COM3 连续三次各发一个 `0x3F`，从三份 wire.jsonl 重组出同 id 的 STATUS/I_OBS，各 281 B。三次均为 IDLE、moe=0、stop=NONE、cal=WAIT，raw、off_mCnt 和 I_mA 都为 0/0/0。按本版代码，校零未完成时三相显示电流置零。仅第一组读到全新的三路零码，后两组沿用上一组值。三组 sameTrig 均为 0。

| id | upd / jeoc | 判读与原始记录 |
|---:|---|---|
| 1501408 | 1 / 0x07 | 三路齐套，原始码均在下轨。[原始回包](../logs/serial/20261202-195146-990-COM3-6b81dd3d/wire.jsonl) |
| 3143997 | 0 / 0x00 | 本次未更新。[原始回包](../logs/serial/20261202-195308-974-COM3-4f56abe8/wire.jsonl) |
| 3270387 | 0 / 0x04 | 读取时仅 U 路 JEOC 置位，整组三元值保留。[原始回包](../logs/serial/20261202-195315-270-COM3-6cd05027/wire.jsonl) |

本地 PA4 心跳 Release HEX 实算 SHA-256 为 `90D907F4EF36BFB4E0F25C8312B2B117E08BF2A10D1A545ACFF8B5EF48C160D4`。本次串口协议没有镜像标识，日志中的 local_sha256 来自本机 Debug 目录。用户随后报告母线为 22 V，未记录母线切换时刻。实际烧录件哈希和模拟前端各电源轨仍待独立核对。[心跳制品](../artifacts/PR60-pa4-heartbeat-release-20261202-192109/REPORT.md)

### 心跳固件 · 母线 22 V 确认后的停机复查

供电依据为用户报告的 22 V。19:59–20:04，Codex 仅发送查询字节 `0x3F`，从 11 份原始记录各重组一对同 id 的 STATUS / I_OBS。11 对均为 IDLE、moe=0、cal=READY、stop=NONE、ocSnap=0。与 19:51–19:53 的 WAIT 和零码对照，校零已完成，U/V/W 锁存零偏分别为 2055.649、2047.050、2051.215 码。之前停机基线为 2055.159、2046.638、2051.099 码，逐相相差 +0.490、+0.412、+0.116 码。校零恢复的准确时间与先前零码的原因均未定位。

| 齐套新样本 id | raw U/V/W（码） | I_mA U/V/W | 原始记录 |
|---:|---|---|---|
| 13646852 | 2059/2050/2054 | 26/23/22 | [收发](../logs/serial/20261202-200153-055-COM3-1866954c/wire.jsonl) |
| 13754894 | 2057/2053/2054 | 10/47/22 | [收发](../logs/serial/20261202-200158-514-COM3-59e7ff79/wire.jsonl) |
| 16237694 | 2043/2045/2051 | -101/-16/-1 | [收发](../logs/serial/20261202-200402-368-COM3-e858b986/wire.jsonl) |
| 16348914 | 2060/2046/2054 | 34/-8/22 | [收发](../logs/serial/20261202-200407-911-COM3-97102d20/wire.jsonl) |

上表 4 组均为 upd=1、jeoc=0x07。另 7 组 upd=0，只作保留值记录：[11020781](../logs/serial/20261202-195942-065-COM3-59a141ef/wire.jsonl)、[13540069](../logs/serial/20261202-200147-728-COM3-5ed2efce/wire.jsonl)、[13857971](../logs/serial/20261202-200203-681-COM3-e3dfc69a/wire.jsonl)、[15811849](../logs/serial/20261202-200341-219-COM3-a314f172/wire.jsonl)、[15918913](../logs/serial/20261202-200346-554-COM3-25693574/wire.jsonl)、[16024333](../logs/serial/20261202-200351-811-COM3-ad1bd2ce/wire.jsonl)、[16130417](../logs/serial/20261202-200357-112-COM3-d1e93939/wire.jsonl)。按 off_mCnt 和 scale_uA=8000 逐相复算，11 组共 33 个显示值全部一致。4 组新样本的三相显示电流各自跨过零，支持停机零点恢复。所有 sameTrig=0，样本的 PWM 拍归属待单独验证。V/W 定向通流仍待用户确认接线、相线限流和允许工况。

## Cursor 首项交付与 Codex 验收

任务是直接构建当前工作树，保留强拖启停、校零与过流路径。现有观测足够，Cursor 回报本次未改源码。Codex 已查实一次查询的电流字段都来自同一份 s_query.obs；阶段、软件 MOE、峰值等另取，不能推广为整条 STATUS 同时采样。

| 入口 | 时机、输入/输出和单位 | 参数来源与失败表现 |
|---|---|---|
| [Board_Current_UpdateFromInjected](../board/board_current.c#L425) | TIM1 更新 ISR，用输出开关标志及三个 JEOC 决定是否读取三个 JDR1；输出 raw（count）和 upd。零流时积累 offset，随后换算 signed I（A）。 | 配置中点 2048±256 count，累计 2000 组；0.008 A/count 暂配。缺任一路则 upd=0，旧值保留。未校零时输出电流可为零。 |
| [Board_Current_PublishObs](../board/board_current.c#L224) / [TryCopyObs](../board/board_current.c#L571) | 判流后发布（OC 路径先清 MOE）。读者有界尝试取得一份序号一致的 raw、offset、换算值与有效标志。 | off_mCnt 是千分之一 count，scale_uA 为 µA/count，I_mA 为 mA。拷贝冲突返回失败供主循环重试；record_id 是发布编号。 |
| [App_CaptureQuerySnap / App_PollQueryPrint](app_openloop_drag.c#L467) | Poll 响应单个 ?，一次捕获后依次排入 STATUS、I_OBS；TX 满时下次 Poll 续打同一行。 | 两行的 id、raw、upd、有符号电流须一致。第二行给出逐相零偏、cal、jeoc、sameTrig。打印在后台；峰值只用于诊断。 |

| 证据 | 结果 |
|---|---|
| 版本 | feature/pr60-openloop-drag，HEAD 33317df8c572142d6a13229877450073309612b3，加未提交源码。[构建时工作树状态](../artifacts/PR60-current-validation-20261201-181052/git-status-porcelain.txt)。Codex 将[清单](../artifacts/PR60-current-validation-20261201-181052/source-snapshot.sha256.txt)中 15 项分别与存档及当前路径复算，全部一致。 |
| 目标构建 | Cursor 使用 CubeIDE GNU Tools 14.3.rel1，清 .obj 后执行 EIDE Debug 的 unify_builder -p build\Debug\builder.params，回传退出码 0。Codex 核对日志，43 C + 1 ASM，FLASH 36524 B，RAM 4992 B，成功生成 HEX。[构建日志](../artifacts/PR60-current-validation-20261201-181052/pr60_build.log) |
| 主机测试 | Cursor 用当前源码重编。Codex 复跑 firmware/tools 下两个 *_rebuild.exe：board_current_obs_test 为 20 passed / 0 failed，app_openloop_cmd_test 为 38 passed / 0 failed，退出码均为 0。 |
| 指定下载件 | [Torsor_Board.hex](../artifacts/PR60-current-validation-20261201-181052/Torsor_Board.hex) SHA-256 为 233ADFD464BA917BA811424C28855FB70C4849560DCD1E0991A697241A20433B。[ELF](../artifacts/PR60-current-validation-20261201-181052/Torsor_Board.elf) 为 A0FC79644B5B98153742EF485A4DA03205B06D612DC202A38CB2D5A7D27487E7。Codex 复算存档及 build/Debug 两处，各自一致。 |
| 实际板端关联 | 待用户填板号、日期、烧录文件 SHA-256、下载工具的 Verify 结果和本试次编号。沿用该编号保存原始串口和参考波形。此前开环成功所烧版本仍按[历史基线](PR60-baseline.md)登记。 |

## 用户台架操作

**先做零流，选定限流和参考方式后再做两相试验。** 整个试次保持同一电机和接线定义，正方向统一为“板端 → 电机”。换相线前停机、断电，待母线放电，再接下一组。

1. 下一次烧录时记录实际 HEX 和 Verify。本轮沿用板上固件，身份未知。让传感器和模拟链正常供电，电机静止，三路真实电流为零，保持 MOE=0，等待 cal=READY。USART1 115200，重复发单字节 `?`，每次收完两行再查询。建议取 10 组有效记录，保存每相的零点、raw−offset 的最小/最大值（count）及 I_mA 波动范围。cal=WAIT 查模拟供电、raw 与 JEOC。
2. **优先用现有相线端子。** 首组只接板 V、W 到相应电机引线，U 引线断开并绝缘，电机固定以限制运动。在已有功率台架的死区/独立关断与相线硬件限流已核实的条件下，用板上桥臂短时驱动。可用额定合适的非感性功率电阻串入相线，按静止、最高实际母线电压和允许相电流校核回路电阻及耗散；也可用已有的相线限流夹具。母线限流显示不能替代相线限流，软件 3 A 阈值仍依赖待验证的斜率。
3. **给相线电流定方向。** 单根 V 引线上用归零的 DC 电流探头，箭头朝电机；或串入已知阻值的分流器，用合适的差分测量跨接其两端，板侧为正端。正压降即 V 入，Iref=ΔV/R。只掌握压降符号时，也可先验相别与极性。普通接地示波器的地夹不可夹到开关相线上。[相线电流测法](https://www.tek.com/en/documents/application-note/power-analysis-pwm-motor-drives)
4. 本轮使用用户触发的一次性固定矢量序列。普通强拖的 ALIGN 为 0°，V/W 同占空，随后进入旋转矢量。21:57 版已交付入口和后台读回，实板触发须先关闭本卡主机复验表中的阻断项。具体台架步骤见下文“第一组 V/W 接线计划”。
5. **已有隔离恒流夹具时**，也可在功率桥隔离、传感器独立供电、MOE=0 下建立稳定直流：浮置限流源 + → V 传感器一次侧桥端 → V 端子 → 电机 → W 端子 → W 传感器一次侧桥端 → 源 −，第三支路开路。从零流校准完成后缓升，在夹具允许范围保持低电流平台再采集，归零后换线。使用前按实际可达接点确认整个串联回路及与桥的隔离。直接把外电源跨在两个电机端子上可能绕开两只传感器；板上 MOS 体二极管也不能作为约定回路。只有三相端子且桥关断时，不假设存在此夹具路径。
6. 第二组改接 **U 与 W，V 开路**，将探头或分流器移到 U 线。以相同方法取得 U 入 W 出的窗口。每组先写预测、采数、停机，再测一次零流；复测条件一致时结果应可重复。

| 试次 | 经独立方向核验的路径 | 控制层目标 Iu / Iv / Iw | 对应数据 |
|---|---|---|---|
| Z | 无电流，MOE=0 | 三路在各自零点噪声带 | 三批共 20 对查询，9 组有效；零码峰值待定位，详见下表 |
| VW | V 入、W 出，U 开路（方向须独立核对） | 近零 / 正 / 负 | P1.1 预测相对各自零偏 raw_v 下降、raw_w 上升。按当前源码预计串口 Iv 为负、Iw 为正。限流待核，尚无该路径通流记录。 |
| UW | U 入、W 出，V 开路 | 正 / 零 / 负；两工作相绝对值接近 | 待回传 |

每次由用户确认板版、接线、限流、独立方向或参考电流及其稳定时段，Codex 从 COM3 保存同 id 的原始 STATUS / I_OBS、采集时间和工况。实际烧录文件及 Verify 在下次烧录时关联。比较幅值需有独立的相线参考数值，并有足够平稳的测量窗口或可对时的参考波形。

## Z 试次 · 三批空闲态串口记录

来源为用户回传的三批板端串口日志。上电提示由 `cal=WAIT MOE=0` 转为 `cal=READY`。下列每次查询的 STATUS / I_OBS 均成对，id、raw、upd 和三相电流相符。前两批工况为 `stg=IDLE moe=0 stop=NONE ocSnap=0 fCmd=5.000Hz(elec) fNow=0.000Hz(elec) V=0.000V`。第三批的 fCmd 已设为 0.100 Hz，其余所列状态相同。`moe` 是软件输出标志。日志未附独立相线电流参考、板版及本次下载校验。

三相顺序为 U/V/W。所有行 `cal=1 sameTrig=0`，`off_mCnt=2055962/2047734/2053075`，`scale_uA=8000`。峰值取自 STATUS，为累计绝对峰值。

| id | upd | jeoc | raw（count） | I_mA（mA） | pkU/V/W（mA） |
|---:|---:|---|---|---|---|
| 31590 | 1 | 0x07 | 2056 / 2047 / 2050 | 0 / -5 / -24 | 168 / 178 / 192 |
| 47406 | 1 | 0x07 | 2053 / 2055 / 2053 | -23 / 58 / 0 | 168 / 186 / 192 |
| 62648 | 1 | 0x07 | 2061 / 2054 / 2057 | 40 / 50 / 31 | 168 / 186 / 192 |
| 78341 | 0 | 0x00 | 2056 / 2037 / 2057 | 0 / -85 / 31 | 168 / 189 / 192 |
| 94199 | 0 | 0x00 | 2054 / 2047 / 2045 | -15 / -5 / -64 | 168 / 189 / 192 |
| 108234 | 1 | 0x07 | 2051 / 2035 / 2059 | -39 / -101 / 47 | 183 / 189 / 192 |
| 120301 | 0 | 0x00 | 2058 / 2047 / 2052 | 16 / -5 / -8 | 183 / 189 / 192 |
| 131098 | 1 | 0x07 | 2053 / 2047 / 2046 | -23 / -5 / -56 | 183 / 189 / 192 |
| 142399 | 0 | 0x00 | 2056 / 2047 / 2053 | 0 / -5 / 0 | 183 / 189 / 192 |
| 156345 | 0 | 0x00 | 2048 / 2056 / 2056 | -63 / 66 / 23 | 183 / 189 / 192 |
| 8426510 | 1 | 0x07 | 2060 / 2042 / 2055 | 32 / -45 / 15 | 239 / 250 / 248 |
| 8616905 | 0 | 0x00 | 2053 / 2044 / 2057 | -23 / -29 / 31 | 239 / 250 / 248 |
| 8657712 | 1 | 0x07 | 2045 / 2054 / 2050 | -87 / 50 / -24 | 239 / 250 / 248 |
| 8766224 | 1 | 0x07 | 2064 / 2049 / 2061 | 64 / 10 / 63 | 239 / 250 / 248 |
| 8775555 | 0 | 0x00 | 2070 / 2043 / 2061 | 112 / -37 / 63 | 239 / 250 / 248 |
| 11871996 | 1 | 0x07 | 2066 / 2051 / 2055 | 80 / 26 / 15 | 16447 / 16381 / 16424 |
| 12035223 | 0 | 0x00 | 2058 / 2043 / 2045 | 16 / -37 / -64 | 16447 / 16381 / 16424 |
| 12049291 | 0 | 0x00 | 2051 / 2043 / 2061 | -39 / -37 / 63 | 16447 / 16381 / 16424 |
| 12063095 | 0 | 0x00 | 2057 / 2052 / 2047 | 8 / 34 / -48 | 16447 / 16381 / 16424 |
| 12072243 | 0 | 0x00 | 2057 / 2054 / 2061 | 8 / 50 / 63 | 16447 / 16381 / 16424 |

三批的有效查询数依次为 5/10、3/5、1/5。合计 9 组 `cal=1 upd=1 jeoc=0x07` 纳入空闲态统计，11 组 `upd=0 jeoc=0x00` 保留先前的三相值。不同查询间经历多次发布，保留值可以不同。稀疏查询不能确定整个 PWM 周期序列的有效率或采样拍归属。

| 相 | offset（count） | 有效 raw 范围（count） | raw−offset（count，按打印零偏） | 软件估算电流范围（mA） |
|---|---:|---|---|---|
| U | 2055.962 | 2045…2066 | −10.962…+10.038 | −87…+80 |
| V | 2047.734 | 2035…2055 | −12.734…+7.266 | −101…+58 |
| W | 2053.075 | 2046…2061 | −7.075…+7.925 | −56…+63 |

按 `(raw−offset)×8 mA/count` 向零取整，三批电流显示值均可复算。上表仅描述 9 个有效查询快照的观测范围，尚不能用来界定稳定供电下的噪声上限。

频率设定已确认。HEX `46 30 2E 31 0D` 收到 `APP: fCmd set to 0.100 Hz (elec cmd, not measured rpm)`，后续 5 对查询均为 `fCmd=0.100Hz(elec)`、`fNow=0.000Hz(elec)`。此操作只在停机状态设置目标。[串口解析入口](app_openloop_drag.c#L738)

### U 相电机线与空闲态峰值

用户确认拔掉了 **U 相电机线**。U 开路符合 V/W 两相试验的接线准备，当前查询仍是 IDLE、软件 MOE=0、电压指令为零。尚无方向已知的 V/W 相线电流数据，本批归入 Z 观测。拔线相对两批查询的时刻、当时母线和模拟供电状态、USB 是否持续给 MCU 供电待确认。

上一批末次查询 id=8775555 的累计绝对峰值为 239/250/248 mA，本批首条 id=11871996 已为 16447/16381/16424 mA，随后四次查询保持该值。按本次零偏及 8 mA/count，逐相代入 raw=0 后向零取整，恰得上述三个峰值。在 12 位码域内逐相只有 0 码能得到各自的数值。按当前源码，这是各相曾触及零码的特征。STATUS 单独读取累计峰值，日志没有峰值发生时的 raw 三元组、时间和持续时间，不能确定三相是否同时触及零码，也不能据此认定物理相电流达到 16 A。[电流与绝对峰值更新](../board/board_current.c#L237)

输出关闭时程序仍更新已校零的电流及峰值；软件跳闸只在输出开启时判断，所以空闲态可见大峰值、stop=NONE、ocSnap=0。拔掉电机的一根功率线本身不等于断开三路传感器的模拟输出。[判流入口](app_openloop_drag.c#L331)

下一项是对齐操作与供电时间：查拔 U 线前后母线或传感器电源是否关过、当时 USB/调试器是否仍给 MCU 供电。若发生过模拟掉电，供电恢复后在零流、MOE=0 下重新校零并观察新一轮峰值。若模拟供电一直稳定，或在稳定供电下重新校零后峰值又跳到该值，先核对传感器共用供电、模拟输出与 VDDA/VREF+，再做带电流试验。保留现有记录，不通过启动来清除峰值。

### Z2 · 保持接线和供电，复位后复测（空闲设频对照完成）

用户回忆拔 U 线时“应该没有”关母线，传感器供电连续性尚无测量证据。保留上一轮事件，Z2 从 MCU 复位开始重新计峰。记录 U 线悬空绝缘、V/W 接线、母线/模拟链供电、USB 状态及操作时间。比较同一轮复位后的峰值，按这次校准的新零偏反算。

| 步骤 | 操作 | 预期与回传 |
|---|---|---|
| 1 | 电机静止、无外加电流，保持模拟供电稳定。打开串口，停用自动发送，HEX 发送、文本接收。只按 MCU RESET/NRST 一次。 | 保存启动提示 `idle cal=WAIT MOE=0` 和 `cal=READY`。 |
| 2 | 发送一个 `3F`，收齐两行。 | STATUS 为 IDLE、moe=0、cal=READY、stop=NONE、fCmd=5.000 Hz、fNow=0；I_OBS 的 id 与 STATUS 相同。保存完整原文、零偏和三个累计峰值，作为 Z2 第一对。 |
| 3 | 保持空闲，单次重复发 `3F`，收齐两行再发下一次，给每次回包加时间戳。 | `upd=1 jeoc=0x07` 计入新样本。保留 `upd=0` 的回包以跟踪峰值。本轮单独累计有效组数。检查数分钟后的峰值，尤其是与上次相近的约 10 分钟空闲窗口。 |
| 4 | 在初始空闲观察正常后，对照频率设定前后的查询：发送 `46 30 2E 31 0D`，收到回执再发 `3F`。 | 回执 `APP: fCmd set to 0.100 Hz (elec cmd, not measured rpm)`。查询 fCmd=0.100 Hz，仍为 IDLE、moe=0、fNow=0。 |

本段全程不启动。若峰值再次接近按本轮三相零偏反算的端点量值（约 16 A），或发现 raw 到达量程端点，保存最后正常与首个异常查询、时间、供电状态，再核对模拟链。

用户已回传步骤 1、2。启动依次报告 `idle cal=WAIT MOE=0` 和 `cal=READY`，随后 HEX `3F` 得到以下第一对回包。串口回传未附时间戳。

```text
APP: STATUS stg=IDLE moe=0 cal=READY stop=NONE ocSnap=0 fCmd=5.000Hz(elec) fNow=0.000Hz(elec) V=0.000V Iu=69mA Iv=-61mA Iw=-49mA pkU=221mA pkV=245mA pkW=230mA raw=2064/2039/2045 id=2248719 upd=0
APP: I_OBS id=2248719 raw=2064/2039/2045 off_mCnt=2055320/2046662/2051227 scale_uA=8000 I_mA=69/-61/-49 cal=1 upd=0 jeoc=0x00 sameTrig=0
```

步骤 3 新增以下 7 对空闲态查询。起始回包 id=2248719 与步骤 2 相同，只计一次。时间取串口工具显示的 STATUS 接收时间，早期记录未标时间。I_OBS 中间出现的时间戳为分段接收显示；拼接后各行的 off_mCnt 均为 2055320/2046662/2051227，scale_uA=8000。两行 id 与电流字段逐对相符。

| STATUS 接收时间 | id | upd | jeoc | raw U/V/W（count） | I U/V/W（mA） | 累计绝对峰值 U/V/W（mA） |
|---|---:|---:|---|---|---|---|
| — | 6479535 | 0 | 0x00 | 2061 / 2049 / 2060 | 45 / 18 / 70 | 226 / 245 / 265 |
| — | 7479162 | 1 | 0x07 | 2052 / 2062 / 2047 | -26 / 122 / -33 | 226 / 245 / 265 |
| 21:32:30.747 | 8142498 | 1 | 0x07 | 2057 / 2036 / 2057 | 13 / -85 / 46 | 226 / 245 / 265 |
| 21:36:05.823 | 12450711 | 0 | 0x00 | 2061 / 2047 / 2052 | 45 / 2 / 6 | 242 / 245 / 270 |
| 21:36:12.455 | 12583541 | 0 | 0x00 | 2056 / 2052 / 2050 | 5 / 42 / -9 | 242 / 245 / 270 |
| 21:36:18.991 | 12714447 | 0 | 0x00 | 2054 / 2053 / 2037 | -10 / 50 / -113 | 242 / 245 / 270 |
| 21:36:21.318 | 12761046 | 1 | 0x07 | 2051 / 2047 / 2039 | -34 / 2 / -97 | 242 / 245 / 270 |

截至 id=12761046，Z2 累计 8 对独立查询，3 对新样本（id=7479162、8142498、12761046），5 对保留值。各次查询均为 IDLE、moe=0、cal=READY、stop=NONE、fCmd=5.000 Hz、fNow=0.000 Hz、sameTrig=0。最后一次累计峰值为 242/245/270 mA，本次观察截至该查询未复现上轮的约 16 A 跳变。带时间戳部分直接覆盖 3 分 50.571 秒；按每次 TIM1 更新发布一条记录及设计频率 20 kHz 估算，末次查询距初始化约 10 分 38 秒。上述信息不能确定上轮异常来源或 ADC 的采样拍归属。

### 第 4 步 · 设频前后对照

下表取 STATUS 的串口接收时间；I_OBS 在两次查询中均分段显示，按 id 拼接后，零偏同为 2055320/2046662/2051227 mCnt，scale_uA=8000。设定命令为 HEX `46 30 2E 31 0D`。

| 时间 | 操作及结果 | id | raw U/V/W（count） | I U/V/W（mA） | pkU/V/W（mA） |
|---|---|---:|---|---|---|
| 21:39:26.369 | `3F`，fCmd=5.000 Hz | 16467281 | 2057 / 2041 / 2045 | 13 / −45 / −49 | 274 / 245 / 270 |
| 21:39:42.708 | 收到 `APP: fCmd set to 0.100 Hz (elec cmd, not measured rpm)` | — | — | — | — |
| 21:39:46.846 | `3F`，fCmd=0.100 Hz | 16877399 | 2057 / 2054 / 2056 | 13 / 58 / 38 | 274 / 245 / 270 |

两次查询都显示 IDLE、moe=0、cal=READY、stop=NONE、ocSnap=0、fNow=0.000 Hz、V=0.000 V。两份 I_OBS 均为 upd=0、jeoc=0x00、sameTrig=0，未计入新样本。相邻两次查询的接收时间相隔 20.477 秒，其间累计峰值完全一致。与 21:36:21.318 相比，U 相峰值从 242 增至 274 mA 的变化已出现在命令前。此次空闲设频已验证，未复现约 16 A 峰值；上轮异常来源、带电流的相别/极性/增益及 PWM 拍归属仍待核验。

Z2 空闲设频对照阶段合计 10 对独立查询（9 对设频前、1 对设频后），3 对为新样本、7 对为保留值。下一步保持输出关闭，确认 V/W 接线、台架相线限流及独立方向参考，再定通流操作。

### 第 5 步 · V/W 接线与现有台架

用户回传 U 相电机线悬空绝缘，板 V、W 端子各接电机；母线实测 22 V，台式电源的输出限流设定为 1 A，现场暂未观测相线电流。Z2 最近一次板端回包为 IDLE、moe=0。此步仅登记台架，未执行 VW 通流。

PWM 续流期间，绕组电流可在桥臂与绕组中流动，电源端的 1 A 设定不能给出相线电流的上限、方向或实测幅值。V/W 两线接通、U 开路可约束两线电流大小相近且方向相反，仍需独立辨认哪根线的电流流入电机。可先用已知方向的受控路径或独立压降符号验相别和极性；绝对增益另需相线数值参考。

用户随后确认现场只有万用表，并决定跳过绕组电阻测量。三相空载启动采样安排见下文，VW 定向通流仍待实测。

### 22 V 关电对照 · 空闲态复现近零码与约 16 A 峰值

按本次约定的关电前后顺序登记。三次 STATUS 均为 IDLE、moe=0、cal=READY、stop=NONE、ocSnap=0、fCmd=0.100 Hz、fNow=0.000 Hz、V=0.000 V。I_OBS 与对应 STATUS 的 id、raw、upd 和电流一致，off_mCnt 保持 2055320/2046662/2051227，scale_uA=8000，sameTrig=0。时间为串口接收时间；电源开关的准确操作时刻、母线衰减及传感器供电波形未随附。

| 时间 | id | upd / jeoc | raw U/V/W（count） | I U/V/W（mA） | 累计绝对峰值 U/V/W（mA） |
|---|---:|---|---|---|---|
| 22:06:08.544 | 48562765 | 0 / 0x00 | 2054 / 2047 / 2047 | -10 / 2 / -33 | 274 / 261 / 270 |
| 22:06:35.277 | 49098431 | 0 / 0x00 | 0 / 0 / 0 | -16442 / -16373 / -16409 | 16442 / 16373 / 16409 |
| 22:06:36.773 | 49128414 | 1 / 0x07 | 0 / 1 / 0 | -16442 / -16365 / -16409 | 16442 / 16373 / 16409 |

22:06:35.277 的全零读数是此前一次读数的保留值。22:06:36.773 的 0/1/0 是一次新读出的齐套结果。由近零码减去原零偏再乘 8 mA/count，可复算全部显示值；V 相为 1 count 时，显示值较零码高 8 mA。累计峰值仍保留三相零码所对应的绝对值。该组复现了掉电对照预期的数值特征；采样齐套与零偏已校准并不能证明模拟链当时可测电流。此记录不作为真实过流、V/W 方向、增益或 PWM 同拍的证据。上轮 Z 的同类峰值缺少对应的电源操作时间记录，历史原因仍待定。

### 22 V 恢复供电对照

本表按恢复供电后的查询 id 去重。八次独立查询均为 IDLE、moe=0、cal=READY、stop=NONE、ocSnap=0、fCmd=0.100 Hz、fNow=0.000 Hz、V=0.000 V。off_mCnt 仍为 2055320/2046662/2051227，scale_uA=8000，sameTrig=0。下表为串口接收时间，实际恢复供电的开关时刻未提供。

| 时间 | id | upd / jeoc | raw U/V/W（count） | I U/V/W（mA） | 累计绝对峰值 U/V/W（mA） |
|---|---:|---|---|---|---|
| 22:11:49.737 | 55399220 | 1 / 0x07 | 2048 / 2045 / 2045 | -58 / -13 / -49 | 16442 / 16373 / 16409 |
| 22:11:52.459 | 55453765 | 0 / 0x00 | 2051 / 2039 / 2051 | -34 / -61 / -1 | 16442 / 16373 / 16409 |
| 22:15:24.956 | 59711009 | 0 / 0x00 | 2048 / 2050 / 2055 | -58 / 26 / 30 | 16442 / 16373 / 16409 |
| 22:18:46.517 | 63748237 | 0 / 0x00 | 2063 / 2055 / 2045 | 61 / 66 / -49 | 16442 / 16373 / 16409 |
| 22:18:46.663 | 63751157 | 0 / 0x00 | 2059 / 2050 / 2052 | 29 / 26 / 6 | 16442 / 16373 / 16409 |
| 22:18:46.818 | 63754250 | 1 / 0x07 | 2051 / 2044 / 2043 | -34 / -21 / -65 | 16442 / 16373 / 16409 |
| 22:18:46.932 | 63756535 | 0 / 0x00 | 2055 / 2053 / 2055 | -2 / 50 / 30 | 16442 / 16373 / 16409 |
| 22:18:47.052 | 63758947 | 0 / 0x00 | 2063 / 2047 / 2052 | 61 / 2 / 6 | 16442 / 16373 / 16409 |

id=55399220 与 63754250 均为 upd=1、jeoc=0x07，三相原始码都已回到本次零偏附近。其余六对为保留值。八次查询的累计峰值相同。恢复供电后的两组新样本已收齐，本项通过。

### 2.500 Hz 开环启动 · 两次 RUN 电流反馈

2026-12-01 板端串口。22:41:13.581 上电提示 cal=WAIT，22:41:13.770 转为 READY。设频成功后，22:41:31.893 收到 START align，Vmax=0.250 V。22:41:32.282 进入 RAMP，22:41:33.787 进入 RUN。用户实机确认本次启动前 U 已接回，三相接全，电机正常空载转动。2.500 Hz 为电频率指令，实际转速未测。板上所烧文件待关联。

| STATUS 接收时间 | id | 阶段 / moe | fNow / V（指令） | raw U/V/W（count） | off_mCnt U/V/W | I_mA U/V/W | pkU/V/W（mA） |
|---|---:|---|---|---|---|---|---|
| 22:41:39.269 | 515396 | RUN / 1 | 2.500 Hz / 0.250 V | 2112 / 2107 / 1955 | 2055159 / 2046638 / 2051099 | 454 / 482 / -768 | 1065 / 1005 / 1056 |
| 23:02:43.282 | 25839492 | RUN / 1 | 2.500 Hz / 0.250 V | 2025 / 2127 / 1987 | 2055159 / 2046638 / 2051099 | -241 / 642 / -512 | 1073 / 981 / 1023 |

首轮同次 STATUS 和 I_OBS 的 id、raw、upd 和三相电流一致。cal=1、upd=1、jeoc=0x07、sameTrig=0，STATUS 为 stop=NONE、ocSnap=0。raw 减去本次零偏得到 +56.841 / +60.362 / −96.099 count。按 scale_uA=8000 换算后与串口显示相符。三路显示电流之和为 +168 mA，保留为单点残差，待多组齐套样本复查。相别、绝对极性、增益及 PWM 拍归属待验证，个人独立复述待登记。

22:41:47.260 固件报告 `APP: STOP reason=TIMEOUT MOE=0`，与进入 RAMP 后约 15 s 的[超时逻辑](app_openloop_drag.c#L375)相符。22:41:48.054 对随后发出的 `30` 回复 `APP: already stopped; stop reason unchanged`。此试次以 TIMEOUT 收尾。

第二次单发 `31`。23:02:33.431 收到 START align，23:02:33.835 进入 RAMP，23:02:35.327 进入 RUN。本次收到一对 STATUS / I_OBS，id=25839492，raw、I_mA、upd 相符。cal=1、upd=1、jeoc=0x07、sameTrig=0、scale_uA=8000。查询时 stop=NONE、ocSnap=0。23:02:48.534 对 `30` 回复 `APP: STOP reason=CMD MOE=0`。日志开头 22:41:48.054 的回复属于前一轮。

两次 RUN 样本的三相显示电流和依次为 +168 mA 和 −111 mA，残差已变号。两次独立运行各有一组齐套新样本，空载运行中的采样更新与数值换算复核到此完成。追加同工况查询只用于分析残差分布。即使交换两相标签，三相和也完全相同。恢复 22 V 的停机基线通过后，将建立并独立核对 V 入 W 出、U 入 W 出两组受控电流的实际方向，逐相核对活动相与符号。有独立相线电流读数时再评估幅值误差。采样拍归属与实际烧录件关联另行补证。

### 本机 COM3 直采验收

2026-12-01，Codex 在本机枚举到 JLink CDC UART Port，COM3，PnP 标识 `USB\VID_1366&PID_0105&MI_00\8&1A48FCD4&0&0000`。23:26 首次打开遇到访问拒绝，TX/RX 均为零。用户在串口助手关闭端口后重试成功。每次查询只发 `3F`，两次均从原始字节复核到同 id 的 STATUS/I_OBS。下表时间为主机接收时间。

| 时间 | id | RX | upd / jeoc | raw U/V/W | I_mA U/V/W | 工况与文件 |
|---|---:|---:|---|---|---|---|
| 23:26:53.365 | 54901842 | 346 B | 1 / 0x07 | 0/0/0 | −16441/−16373/−16408 | 首次直接查询，三路新读数触及码域下限。[原始](../logs/serial/20261201-232652-839-COM3-db8ef010/wire.jsonl) · [解析](../logs/serial/20261201-232652-839-COM3-db8ef010/report.json) |
| 23:30:41.076 | 59466439 | 346 B | 0 / 0x00 | 0/0/0 | −16441/−16373/−16408 | 用户已确认 22 V 断电，烧录器提供 3.3 V。I_OBS 分两个接收块拼齐，本拍电流为保留值。[原始](../logs/serial/20261201-233040-569-COM3-c61a5fc2/wire.jsonl) · [解析](../logs/serial/20261201-233040-569-COM3-c61a5fc2/report.json) |

两次均为 STOPPED、moe=0、stop=CMD、cal=READY、sameTrig=0，off_mCnt=2055159/2046638/2051099，scale_uA=8000。供电证据独立登记：用户确认 22 V 关断、烧录器提供 3.3 V；两次采样时传感器及模拟链各电源轨均未核实。新样本 id=54901842 触及码域下限，id=59466439 沿用旧值。约 −16.4 A 来自零码减去已锁存零偏的换算。这两组只用于串口及工况对照，不凭 raw=0 判定模拟掉电、真实过流或更新零偏。独立运行的纯接收在约 36 s 后由主机 STOP 文件结束，TX/RX 均 0；随后成功重新打开 COM3 完成第二次请求。[主动停止](../logs/serial/20261201-232840-933-COM3-e48f81ff/wire.jsonl) · [首次访问拒绝](../logs/serial/20261201-232615-596-COM3-2563b3d7/report.json)

本机 build/Debug 与指定归档 HEX 的实算 SHA-256 同为 `233ADFD464BA917BA811424C28855FB70C4849560DCD1E0991A697241A20433B`。实际烧录件未知。串口接入工程验收通过。16 项离线回放另验分片、半行、乱码、缺行、错 id、超时及异常中断等，实板接入结论来自上表的真实往返。个人复述、独立方向及幅值和 PWM 拍归属继续按原项目登记。

### 22 V 恢复后的停机基线 · 本机 COM3 直采

用户确认 22 V 已恢复、保持停机，未施加相电流。Codex 对 COM3 逐次只发 0x3F，共 8 次。逐份回读 wire.jsonl，8 对 STATUS / I_OBS 均同 id、字段一致，均为 STOPPED、moe=0、stop=CMD、ocSnap=0、cal=READY、fNow=0、V=0。三路锁存零偏为 2055.159 / 2046.638 / 2051.099 count，scale_uA=8000，sameTrig=0。下表时间为主机接收时间。

| 时间 | id | upd / jeoc | raw U/V/W（count） | I_mA U/V/W | 证据 |
|---|---:|---|---|---|---|
| 23:49:30.146 | 82098651 | 0 / 0x00 | 2051/2055/2047 | -33/66/-32 | [原始](../logs/serial/20261201-234929-536-COM3-68437326/wire.jsonl) · [解析](../logs/serial/20261201-234929-536-COM3-68437326/report.json) |
| 23:51:02.519 | 83950068 | 1 / 0x07 | 2064/2045/2047 | 70/-13/-32 | [原始](../logs/serial/20261201-235102-007-COM3-b4ce48ce/wire.jsonl) · [解析](../logs/serial/20261201-235102-007-COM3-b4ce48ce/report.json) |
| 23:51:07.817 | 84056254 | 1 / 0x07 | 2049/2049/2049 | -49/18/-16 | [原始](../logs/serial/20261201-235107-307-COM3-5df7eeff/wire.jsonl) · [解析](../logs/serial/20261201-235107-307-COM3-5df7eeff/report.json) |
| 23:51:13.139 | 84162958 | 1 / 0x07 | 2054/2051/2054 | -9/34/23 | [原始](../logs/serial/20261201-235112-522-COM3-26dea7a5/wire.jsonl) · [解析](../logs/serial/20261201-235112-522-COM3-26dea7a5/report.json) |
| 23:51:18.350 | 84267293 | 0 / 0x00 | 2050/2050/2046 | -41/26/-40 | [原始](../logs/serial/20261201-235117-833-COM3-177f8299/wire.jsonl) · [解析](../logs/serial/20261201-235117-833-COM3-177f8299/report.json) |
| 23:51:23.541 | 84371334 | 1 / 0x07 | 2059/2040/2050 | 30/-53/-8 | [原始](../logs/serial/20261201-235123-018-COM3-02cdb3d2/wire.jsonl) · [解析](../logs/serial/20261201-235123-018-COM3-02cdb3d2/report.json) |
| 23:51:28.749 | 84475779 | 0 / 0x00 | 2056/2054/2042 | 6/58/-72 | [原始](../logs/serial/20261201-235128-233-COM3-a93f9693/wire.jsonl) · [解析](../logs/serial/20261201-235128-233-COM3-a93f9693/report.json) |
| 23:51:33.926 | 84579522 | 1 / 0x07 | 2049/2048/2052 | -49/10/7 | [原始](../logs/serial/20261201-235133-419-COM3-7bc1a3e4/wire.jsonl) · [解析](../logs/serial/20261201-235133-419-COM3-7bc1a3e4/report.json) |

| 相 | 5 组新 raw 范围 / 均值（count） | 历史有电均值（count，约） | 新样本电流范围 / 均值（mA） |
|---|---|---|---|
| U | 2049～2064 / 2055.0 | 2054 | −49～+70 / −1.4 |
| V | 2040～2051 / 2046.6 | 2046 | −53～+34 / −0.8 |
| W | 2047～2054 / 2050.4 | 2050～2051 | −32～+23 / −5.2 |

**本批停机基线通过。** 统计仅使用 5 组 upd=1、jeoc=0x07 的新三元组。三个通道均回到各自零偏附近，去偏电流在零两侧波动。3 组保留值单列。与上文两组 22 V 关断对照相比，现有新样本的原始码已脱离下限。供电依据为用户对 22 V 母线的确认，模拟前端各电源轨未独立测量；历史累计峰值未用于本批判定。实际烧录版本未知，下次下载时关联文件哈希、源码状态和 Verify。

### 离线复验 · 从原始码到串口电流（2026-12-02）

Codex 用现有串口解析器从原始 `wire.jsonl` 重组上表 8 对停机回包及两次掉电对照，全部同 id。按每行自己的零偏和比例，逐相复算 `I_mA = trunc((1000 × raw − off_mCnt) × scale_uA / 1000000)`，30 个整数 mA 与回包逐个相等。22 V 恢复组为 5 组新样本、3 组保留值，掉电对照为 1 组齐套零码、1 组保留零码。计数换算只核对数字链。上述会话的实际烧录件均未知。[原始新样本](../logs/serial/20261201-235133-419-COM3-7bc1a3e4/wire.jsonl) · [原始保留值](../logs/serial/20261201-235128-233-COM3-a93f9693/wire.jsonl) · [解析器](../tools/pr60_serial_report.py)

在主机临时目录用 GCC 编译 16:34 工作树的 `board_current.c`，执行固件的 ADC 取值分支。以 HAL 桩提供各 ADC 的 Rank 1 码值和 JEOC 位，经 2000 组停机样本校得 U/V/W 零偏 2055/2046/2051 码，全程 `pwm_output_on=0`。以下为软件输入输出，进程退出码为 0。[ADC 读取与更新](../board/board_current.c#L425) · [观测发布](../board/board_current.c#L224) · [参数](app_config.h#L32)

| 给 HAL 的 Rank 1 输入或标志 | 实际取得的观测 |
|---|---|
| ADC3/U 保持零偏，ADC2/V 减 100 码，ADC1/W 加 100 码 | raw=2055/1946/2151，I_mA=0/−800/+800，upd=1、jeoc=0x07。对调偏移方向得到 0/+800/−800。 |
| 单独给 ADC3 加 100 码 | I_mA=+800/0/0。 |
| 全部输入均已改变，但 JEOC 掩码逐一设为 0x00 至 0x06 | 七次均无 JDR 读取，upd=0，raw 和 mA 完整保留上一组 V/W 值。所有用例 sameTrig=0。 |

实板判读时，先用独立方向选窗口，再分别比对 Δraw 和控制层符号。PWM 拍归属另以时序证据登记。

### 第一组 V/W 定向通流 · 图纸预测与当前代码

控制层以板端流入电机为正。以下均取同一新样本的各相 Δraw = raw − off_mCnt/1000（码）。按用户复核的 P1.1 方向，在 U 开路、V 入 W 出且电流显著高于零点波动的窗口，应逐层记录：

| 对象 | U | V | W |
|---|---|---|---|
| P1.1 预测的 Δraw | 处于零点噪声带 | 负，raw_v 下降 | 正，raw_w 上升 |
| 当前工作树 I_OBS / STATUS 的预期符号 | 近零 | 负 | 正 |
| 控制层约定的有符号电流 | 近零 | 正，流入电机 | 负，流出电机 |

[Board_Current_UpdateFromInjected](../board/board_current.c#L448) 按 ADC3/2/1 注入 rank 1 填 U/V/W，再对三相统一使用 `(raw−offset)×s_amp_per_count`。初始化传入正值 0.008 A/码，观测将 A 乘 1000 得 mA，STATUS 和 I_OBS 直接打印同份观测中的有符号数。该路径没有 V/W 的方向反转，开环强拖也没有电流 PI。若实测出现上表的原始码趋势，只能分别记下“原始方向与图纸吻合”和“当前输出符号与控制目标相反”。反向通流应使两活动相的 Δraw 反转。U 相方向另由独立通流验证。[配置传入](app_openloop_drag.c#L1047) · [发布换算值](../board/board_current.c#L236) · [两行查询](app_openloop_drag.c#L515)

**增益待标定。** 12 位 ADC 的标称幅值系数为 `K=Vref/(4096×传感器灵敏度×分压比)`，单位 A/码。CC6920SO-20A 的标称灵敏度为 0.100 V/A。以 Vref=3.3 V 和用户给出的含分压标称值约 0.0121 A/码回算，对应约 2/3 的等效分压比，此处未独立实测电阻比或本次 Vref。每 100 码偏移，当前程序报 0.800 A 幅值，图纸标称约 1.21 A。相对图纸标称，代码幅值约低 33.9%。实际增益须在方向已知且有独立相线电流参考的稳定窗口测量，多个电平用 ΔIref/Δraw 估斜率并分别报告符号和绝对值。[芯进 CC6920 数据手册](https://beewebsite.oss-cn-chengdu.aliyuncs.com/crosschip/cp/DS-CC6920.pdf) · [工程图纸核对记录](https://app.notion.com/p/41b4b0d9baad8108bdf0e8cea8981c8d)

软件 OC 比较各相估算电流的绝对值与 3.0 A，符号翻转本身不改变该判据，斜率差异会改变其对应的实际电流。0.008 A/码、3.0 A 及各相符号均按当前代码留存；下次受限通流再验证。停机查询只提供零点，本批工况无从测量带载斜率或方向。[软件判流](../board/board_current.c#L327) · [现有配置](app_config.h#L20)

### 第一组 V/W 接线计划 · 限流待落实

**当前实接（用户确认）**　原为板 U、V、W 三线直连。现仅拔下 U，V/W 仍直连电机，电源母线限流设为 1 A，V/W 回路没有串联相线限流元件。此次操作为停机查询。

**U 断开后的停机检查（20:25–20:28）**　COM3 仅发送四次 `0x3F`。四对同 id 回包均为 IDLE、moe=0、cal=READY、stop=NONE、ocSnap=0、sameTrig=0。逐对重放结果如下。

| id | upd / jeoc | raw U/V/W（码） | 本次读数 |
|---:|---|---|---|
| 41705407 | 0 / 0x04 | 0/0/0 | [保留值](../logs/serial/20261202-202513-683-COM3-a8a17b95/wire.jsonl) |
| 45028704 | 1 / 0x07 | 0/0/0 | [齐套新样本](../logs/serial/20261202-202759-647-COM3-c226dd89/wire.jsonl) |
| 45132137 | 0 / 0x00 | 0/0/0 | [保留值](../logs/serial/20261202-202804-819-COM3-5e70b554/wire.jsonl) |
| 45235622 | 1 / 0x07 | 0/0/0 | [齐套新样本](../logs/serial/20261202-202809-961-COM3-d068e733/wire.jsonl) |

用户事后确认拔 U 改线后忘记给 22 V 母线上电。本批四对回包归入母线未上电对照，模拟前端各电源轨未独立测量。两组齐套新样本均触及 ADC 下轨，另两组为保留值。此前锁存的零偏仍为 2055.649/2047.050/2051.215 码，按 8 mA/码从零码复算得到 −16445/−16376/−16409 mA。此处 READY 表示已有校零结果，这三个显示值只记录换算现象。恢复供电后的对照见下表。V/W 定向通流仍待相线限流及独立判向条件落实。

**U 仍开路，22 V 恢复后的停机复查（21:01–21:03）**　用户确认 22 V 已恢复。COM3 共发 10 次 `0x3F`，从原始数据重组 10 对同 id 的 STATUS / I_OBS。全部为 IDLE、moe=0、cal=READY、stop=NONE、ocSnap=0。与未上电批次相同，锁存零偏为 2055.649/2047.050/2051.215 码。以下 4 组为 upd=1、jeoc=0x07 的齐套新样本。

| id | raw U/V/W（码） | I_mA U/V/W | 收发证据 |
|---:|---|---|---|
| 86963474 | 2061/2050/2054 | 42/23/22 | [原始](../logs/serial/20261202-210252-317-COM3-ae158fac/wire.jsonl) |
| 87075556 | 2052/2046/2051 | -29/-8/-1 | [原始](../logs/serial/20261202-210257-914-COM3-aee581a4/wire.jsonl) |
| 87410782 | 2054/2046/2053 | -13/-8/14 | [原始](../logs/serial/20261202-210314-641-COM3-d6307440/wire.jsonl) |
| 87639186 | 2055/2052/2055 | -5/39/30 | [原始](../logs/serial/20261202-210325-990-COM3-0e335a5d/wire.jsonl) |

另 6 组为保留值：[85563193](../logs/serial/20261202-210142-395-COM3-f958578b/wire.jsonl)、[86736863](../logs/serial/20261202-210240-999-COM3-f7b7128d/wire.jsonl)、[86850165](../logs/serial/20261202-210246-666-COM3-a5a7f74f/wire.jsonl)、[87188679](../logs/serial/20261202-210303-522-COM3-248dac34/wire.jsonl)、[87299973](../logs/serial/20261202-210309-105-COM3-1d45a68a/wire.jsonl)、[87522427](../logs/serial/20261202-210320-200-COM3-36d4caf6/wire.jsonl)。10 组共 30 个 mA 显示值均与原始码及锁存零偏复算一致。新样本中 U 为 −29～+42 mA、V 为 −8～+39 mA、W 为 −1～+30 mA，三相原始码均回到各自零偏附近。pkU/V/W 仍为 16445/16376/16409 mA，与未上电时零码换算产生的累计峰值相同。U 开路停机回零通过；所有 sameTrig=0，带电流的相别、极性和增益另验。V/W 直连、电源母线限流 1 A 的接线条件未变，本次保持输出关闭。

用户确认台架只有 U/V/W 端子和现有电源，先前说明可用万用表。当前采用板上桥作激励的准备方案。普通串口采集由 Codex 负责；改线、确认限流和执行激励由用户负责。

1. 全部断电、母线放电后改线。U 线断开并绝缘，V 端经有明确相电流限制的支路接电机 V，W 端接电机 W，电机固定。若万用表具有适合预期电流的带保险直流电流档，断电串入 V 支路，板 V 接表的红色电流输入，COM 去电机。正读数表示 V 入，W 为唯一回流线。另一种判向方式是测已知串联电阻压降，红笔接板侧、黑笔接电机侧。电流档禁止跨接相端。
2. 提前核实相线限流与桥臂保护。现场 22 V 电源的 1 A 设置只约束母线电流；现有 3 A 软件跳闸依赖待验证的反馈。若用非感性功率电阻作被动限流，按母线最高电压和允许相电流校核 R 及耗散，并估算 0.250 V 试转指令下实际信号是否高于零流波动；若信号太小则本法不能判相。目前没有已核实的相线限流，也没有功率桥隔离断点及浮置限流源。维持停机，待用户确认适用的限流方式及驱动保护后再通流。直接把现有电源跨在 V/W 端子不能保证穿过两只板载传感器。
3. 用户烧录有固定矢量入口的制品并记录 Verify。相线限流、每段最长通电时间与实物判向方法落实后，由用户一次触发正向、清 MOE、回零、反向、清 MOE。Codex 在停机后经 COM3 查询并保存两段锁存的带载数据。当前工作树的 Foc_Openloop_SetFixed 和 Foc_Svpwm_Run 已在主机复算。按 0.250 V 矢量指令、24 V 调制基准、ARR=4250，在 +π/2 和 −π/2 时 CCR(U/V/W) 分别为 2125/2163/2087 和 2125/2087/2163；按 22 V 母线理想折算 V−W 为 +0.3934 和 −0.3934 V。端子实际电压、相电流与新固件通电时长待核实。只以稳定激励窗口内的三相新样本判向。落在已有零流噪声内、无明确的窗口归属或缺乏实物方向对照时记“未判定”。
4. 达到已定相电流上限、输出或运动异常、出现 OC、新码削顶、持续缺少齐套样本，或独立方向无法确定时结束本窗；异常时由用户立即关断，保留首次日志。正常取数后即停，确认 moe=0 再断电换线。先记录相别/极性，独立相线数值参考不足时幅值与增益待测。第二组改 U 入、W 出，V 开路。

本批 `?` 已含必要观测量。旧版启动缺口已在主机复现。2026-12-02，Cursor 首版交付，Codex 复算本地 HEX SHA-256 为 `33F669B3D15ACB5371459E77FB8FFB1C8D0737428295C8E07DCF59651A858BF7`。查询及启动命令回归 91/91、观测回归 20/20。独立联测显示，两入口在样本持续缺失整整一个 32 位毫秒周期后均误使能一次。另四种首检后失效的组合均拒绝、使能计数为零，但原过流快照全部丢失。首检另可因观察时刻早于新样本时间戳而误报 STALE。以上为首版复现。16:34 版通过四条规则的主机复验，个人复述待验。本轮为主机审查，板上固件仍未知，相线限流落实前实板仅作停机查询。[复现条件、代码与重验判据](PR60-current-start-guard.md)

## 判据、同步与阶段结果

| 项目 | 如何判读 | 本轮结果 |
|---|---|---|
| 样本接纳 | 两行同 id，cal=1、upd=1、jeoc=0x07；raw 未削顶。upd=0 的 raw 可能是旧值。 | Z 三批累计 9 组符合接纳条件，11 组为保留值。Z2 空闲设频对照 3 组符合接纳条件，另 7 组为保留值。关电对照另计 3 组，2 组保留、1 组新样本触及码域下限；均未纳入零流基线。恢复供电对照另计 2 组新样本和 6 组保留值，两组新样本均回到零偏附近。2.500 Hz RUN 另计 2 组新样本（id=515396、25839492，各来自一次启动）。本轮 22 V 恢复直采另计 5 组新样本、3 组保留值 |
| 相别及极性 | 逐相比较独立方向、Δraw 方向、当前固件符号和控制层目标，记录闲相是否落在零点带。 | V/W 图纸预测与当前正斜率换算存在符号差异，待实测。 |
| 幅值及增益 | 对每个工作相用同方向参考比较。I估(A)=(raw−off_mCnt/1000)×scale_uA/10⁶；保留实报 mA。报告单相有符号误差、相对误差以及两活动相电流和。先记参考不确定度、零点噪声、纹波和此次允许偏差。无数值参考只记方向结论；单点误差仅覆盖该工作点。要声明一段量程的增益，至少再用一个稳定幅值复测，按 ΔIref/Δraw 求 A/count。 | 当前 0.008 A/码，含分压图纸标称约 0.0121 A/码，待独立相线参考及板测 |
| 同步记录 | 当前设计 TIM1 中心对齐、ARR=4250、RCR=1、TRGO2=UPDATE；各注入组 rank 1、47.5 cycles、上升沿。jeoc=0x07 只说明读取时三路齐备，sameTrig 固定为 0。另存同一时基的 PWM/UPDATE 参考、三路转换完成时刻或可验证的延迟界限、ISR 取数及 CCR 实际生效窗口，标出拍 k / k−1、延迟/抖动（µs）、缺样/观察拍数。稀疏 ? 的 id 差无法给出缺拍率。用波形或有界时序解释每组三元值对应哪个激励。 | 原始波形 / 拍归属 / 适用工况：待测 |
| 个人掌握 | 先预测两组符号和闲相，再闭卷从 raw、off_mCnt、scale_uA 推到 mA，手算一行误差，并画 UPDATE(k)、转换完成及读样先后。 | 待用户复述 |

| 模块 | 先预测 | 故障定位 | 面试追问 |
|---|---|---|---|
| 映射与量值 | VW 换成 UW，哪一项应从正回到噪声带？ | V、W 同号，选哪个外部测点区分符号约定错误与板上采样反号？ | 三相和近零为何不能独立验收绝对增益？ |
| 观测与同步 | 若 jeoc=0x05，预计哪路缺、upd 和三个 raw 如何变化？ | id 增长但 raw 重复，哪条原始字段能识别旧样本？ | 同 id 与同一 PWM 触发分别需要什么证据？ |

闭环使用前由 Codex 汇总实测通道表、测试区间增益、采样拍归属和对应烧录件。用户完成独立复述后另行登记；下一项为受限的静止电流闭环阶跃。
