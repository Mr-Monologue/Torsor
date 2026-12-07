# 板级适配

连接 CubeMX 外设与 `foc`/`app`。外设静态参数由 CubeMX 维护；本目录只做运行时使用。

## 模块

| 文件 | 作用 |
|------|------|
| `board_pwm` | TIM1 运行时：U→CH3、V→CH2、W→CH1；写占空比；显式启停/故障清 MOE |
| `board_current` | 三相注入采样；校零/运行共用 `UpdateFromInjected`；仅中点合格样本才置有效零偏 |
| `board_console` | USART1 后台发送，避免阻塞 PWM 保护路径 |
| `board_sample_verify` | 早期采样验证（主路径已改用上述模块） |
