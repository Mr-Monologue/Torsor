/**
 * @file app_openloop_drag.h
 * @brief PR60 无编码器开环强拖：启动/停止状态机
 *
 * 调试器可写：
 *   g_app_dbg_start = 1  → 启动
 *   g_app_dbg_stop  = 1  → 停止
 * 只读观察：
 *   g_app_stage / g_app_stop_reason / g_app_i_*_peak_mA / g_app_cal_ready
 */
#ifndef APP_OPENLOOP_DRAG_H
#define APP_OPENLOOP_DRAG_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef enum
{
  APP_STAGE_BOOT = 0,
  APP_STAGE_IDLE,
  APP_STAGE_ALIGN,
  APP_STAGE_RAMP_FREQ,
  APP_STAGE_RUN,
  APP_STAGE_STOPPED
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
extern volatile int32_t g_app_freq_mHz;
extern volatile int32_t g_app_v_mV;

void App_OpenloopDrag_Init(void);
void App_OpenloopDrag_Poll(void);

/** 显式启动/停止（与调试器写标志等效） */
void App_OpenloopDrag_RequestStart(void);
void App_OpenloopDrag_RequestStop(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_OPENLOOP_DRAG_H */
