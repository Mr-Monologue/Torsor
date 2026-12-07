# 应用代码

## PR60 开环强拖

`app_openloop_drag` 实现第一次可控空载起转/停机。

### 启动流程

1. 上电：`MOE=0`，校准 ADC，待命采三相电流零偏  
2. 显式启动（调试器 `g_app_dbg_start=1` 或串口发 `1`）  
3. **ALIGN**：固定电角度，电压 0→`APP_CFG_V_TRIAL_MAX_V`  
4. **RAMP**：自该角度连续推进，电频率 0→`APP_CFG_F_ELEC_HZ`  
5. **RUN**：维持至超时/`0`/调试器停止/相电流越限  

停止、超时或越限时立即清 `MOE`，记录 `g_app_stop_reason`；再次启动需显式命令。

### 集中配置

见 `app_config.h`：试转电压上限、电频率、相电流跳闸、试转时长、对齐/缓升时间、电流换算斜率、母线电压。

### 阶段验收记录（2026-11-27）

结论：PR60 裸电机无编码器开环起转阶段通过。依据用户板上日志和实物反馈，验收范围为现有试转时限内的起转、同向转动、命令停机和重复启动。

| 验收项 | 已取得的板上证据 |
|---|---|
| 从静止起转 | 用户确认每次从静止开始，日志经过 ALIGN → RAMP → RUN |
| 命令停机 | 发送 `0` 后实物随即停止，日志 `STOP reason=CMD MOE=0` |
| 重复启动 | 停止后再发 `1`，用户确认能从静止重新起转 |
| 电频率设置与显示 | `f2.5` 返回 `2.500 Hz`，启动数值显示正常 |
| 5 Hz 指令试转 | `F5.0` 设置成功，正常同向转动，用户观察比 2.5 Hz 明显更快，`0` 停机成功 |
| 超时行为 | 此前日志记录 `STOP reason=TIMEOUT MOE=0`；配置试转时限为 15 s |

频率为电频率指令，未测量实际转速；本阶段不包含长时间运行、带载能力、电流精度和闭环控制验收。

版本关联：当前 HEAD 为 `33317df8c572142d6a13229877450073309612b3`，诊断与串口修复等源码仍有未提交改动。2026-11-27 核对本地 Debug 产物哈希如下（与 Cursor 整理记录一致）；**缺少此次实物烧录与该文件的关联证据，烧录版本待确认**。不能仅以本地文件哈希认定板上运行版本。

| 产物 | 路径 | SHA-256 |
|---|---|---|
| HEX | `firmware/cubemx/Torsor_Board/build/Debug/Torsor_Board.hex` | `301F7FF93237324BC1A3890824A26BBD7A6D4A7B4BD6838E9173BA21D968B7C5` |
| ELF | `firmware/cubemx/Torsor_Board/build/Debug/Torsor_Board.elf` | `4CBB8C80EF44C2BDB6D34DB8392C8F661E5F35E5E35F64F24DEED6ABD057BF50` |

本次核对代码配置：试转电压上限 0.25 V、软件电流跳闸阈值 3.0 A、时限 15 s、电流系数 0.008 A/count、母线配置 24 V。用户此前确认 OC_U 那次实际母线为 22 V，VREF+/VDDA 实测均为 3.3 V；这些实测记录不能自动扩展为本次试转的测量记录。电流系数尚未标定，软件 3.0 A 不能写成已校准物理电流阈值。ADC 三路同一触发周期仍未证明。**实际转速、电流精度尚未验证。**

### 可复现基线（Cursor 整理，待 Codex 集成复核）

**范围声明**：整理构建入口、主机测试命令与源码—产物关联；**不改固件行为**；本记录整理时**未提交、未推送**。

#### Git 快照（只读）

- 分支：`feature/pr60-openloop-drag`
- HEAD：`33317df8c572142d6a13229877450073309612b3`
- 相对 HEAD 的未提交源码清单（`.exe` 已由 `.gitignore` 排除，不列入）：

```text
 M .gitignore
 M firmware/app/README.md
 M firmware/app/app_config.h
 M firmware/app/app_openloop_drag.c
 M firmware/app/app_openloop_drag.h
 M firmware/board/board_console.c
 M firmware/board/board_console.h
 M firmware/board/board_current.c
 M firmware/board/board_current.h
 M firmware/board/board_pwm.c
 M firmware/board/board_pwm.h
?? firmware/app/app_oc_snapshot.c
?? firmware/app/app_oc_snapshot.h
?? firmware/board/board_uart_rx.c
?? firmware/board/board_uart_rx.h
?? firmware/tools/app_openloop_cmd_test.c
?? firmware/tools/board_console_tx_test.c
?? firmware/tools/oc_snap_protocol_test.c
?? firmware/tools/usart.h
```

