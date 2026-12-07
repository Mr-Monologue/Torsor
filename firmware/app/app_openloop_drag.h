/**
 * @file app_openloop_drag.h
 * @brief PR60 无编码器开环强拖：启动/停止状态机
 *
 * 调试器可写：
 *   g_app_dbg_start = 1  → 启动
 *   g_app_dbg_stop  = 1  → 停止
 * 串口：'1' 启动，'0' 停止，'?' 查询，'F<Hz>\\r' 设电频率，'VWTEST\\r' 双向固定矢量
 * 只读观察：
 *   g_app_stage / g_app_stop_reason / g_app_i_*_peak_mA / g_app_cal_ready
 *   g_app_f_target_mHz（电频率指令，非实测）/ g_app_oc_snap
 */
#ifndef APP_OPENLOOP_DRAG_H
#define APP_OPENLOOP_DRAG_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#include "app_oc_snapshot.h"

typedef enum
{
  APP_STAGE_BOOT = 0,
  APP_STAGE_IDLE,
  APP_STAGE_ALIGN,
  APP_STAGE_RAMP_FREQ,
  APP_STAGE_RUN,
  APP_STAGE_STOPPED,
  APP_STAGE_VW
} App_Stage_t;

typedef enum
{
  APP_STOP_NONE = 0,
  APP_STOP_CMD,
  APP_STOP_TIMEOUT,
  APP_STOP_OC_U,
  APP_STOP_OC_V,
  APP_STOP_OC_W
} App_StopReason_t;

/* 调试器命令与状态（全局符号便于 Live Watch） */
extern volatile uint8_t g_app_dbg_start;
extern volatile uint8_t g_app_dbg_stop;
extern volatile uint8_t g_app_stage;
extern volatile uint8_t g_app_stop_reason;
extern volatile uint8_t g_app_cal_ready; /* 0=WAIT 1=READY */
extern volatile int32_t g_app_i_u_peak_mA;
extern volatile int32_t g_app_i_v_peak_mA;
extern volatile int32_t g_app_i_w_peak_mA;
extern volatile int32_t g_app_freq_mHz;       /* 当前开环电频率指令执行值 [mHz] */
extern volatile int32_t g_app_f_target_mHz;   /* 设定的电频率目标 [mHz]，非实测 */
extern volatile int32_t g_app_v_mV;

void App_OpenloopDrag_Init(void);
void App_OpenloopDrag_Poll(void);

/** 显式启动/停止（与调试器写标志等效） */
void App_OpenloopDrag_RequestStart(void);
void App_OpenloopDrag_RequestStop(void);

#if defined(APP_OPENLOOP_TEST)
/** 解析 "F..." 行（可含前导 F/f）；成功返回 1 并写出 Hz */
uint8_t App_OpenloopDrag_ParseFreqLine(const char *line, float *out_hz);
/** 尝试设置目标；仅停止且 MOE=0 时成功。err 可为 NULL */
uint8_t App_OpenloopDrag_TrySetFreqTarget(float hz, char *err, unsigned err_len);
float App_OpenloopDrag_GetFreqTargetHz(void);
uint8_t App_OpenloopDrag_GetStopReason(void);
/** 测试钩子：可注入削顶/超龄/恢复/新保护（启动路径不再清 OC） */
typedef void (*App_Openloop_TestHook_t)(void);
/** 首次采样观察之后（可注入坏样本；随后恢复仍须新命令） */
extern volatile App_Openloop_TestHook_t App_Openloop_Hook_AfterFirstSampleGate;
/** 提交临界区之前（可注入坏样本后恢复，验证粘性拒绝） */
extern volatile App_Openloop_TestHook_t App_Openloop_Hook_BeforeCommit;
/** 钩子内调用：把当前样本观察记入本请求粘性拒绝（判坏后恢复仍不得使能） */
void App_OpenloopDrag_TestObserveSample(void);
/** 主机驱动一拍 PWM ISR（含 VW / 强拖） */
void App_OpenloopDrag_TestRunPwmIsr(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* APP_OPENLOOP_DRAG_H */
