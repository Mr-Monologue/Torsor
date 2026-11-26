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
#define APP_CFG_V_TRIAL_MAX_V      3.0f    /* 试转电压矢量幅值上限 [V] */
#define APP_CFG_F_ELEC_HZ          5.0f    /* 目标电频率 [Hz]，低速多圈 */

/* ---- 保护与时长 ---- */
#define APP_CFG_I_TRIP_A           3.0f    /* 相电流跳闸阈值 [A]（绝对值） */
#define APP_CFG_TRIAL_MS           15000U  /* 试转最长时长 [ms]，超时停机 */

/* ---- 对齐与缓升 ---- */
#define APP_CFG_ALIGN_ANGLE_RAD    0.0f    /* 固定对齐电角度 [rad] */
#define APP_CFG_ALIGN_MS           400U    /* 对齐阶段时长 [ms]：电压 0→V_trial */
#define APP_CFG_FREQ_RAMP_MS       1500U   /* 电频率 0→目标 缓升时长 [ms] */

/* ---- 电流换算（零偏在待命实测；斜率待实板确认，见本轮报告） ---- */
#define APP_CFG_CURRENT_A_PER_COUNT  0.008f

/* ---- 控制节拍 ---- */
#define APP_CFG_PWM_HZ             20000U
#define APP_CFG_TS_S               (1.0f / (float)APP_CFG_PWM_HZ)

/* ---- 零偏采集（非阻塞；须三相齐套且原始值落在中点容差内） ---- */
#define APP_CFG_OFFSET_SAMPLES     2000U
#define APP_CFG_OFFSET_MID_COUNTS  2048U  /* 本板零电流中点 */
#define APP_CFG_OFFSET_MID_TOL     256U   /* 合格窗口；近 0 的 USB 零码被拒绝 */

/* ---- 后台状态打印周期 ---- */
#define APP_CFG_STATUS_PRINT_MS    200U

#ifdef __cplusplus
}
#endif

#endif /* APP_CONFIG_H */