#### EIDE 全量构建（Windows / PowerShell）

工作目录：`firmware/cubemx/Torsor_Board`。使用已生成的 Debug `builder.params`（含 `../../board`、`../../app`、`../../foc` 与 `board_uart_rx.c`）。`unify_builder` 路径随本机 EIDE 扩展安装位置变化。

```powershell
$ub = "$env:USERPROFILE\.cursor\extensions\cl.eide-3.27.2-universal\res\tools\win32\unify_builder\unify_builder.exe"
Set-Location "G:\Torsor\firmware\cubemx\Torsor_Board"
& $ub -p ".\build\Debug\builder.params" --rebuild
Get-FileHash -Algorithm SHA256 ".\build\Debug\Torsor_Board.hex"
Get-FileHash -Algorithm SHA256 ".\build\Debug\Torsor_Board.elf"
```

最近一次 Cursor 全量重建：`2026-11-27 21:21`，**成功**（43 C + 1 ASM）；链接配置 `use-newlib-nano: true`，无 `-u _printf_float`；数值输出为定点 milli 格式。产物哈希见上表。重建后若哈希变化，须更新本表并重新确认烧录版本关联。

#### 主机 UART/命令链测试（有限容量桩）

工作目录：`firmware/tools`。该测试用 `hw cap=1` 模拟有限接收，**不得**把主机无限队列通过结果当作板级 UART 零丢字节证明。

```powershell
Set-Location "G:\Torsor\firmware\tools"
gcc -std=c11 -Wall -Wextra -O0 `
  -DAPP_OPENLOOP_TEST -DAPP_OC_SNAP_TEST -DBOARD_CONSOLE_TEST -DBOARD_UART_RX_HOST_TEST `
  -I../app -I../board -I../foc -I. `
  -o app_openloop_cmd_test.exe `
  app_openloop_cmd_test.c `
  ../app/app_openloop_drag.c ../app/app_oc_snapshot.c `
  ../board/board_console.c ../board/board_uart_rx.c `
  ../foc/foc_openloop.c ../foc/foc_svpwm.c -lm
.\app_openloop_cmd_test.exe
```

最近一次核对：`22 passed, 0 failed`（含 `F2.5` CR/LF/CRLF、运行中 `0`、RX/TX 并发、溢出恢复、超长/残缺行、F101 后残余 `1`、停机原因保持）。

可选（非本阶段门禁）：`board_console_tx_test.c`、`oc_snap_protocol_test.c`。

#### 集成复核要点（给 Codex）

1. 验收结论以上节「阶段验收记录」为准：起转/同向/`0` 停机/重复启动/电频率指令显示已有板上证据；**实际转速与电流精度未验证**；**烧录版本待确认**。
2. 配置门禁未改：`Vmax=0.25 V`、`I_TRIP=3.0 A`（软件阈值，非已标定物理量）、试转 15 s。
3. 未改 CubeMX；串口停机为主循环路径，**不是独立急停**。
4. Git：提交/推送仍待授权；本整理不构成提交授权。

### 下一步安排

1. ~~PR60 VWTEST / TIM6 硬截止主机基线~~ → 已推送 `origin/feature/pr60-openloop-drag` @ `a806c97`；主机共用验收通过。**实板 V/W 电流极性与增益仍待通电验证**（相线限流与工况确认后由用户触发）。
2. ~~主机侧 Clarke / Park / 逆 Park~~ → `firmware/foc/foc_transform` 已实现；共用入口 `foc_transform_test` 34/34、退出码 0；调用链止于主机 `Foc_Svpwm_Run`，尚未接入板上电流环。轴约定与算例见 [`../foc/README.md`](../foc/README.md)。
3. 当前阶段从已验收的 18:28 停机母线版本接入 MT6835 A/B。TIM3 已由 CubeMX 生成，先完成后台计数、串口和主机验收，线束到货后做停机手转。电流变换接入闭环仍依赖极性与增益实测。[手转任务与验收](PR60-current-validation.md#mt6835-ab-停机手转)
4. 本轮不再安排重复的 2.5/5 Hz 起停验收。后续有代码或参数变更，再按变更影响安排回归。个人掌握（从轴投影独立推出 Park/逆 Park，并说明为何只测正逆往返或 V/W 占空比相等会漏符号错误）留到版本收口一次复盘。

### 2026-11-30 本轮计划与验收入口

- [PR60 强拖成功基线复盘提纲](PR60-baseline.md)保留了上述历史记录，并列出当前 Debug 文件的实算哈希、参数来源、板级待核项和个人复述题。
- [Cursor 任务卡 01 · 相线与电流采样自检](phase-selfcheck-01.md)从带标签的回放开始。Cursor 回传实现与构建证据，用户回传本板测量和独立复述，Codex 分项登记。

### 2026-12-01 三相电流映射与采样有效性验证

Cursor 已构建现有诊断固件，Codex 已核验制品并复跑两项主机测试。P1.1 的 AMP_IV 与 ADC2_IN13 均为 PA5。实板供电、接线和烧录由用户确认，普通串口查询和留档由 Codex 直接执行。制品、通道对照表、台架操作与同步记录见[本阶段验证记录](PR60-current-validation.md)。

### 本机实板串口采集

从仓库根目录运行。入口使用 Windows PowerShell 5.1 的 .NET 串口和本机 Python 3.9+ 标准库。先枚举，按设备名称、PnP 标识核对端口。本机本次为 JLink CDC UART Port（COM3），USB VID/PID 为 1366/0105，接口 MI_00。换 USB 插口后重新枚举。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File firmware/tools/pr60_serial.ps1 list
powershell.exe -NoProfile -ExecutionPolicy Bypass -File firmware/tools/pr60_serial.ps1 capture -Port COM3 -Seconds 15
powershell.exe -NoProfile -ExecutionPolicy Bypass -File firmware/tools/pr60_serial.ps1 status -Port COM3 -Seconds 12
```

