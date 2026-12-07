# PR60 强拖成功基线复盘提纲

2026-11-30，当前工作树。工程项 **空载开环起转已由用户实机确认**。个人项 **待独立复述**。从“收到 1”讲到桥臂，从“收到 0 或越限”讲回关断，再用当次证据说明每个结论能覆盖的范围。

## 一、先认清是哪次试验

| 要回答的问题 | 已有证据 | 仍待关联 |
|---|---|---|
| 电机做到了什么 | 11 月 27 日记录及用户确认：裸电机从静止经历 ALIGN → RAMP → RUN，同向转动。发 `0` 后实物停止，日志 `STOP reason=CMD MOE=0`。再发 `1` 可重新起转。 | 实际机械转速、负载能力、长时运行、闭环跟踪、电流精度均待测。 |
| 当次下发了什么 | `f2.5` 回显 2.500 Hz；`F5.0` 设定成功，同向且肉眼更快。此前另有 `STOP reason=TIMEOUT MOE=0` 记录。 | 保留命令、电机观察、寄存器读数各自的来源。STOP 文本中的 MOE=0 是代码固定文案。 |
| 参数从哪里来 | 工作树 `app_config.h` 为 Vdc 24 V，Vmax 0.25 V，默认 5 Hz，可设 0.1–50 Hz，对齐 0 rad / 400 ms，升频 1500 ms，时限 15000 ms，软件跳闸 3.0 A，换算暂配 0.008 A/count。 | 成功那次的实际母线、电源限流值、完整配置、板版/电机型号及端子接线照片待对应。22 V 母线、VREF+/VDDA 均 3.3 V 是此前 OC_U 那次测量。 |
| 哪个版本成功 | 当前分支 `feature/pr60-openloop-drag`，HEAD 和本地 origin 跟踪引用均为 `33317df8c572142d6a13229877450073309612b3`。手写源码、诊断、测试和说明存在未提交改动。 | 成功烧录的 HEX、下载校验和对应源码快照待确认。下次用下载文件 SHA-256、校验日志、板号及同次启动日志建立新关联。 |

板上记录和 11 月 27 日构建命令见[应用验收记录](README.md)。代码参数见[试转配置](app_config.h)。

### 同名 Debug 文件已有两个版本

路径均在 `firmware/cubemx/Torsor_Board/build/Debug/`。旧值保留于 11 月 27 日记录，新值于本轮直接读取文件计算。

| 依据 | Torsor_Board.hex SHA-256 | Torsor_Board.elf SHA-256 |
|---|---|---|
| 11-27 README，21:21 Cursor 全量构建 | `301F7FF93237324BC1A3890824A26BBD7A6D4A7B4BD6838E9173BA21D968B7C5` | `4CBB8C80EF44C2BDB6D34DB8392C8F661E5F35E5E35F64F24DEED6ABD057BF50` |
| 11-30 现存文件 | `233ADFD464BA917BA811424C28855FB70C4849560DCD1E0991A697241A20433B` | `A0FC79644B5B98153742EF485A4DA03205B06D612DC202A38CB2D5A7D27487E7` |

`unify_builder.log` 在 21:21:07 之后还有 22:08:35、22:16:38 两条构建成功记录，未记录输出哈希。主机命令链 `22 passed, 0 failed` 取自旧 README。**本轮仅复核源码、日志和哈希，构建、主机测试、烧录、上板均未执行。** 新构建前保留可取得的旧产物及工作树副本，另存新制品和构建参数；源文件指纹只能用于比对。

11-30 工作树 `firmware/{app,board,foc}` 共 19 个手写 .c/.h 文件指纹为 `D85D8ADCB4CED50DB166DD0D683FEF4631F009A5E273EF2E0C1EF366B447B6EE`。复核口径为按仓库相对路径（正斜杠、Ordinal）排序，每行“大写文件 SHA-256、两个空格、路径”，行间 LF、末尾无换行，取 UTF-8 字节的 SHA-256。范围不含 CubeMX、工具链和构建参数。

## 二、沿源码讲清一轮启动与停机

下表行号对应 11-30 工作树。Poll 是主循环，ISR 是 TIM1 更新中断。表中“现象”用于定位，须和该次日志或测量配对。

