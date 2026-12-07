/**
 * @file app_config.h
 * @brief PR60 开环强拖集中配置（首次空载试转）
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

/* ---- 功率与调制 ---- */
#define APP_CFG_VDC_V              24.0f   /* 母线电压 [V]，按实际供电修改 */
#define APP_CFG_V_TRIAL_MAX_V      0.25f   /* 临时：低电压空载对齐观察；原 3.0f */
#define APP_CFG_F_ELEC_HZ          5.0f    /* 默认电频率指令 [Hz]（非实测转速） */
#define APP_CFG_F_CMD_MIN_HZ       0.1f    /* 串口 F 指令下限 [Hz] */
#define APP_CFG_F_CMD_MAX_HZ       50.0f   /* 串口 F 指令上限 [Hz] */

/* ---- 保护与时长 ---- */
#define APP_CFG_I_TRIP_A           3.0f    /* 相电流跳闸阈值 [A]（绝对值） */
#define APP_CFG_TRIAL_MS           15000U  /* 试转最长时长 [ms]，超时停机 */

/* ---- 对齐与缓升 ---- */
#define APP_CFG_ALIGN_ANGLE_RAD    0.0f    /* 固定对齐电角度 [rad] */
#define APP_CFG_ALIGN_MS           400U    /* 对齐阶段时长 [ms]：电压 0→V_trial */
#define APP_CFG_FREQ_RAMP_MS       1500U   /* 电频率 0→目标 缓升时长 [ms] */

/*
 * 电流斜率 [A/count]：工程配置暂定值，非原理图/标定推导结果。
 * 采样电阻、运放增益、Vref、标定记录：待提供。不得当作已验证物理常数。
 */
#define APP_CFG_CURRENT_A_PER_COUNT  0.008f

/* ---- 控制节拍 ---- */
#define APP_CFG_PWM_HZ             20000U
#define APP_CFG_TS_S               (1.0f / (float)APP_CFG_PWM_HZ)

/* ---- 零偏采集（非阻塞；须三相齐套且原始值落在中点容差内） ---- */
#define APP_CFG_OFFSET_SAMPLES     2000U
#define APP_CFG_OFFSET_MID_COUNTS  2048U  /* 本板零电流中点 */
#define APP_CFG_OFFSET_MID_TOL     256U   /* 合格窗口；近 0 的 USB 零码被拒绝 */

/*
 * 启动许可：最近一次「完整」三相注入样本的质量与年龄。
 * - 完整 = UpdateFromInjected 返回 1（读前三路 JEOC 齐套）
 * - 削顶 = 任一路 raw==0 或 raw>=满幅（立即撤销旧好样本）
 * - 年龄单位 ms：完整采样时刻 vs 启动判定时刻（uint32 回绕差分）
 * - 缺单拍 upd=0 不刷新时标，只要未超龄仍可用上一组完整好样本
 * 20 kHz 下 50 ms ≈ 1000 个 PWM 拍无完整更新则过期。
 */
#define APP_CFG_ADC_FULL_SCALE_COUNTS     4095U
#define APP_CFG_SAMPLE_START_MAX_AGE_MS   50U

/*
 * 停机母线电压（ADC1 规则 IN4）：
 * - 仅 IDLE/STOPPED 且硬件 MOE=0 时后台单次转换，建议 100 ms 周期
 * - bus_mV=(raw*36300U+2047U)/4095U；STATUS.V 仍为指令电压，SVPWM 用 APP_CFG_VDC_V
 */
#define APP_CFG_VBUS_PERIOD_MS            100U
#define APP_CFG_VBUS_MAX_AGE_MS           500U
#define APP_CFG_VBUS_CONV_TIMEOUT_MS      5U

/*
 * MT6835 A/B（TIM3 TI12 x4，PB4/PB5）：
 * - 应用 Init 后启动编码器通道；后台 Poll 扩展 16 位 CNT 为有符号累计
 * - 相邻 Poll 位移须 < 32768 counts；主循环轮询适合手转，半量程方向歧义
 * - `?` 追加 ENC 行；查询不清零 total；首次有效读数为零点
 */

/*
 * VWTEST：一次触发的 ±π/2 固定矢量双向探流。
 * - 正常采样/激励目标：320 拍 @20 kHz = 16 ms（生产默认）
 * - 硬截止：CubeMX TIM6 OPM（PSC=16999, ARR=189 → 标称 19.0 ms）；未配置时 Request 拒启
 * - APP_CFG_VW_HARD_CUTOFF_MS=20 为实际通电上限（含慢钟与 IRQ 余量），运行时不改写 ARR
 */
#define APP_CFG_VW_V_MAG_V              APP_CFG_V_TRIAL_MAX_V
#define APP_CFG_VW_SEG_NORMAL_BEATS     320U
#define APP_CFG_VW_SEG_MAX_BEATS        400U
#define APP_CFG_VW_HARD_CUTOFF_MS       20U
#define APP_CFG_VW_ANGLE_POS_RAD        1.57079632679f  /* +π/2 */
#define APP_CFG_VW_ANGLE_NEG_RAD        (-1.57079632679f)
#define APP_CFG_VW_ZERO_BAND_A          0.20f   /* 回零 / 噪声带 |I| [A] */
#define APP_CFG_VW_FLOW_MIN_A           0.05f   /* 保留：其它通流判据 */
#define APP_CFG_VW_FLOW_NEED_SAMPLES    2U      /* 反向许可：V、W 各至少若干组超噪声带 */
#define APP_CFG_VW_ZERO_NEED_COMPLETE   3U      /* 连续齐套落带样本数 */
#define APP_CFG_VW_ZERO_WAIT_MAX_MS     100U
#define APP_CFG_VW_STALL_SILENCE_MS     2U      /* 保留：诊断用 */
#define APP_CFG_VW_SAMPLES_PER_SEG      4U
#define APP_CFG_VW_SETTLE_BEATS         2U      /* 置 MOE 后跳过边界拍再锁存 */

#ifdef __cplusplus
}
#endif

#endif /* APP_CONFIG_H */