- `capture` 全程只接收。停机固件可以一直静默。`status` 在接收侧安静 300 ms 后只写一次 `3F`（ASCII `?`，无 CR/LF），并监听到期限。若固件仍在收集 F 行或丢弃输入，查询可能没有回包。工具保留超时结果。电机命令、写参数、复位与烧录均须按相应试验另行授权。
- 命令启动时打印本次目录及 STOP 路径。要提前结束，在另一终端用 `New-Item -ItemType File -Path '<打印的完整 STOP 路径>'`，或在前台按 Ctrl+C。STOP 只结束主机采集，端口在 finally 中释放。若出现 `Access to the port ... is denied`，先在串口助手中关闭对应端口再重试；若仍失败，检查设备状态及访问权限。
- 默认每次新建 `firmware/logs/serial/<时间-端口-识别码>/`。`wire.jsonl` 按块保留原始 RX/TX 十六进制字节、方向、端口、有时区的主机时间和单调计时；首条记录保存串口设置、设备标识、本地 HEX 哈希和实际烧录关联状态。`tx_attempt` 与成功写入的 `tx` 分别记录。`report.json` 单列文本、半行、异常字节、解析问题及配对结果。主机时间只表示主机何时收发。
- 离线复核使用 `python -B firmware/tools/pr60_serial_report.py '<完整 wire.jsonl 路径>'`。重跑仅生成解析结果。状态查询的成功条件为 TX 后收到唯一一对同 id 的 STATUS/I_OBS，且 raw、upd、cal 和三相电流一致；缺行、字段冲突、id 不符、未发送或无匹配回复会在摘要或报告中说明。`upd=0` 的完整回包可验通信，其电流字段为保留值。

**固件和硬件依据。** USART1 配置为 PB6 TX、PB7 RX，115200、8 数据位、无校验、1 停止位、无硬件流控。主循环从 USART1 RDR 取字节，经 Board_UartRx_GetByte → App_FeedUartByte → App_RequestQuery。App_CaptureQuerySnap 通过 Board_Current_TryCopyObs 捕获一次，App_PollQueryPrint 将 STATUS、I_OBS 依次排入 Board_Console_TryPrint，Board_Console_Poll 从后台发送。单字节查询在普通命令态只挂起读取请求。峰值及阶段另取，ADC/PWM 拍归属另验。[USART1](../cubemx/Torsor_Board/Src/usart.c#L41) · [接收缓冲](../board/board_uart_rx.c#L102) · [命令分支](app_openloop_drag.c#L801) · [快照与打印](app_openloop_drag.c#L440)

打开前显式设置 DTR=false、RTS=false，无流控。标准 J-Link SWD/VCOM 的 UART 信号与目标复位脚分开。现有工程只有 MCU 的 TX/RX 配置，实板转接线到 NRST/BOOT0 的连线和开口瞬态尚无实测；若自定义接线把控制线连到这些脚，打开串口时驱动施加线状态可能影响启动。本次连通后两次均读到 STOPPED、stop=CMD 和之前的 2.500 Hz 设定。[SEGGER 引脚定义](https://kb.segger.com/20-pin_J-Link_Connector) · [首次实板收发记录](PR60-current-validation.md#本机-com3-直采验收)