| 函数入口 | 调用时机，输入 → 输出（单位）及参数来源 | 失败时先看什么 |
|---|---|---|
| [App_OpenloopDrag_Init / Poll](app_openloop_drag.c#L863) | main.c 初始化外设后调用 Init 一次，循环调用 Poll。无形参，建立 IDLE、UART、ADC 校零与 PWM 回调；Poll 处理命令和事件。 | 上电 WAIT、无 READY 或无命令回显，先区分主循环与 TIM1 节拍。 |
| [Board_Current_Init / OffsetCal_Start](../board/board_current.c#L154) 与 [UpdateFromInjected](../board/board_current.c#L237) | Init 取配置斜率，校准并启动三 ADC 注入组。OffsetCal_Start 取 2000 组、2048±256 count。ISR 每拍传入输出软件标志，三路 JEOC 齐才读 raw，返回 upd；MOE 关时累计合格样本均值，之后以 (raw−offset)×斜率得 A。 | 近零码或缺路使 cal=WAIT；upd=0 时保留旧值。 |
| [Board_Pwm_Init / OnTim1UpdateIrq](../board/board_pwm.c#L48) | Init 装入 App_OnPwmIsr 回调，开 CCER 和更新中断，清 MOE。TIM1_UP_TIM16_IRQHandler 经 UIF/UIE 调回应用，每次回调推进一拍。 | 有 CCR 数据却无输出时查 BDTR.MOE / CCER；无更新时查 UIF、UIE、NVIC。 |
| [App_HandleCommands / App_FeedUartByte](app_openloop_drag.c#L738)、[ParseFreqLine / TrySetFreqTarget](app_openloop_drag.c#L143) | Poll 用 Board_UartRx_PollHw / GetByte 取 USART1 字节；F 行解析到 Hz，仅 IDLE/STOPPED 且输出关时设定。1/0 转 RequestStart/Stop，? 请求快照。 | F 命令拒绝看阶段和范围，漏 0 查 ORE、环缓、TX 与 RX 轮询间隔。 |
| [App_OpenloopDrag_RequestStart / App_BeginStart](app_openloop_drag.c#L643) | 显式请求、无形参；检查阶段、有效零偏及首次 OC 快照清理状态，复位峰值，写中性 duty，入 ALIGN 后使能 MOE。 | cal=WAIT 或 OC 快照清理未完成时启动被拒，READY 后要再给启动命令。 |
| [App_OnPwmIsr / App_Ramp01](app_openloop_drag.c#L331) | 每拍先采样和查越限。HAL tick 经 Ramp01 将 ms 映到 0…1。ALIGN 固定角度爬电压；RAMP 保持幅值爬电频率；RUN 保持给定。15 s 从 **ALIGN 转 RAMP** 时起算，在 RUN 检查。 | 对照阶段、g_app_v_mV、g_app_freq_mHz、stop reason 区分未升频、超时和越限。 |
| [Foc_Openloop_Init / SetFixed / SetCommand / Step](../foc/foc_openloop.c#L16) | Init 给 Ts=1/20000 s；ALIGN 用 SetFixed(θ rad,V) 直接给 αβ。RAMP/RUN 用 SetCommand(Hz,V)，每个 Step 加 2πfTs 并回绕，输出 Vα、Vβ（V）。 | 查 θ 的斜率、回绕和相邻拍连续性；运行到 RUN 仍可能失步，需独立测转子。 |
| [App_ApplyVoltage](app_openloop_drag.c#L281)、[Foc_Svpwm_Run](../foc/foc_svpwm.c#L21)、[Board_Pwm_SetDutyUVW](../board/board_pwm.c#L105) | ISR 将 αβ 和配置 Vdc（V）做逆 Clarke、min–max 共模注入，输出三个 0…1 duty。DutyToCcr 按实际 ARR 四舍五入成 tick，依次写 CCR3/2/1。 | 依次对照相间 duty 差、CCR、MCU 引脚和桥臂波形；Vdc 太小时实现返回三路 0.5。 |
| [Board_Current_CheckTrip](../board/board_current.c#L327)、[App_OnOvercurrent / App_FaultStop](app_openloop_drag.c#L268)、[App_OcSnap_PublishFirst](app_oc_snapshot.c#L354) | 输出开启时逐相比较绝对估算电流与阈值，严格大于才跳闸，返回首个相号 U/V/W。故障 ISR 读软件/硬件 MOE 后立即 ClearMoe，再发布观测、锁存首次现场、停机。CMD 经主循环 RequestStop，TIMEOUT 经 ISR。 | 查 OC_U/V/W、快照 data_fresh、raw、相号、清除前 MOE 与停机后的 BDTR。缺样时 CheckTrip 可能比较保留下来的样本。 |
| [Board_Current_PublishObs / TryCopyObs](../board/board_current.c#L46)、[App_CaptureQuerySnap / App_PollQueryPrint](app_openloop_drag.c#L452) | 正常拍判流后、故障拍清 MOE 后发布；Poll 用序号一致的副本分行答 ?。raw 是 count，offset 是 mCnt，电流是估算 mA。Board_Console_TryPrint 返回队列是否接纳。 | 拷贝忙或 TX 满会重试。record_id 可随缺样拍递增；需同时检查 upd、jeoc_mask，same_trigger_proven 恒为 0。 |

## 三、把软件量落到探头与寄存器

| 信号 | CubeMX / 寄存器与预测 | 应留的实物证据 |
|---|---|---|
| PWM 载波及输出 | APB2 定时器 170 MHz，PSC=0，中心对齐模式 1，ARR=4250，RCR=1。载波预测 170 MHz/(2×4250)=20 kHz；更新周期预测 50 µs。U=CH3/3N PA10/PB15，V=CH2/2N PA9/PB14，W=CH1/1N PA8/PB13。 | 同屏标探点、周期、占空，区分比较寄存器预装载和引脚生效。若要证 ISR 周期，另取更新标记。 |
| 注入采样 | TIM1 TRGO2=UPDATE，上升沿；ADC1/2/3 各自 rank 1、47.5 个采样周期。期望 U=PB0 ADC3_IN12，V=PA5 ADC2_IN13，W=PB12 ADC1_IN11。读 ISR.JEOC 和 JDR1 的现有应用为唯一消费者。 | 用带触发参照的采样时序、延迟及有效窗核对。调试器避免反复读 JDR 干扰固件。mask=7 仅表明读前齐套。 |
| V 相图纸网络 | 用户复核 P1.1 第 1 页，AMP_IV 接 U1 第 13 脚 PA5，第 14 脚 PA6 未连接；.ioc 和 adc.c 选 ADC2_IN13。 | 用已知电流路径验相别与极性；板版不明或响应异常时再断电查线。 |
| 死区与独立关断 | 生成 tim.c 的 DTG=0，Break、Break2、AOE 关闭。P1.1 核对记录载明 U6=FD6288T，图中未见独立 EN/FAULT 接口。图纸记三路 CC6920SO-20A 经分压/RC 接 ADC。 | 核实实板器件、互锁/死区来源、故障信号实际关断路径，以图页、器件资料和上下管 Vgs 非交叠波形等记录。独立过流关断及有效死区均待证。串口 0 依赖 Poll；软件 OC 依赖采样、换算和 ISR。 |

配置入口见 [IOC](../cubemx/Torsor_Board/Torsor_Board.ioc)、[TIM1](../cubemx/Torsor_Board/Src/tim.c#L30)、[注入组](../cubemx/Torsor_Board/Src/adc.c#L80) 和 [HW-001 的 P1.1 图纸核对记录](https://app.notion.com/p/41b4b0d9baad8108bdf0e8cea8981c8d)。本轮没有新采波形，表中预测值等待测量。

## 四、闭卷重写与口试

先把预测写在纸上，再开源码、日志或示波器。每行独立记录“预测 / 实际 / 如何区分原因”。90 秒讲清设计，5 分钟从函数推到测点。

| 模块 | 先预测结果的工程题 | 故障定位题 | 面试追问 |
|---|---|---|---|
| 命令与启动状态机 | 校零时发 1，等 READY 但不再发 1，预测阶段和 MOE。对照启动门槛。 | 已看到 F5.0 回显但电机静止，哪两条日志先区分等待启动和启动后停机？ | 0 的最坏响应取决于哪些轮询环节？ |
| 开环电角度 | 在 5 Hz、50 µs 时，先算每拍 Δθ 及一周拍数，再与 2.5 Hz 比。 | 已到 RUN，如何用 θ、三路 CCR 和独立转子观测区分积分错误与失步？ | 已知极对数时，如何给出理想同步转速？还缺哪项证据才能报实测 rpm？ |
| SVPWM 与定时器 | 在 ALIGN 末端用 0 rad、0.25 V、24 V、ARR=4250，先预测 CCR3、2、1 的大小和数值。 | CCR3 最宽，探头却看到另一相最宽，从 CCR 到 MCU 脚再到相端怎样查？ | 为何三相同加共模项不改理想线电压？何时限幅会使结论失效？ |
| ADC 与校零 | 假定 offset=2048 count，raw_U=2423、2424，预测软件估算电流和严格越限结果，核对实际浮点运算。 | V 长期近中点而另两路随激励变化，怎样查 V 相实际电流路径、PA5 上的模拟响应、JEOC 和旧样本？ | 三个 JEOC 同时为 1 为什么还缺转换属于同一触发的证据？ |
| 保护与观测 | OC_U 后再发 0，先写预计 stop reason、硬件 MOE 与快照变化。 | 三相绝对峰值来自不同时刻；怎样从首次带符号 raw/offset 和 data_fresh 判断 OC_U 是否可解释？ | 为什么清 MOE 必须在快照和打印之前？什么故障仍需要硬件处理？ |

**独立作业**：从 θ(0)=0 出发，不看实现，写出对齐、升频积分、逆 Clarke、共模偏置及 duty→CCR 的伪代码。自行算出 ALIGN 末端三个 CCR 和 5 Hz 稳态第一拍的 Δθ，再用本表源码核对差异。把计算、结论适用条件和一条可证伪的测量方案留在复述记录中。

## 本轮验收登记

| 工作项 | 工程结果与证据 | 个人掌握与证据 |
|---|---|---|
| PR60 空载开环起停 | 用户实机通过，范围见第一节；烧录关联待补 | 待用户闭卷复述并提交推导，日期 / 证据待填 |
| 相线与采样判定 | [本轮先用现有诊断构建和验证](PR60-current-validation.md)。[自动判相回放卡](phase-selfcheck-01.md)留作后续复用。 | 待用户先预测两组电流的符号，再用实测解释响应与误差 |
