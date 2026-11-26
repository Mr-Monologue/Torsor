/**
 * @file app_openloop_drag.c
 * @brief PR60 开环强拖应用：对齐 → 缓升电频率 → 运行 / 保护停机
 */

#include "app_openloop_drag.h"
#include "app_config.h"

#include "board_console.h"
#include "board_current.h"
#include "board_pwm.h"
#include "foc_openloop.h"
#include "foc_svpwm.h"

#include "usart.h"

#include <stdio.h>

volatile uint8_t g_app_dbg_start;
volatile uint8_t g_app_dbg_stop;
volatile uint8_t g_app_stage;
volatile uint8_t g_app_stop_reason;
volatile uint8_t g_app_cal_ready;
volatile int32_t g_app_i_u_peak_mA;
volatile int32_t g_app_i_v_peak_mA;
volatile int32_t g_app_i_w_peak_mA;
volatile int32_t g_app_freq_mHz;
volatile int32_t g_app_v_mV;

static Foc_Openloop_t s_ol;
static float s_v_cmd;
static float s_f_cmd;
static uint32_t s_stage_start_ms;
static uint32_t s_run_start_ms;
static uint32_t s_last_print_ms;
static uint8_t s_uart_rx;
static uint8_t s_cal_ready_announced;

static const char *App_StageName(uint8_t stage)
{
  switch (stage)
  {
    case APP_STAGE_BOOT:      return "BOOT";
    case APP_STAGE_IDLE:      return "IDLE";
    case APP_STAGE_ALIGN:     return "ALIGN";
    case APP_STAGE_RAMP_FREQ: return "RAMP";
    case APP_STAGE_RUN:       return "RUN";
    case APP_STAGE_STOPPED:   return "STOPPED";
    default:                  return "?";
  }
}

static const char *App_StopName(uint8_t reason)
{
  switch (reason)
  {
    case APP_STOP_NONE:     return "NONE";
    case APP_STOP_CMD:      return "CMD";
    case APP_STOP_TIMEOUT:  return "TIMEOUT";
    case APP_STOP_OC_U:     return "OC_U";
    case APP_STOP_OC_V:     return "OC_V";
    case APP_STOP_OC_W:     return "OC_W";
    default:                return "?";
  }
}

static float App_Ramp01(uint32_t elapsed_ms, uint32_t ramp_ms)
{
  if (ramp_ms == 0U)
  {
    return 1.0f;
  }
  if (elapsed_ms >= ramp_ms)
  {
    return 1.0f;
  }
  return (float)elapsed_ms / (float)ramp_ms;
}

static void App_PublishDebug(void)
{
  const Board_CurrentPeaks_t *pk = Board_Current_GetPeaks();

  g_app_cal_ready = Board_Current_IsOffsetValid();
  g_app_i_u_peak_mA = (int32_t)(pk->i_u_peak_a * 1000.0f);
  g_app_i_v_peak_mA = (int32_t)(pk->i_v_peak_a * 1000.0f);
  g_app_i_w_peak_mA = (int32_t)(pk->i_w_peak_a * 1000.0f);
  g_app_freq_mHz = (int32_t)(s_f_cmd * 1000.0f);
  g_app_v_mV = (int32_t)(s_v_cmd * 1000.0f);
}

static void App_FaultStop(App_StopReason_t reason)
{
  Board_Pwm_DisableOutput();
  s_v_cmd = 0.0f;
  s_f_cmd = 0.0f;
  Foc_Openloop_SetCommand(&s_ol, 0.0f, 0.0f);
  Board_Pwm_SetDutyUVW(0.5f, 0.5f, 0.5f);

  g_app_stop_reason = (uint8_t)reason;
  g_app_stage = (uint8_t)APP_STAGE_STOPPED;
  App_PublishDebug();
}

static void App_ApplyVoltage(void)
{
  float du;
  float dv;
  float dw;

  Foc_Svpwm_Run(s_ol.v_alpha, s_ol.v_beta, APP_CFG_VDC_V, &du, &dv, &dw);
  Board_Pwm_SetDutyUVW(du, dv, dw);
}

static void App_OnPwmIsr(void)
{
  uint8_t trip_phase = 0U;
  uint32_t now;
  uint32_t elapsed;
  float k;

  /* 1) 采样 + 越限（优先于调制）；校零与运行共用此入口 */
  (void)Board_Current_UpdateFromInjected(Board_Pwm_IsOutputEnabled());
  if (Board_Pwm_IsOutputEnabled() != 0U)
  {
    if (Board_Current_CheckTrip(APP_CFG_I_TRIP_A, &trip_phase) != 0U)
    {
      App_StopReason_t r = APP_STOP_OC_U;
      if (trip_phase == 1U)
      {
        r = APP_STOP_OC_V;
      }
      else if (trip_phase == 2U)
      {
        r = APP_STOP_OC_W;
      }
      App_FaultStop(r);
      return;
    }
  }

  now = HAL_GetTick();

  switch (g_app_stage)
  {
    case APP_STAGE_ALIGN:
      elapsed = now - s_stage_start_ms;
      k = App_Ramp01(elapsed, APP_CFG_ALIGN_MS);
      s_v_cmd = APP_CFG_V_TRIAL_MAX_V * k;
      s_f_cmd = 0.0f;
      Foc_Openloop_SetFixed(&s_ol, APP_CFG_ALIGN_ANGLE_RAD, s_v_cmd);
      App_ApplyVoltage();
      if (elapsed >= APP_CFG_ALIGN_MS)
      {
        g_app_stage = (uint8_t)APP_STAGE_RAMP_FREQ;
        s_stage_start_ms = now;
        s_run_start_ms = now;
        Foc_Openloop_SetCommand(&s_ol, 0.0f, s_v_cmd);
      }
      break;

    case APP_STAGE_RAMP_FREQ:
      elapsed = now - s_stage_start_ms;
      k = App_Ramp01(elapsed, APP_CFG_FREQ_RAMP_MS);
      s_f_cmd = APP_CFG_F_ELEC_HZ * k;
      s_v_cmd = APP_CFG_V_TRIAL_MAX_V;
      Foc_Openloop_SetCommand(&s_ol, s_f_cmd, s_v_cmd);
      Foc_Openloop_Step(&s_ol);
      App_ApplyVoltage();
      if (elapsed >= APP_CFG_FREQ_RAMP_MS)
      {
        g_app_stage = (uint8_t)APP_STAGE_RUN;
        s_stage_start_ms = now;
        s_f_cmd = APP_CFG_F_ELEC_HZ;
        Foc_Openloop_SetCommand(&s_ol, s_f_cmd, s_v_cmd);
      }
      break;

    case APP_STAGE_RUN:
      s_f_cmd = APP_CFG_F_ELEC_HZ;
      s_v_cmd = APP_CFG_V_TRIAL_MAX_V;
      Foc_Openloop_SetCommand(&s_ol, s_f_cmd, s_v_cmd);
      Foc_Openloop_Step(&s_ol);
      App_ApplyVoltage();
      if ((now - s_run_start_ms) >= APP_CFG_TRIAL_MS)
      {
        App_FaultStop(APP_STOP_TIMEOUT);
      }
      break;

    default:
      /* IDLE / STOPPED / BOOT：保持零矢量，MOE 已关 */
      break;
  }

  App_PublishDebug();
}

static void App_BeginStart(void)
{
  if ((g_app_stage != APP_STAGE_IDLE) && (g_app_stage != APP_STAGE_STOPPED))
  {
    return;
  }

  /* 统一门禁：零偏未就绪则消费启动命令，保持 MOE=0 */
  if (Board_Current_IsOffsetValid() == 0U)
  {
    Board_Pwm_DisableOutput();
    Board_Console_Print("APP: START rejected, cal=WAIT (need new start after READY)\r\n");
    return;
  }

  Board_Current_ResetPeaks();
  g_app_stop_reason = (uint8_t)APP_STOP_NONE;
  s_v_cmd = 0.0f;
  s_f_cmd = 0.0f;
  Foc_Openloop_Init(&s_ol, APP_CFG_TS_S);
  Foc_Openloop_SetFixed(&s_ol, APP_CFG_ALIGN_ANGLE_RAD, 0.0f);
  Board_Pwm_SetDutyUVW(0.5f, 0.5f, 0.5f);

  s_stage_start_ms = HAL_GetTick();
  s_run_start_ms = s_stage_start_ms;
  g_app_stage = (uint8_t)APP_STAGE_ALIGN;
  Board_Pwm_EnableOutput();

  Board_Console_Print("APP: START align\r\n");
}

static void App_HandleCommands(void)
{
  if (g_app_dbg_start != 0U)
  {
    g_app_dbg_start = 0U;
    App_OpenloopDrag_RequestStart();
  }
  if (g_app_dbg_stop != 0U)
  {
    g_app_dbg_stop = 0U;
    App_OpenloopDrag_RequestStop();
  }

  /* 串口单字节：'1' 启动，'0' 停止 */
  if (HAL_UART_Receive(&huart1, &s_uart_rx, 1U, 0U) == HAL_OK)
  {
    if (s_uart_rx == (uint8_t)'1')
    {
      App_OpenloopDrag_RequestStart();
    }
    else if (s_uart_rx == (uint8_t)'0')
    {
      App_OpenloopDrag_RequestStop();
    }
  }
}

static void App_PrintStatus(void)
{
  char line[192];
  int n;
  const Board_CurrentPeaks_t *pk = Board_Current_GetPeaks();
  const Board_CurrentSample_t *s = Board_Current_Get();
  const char *cal = (Board_Current_IsOffsetValid() != 0U) ? "READY" : "WAIT";

  n = snprintf(line, sizeof(line),
               "stg=%s moe=%u cal=%s stop=%s "
               "Iu=%dmA Iv=%dmA Iw=%dmA "
               "pkU=%dmA pkV=%dmA pkW=%dmA "
               "f=%dmHz V=%dmV raw=%u/%u/%u\r\n",
               App_StageName(g_app_stage),
               (unsigned)Board_Pwm_IsOutputEnabled(),
               cal,
               App_StopName(g_app_stop_reason),
               (int)(s->i_u_a * 1000.0f),
               (int)(s->i_v_a * 1000.0f),
               (int)(s->i_w_a * 1000.0f),
               (int)(pk->i_u_peak_a * 1000.0f),
               (int)(pk->i_v_peak_a * 1000.0f),
               (int)(pk->i_w_peak_a * 1000.0f),
               (int)(s_f_cmd * 1000.0f),
               (int)(s_v_cmd * 1000.0f),
               (unsigned)s->raw_u,
               (unsigned)s->raw_v,
               (unsigned)s->raw_w);
  if (n > 0)
  {
    Board_Console_Print(line);
  }
}

void App_OpenloopDrag_RequestStart(void)
{
  App_BeginStart();
}

void App_OpenloopDrag_RequestStop(void)
{
  if (Board_Pwm_IsOutputEnabled() != 0U)
  {
    App_FaultStop(APP_STOP_CMD);
    Board_Console_Print("APP: STOP cmd, MOE=0\r\n");
  }
  else if (g_app_stage != APP_STAGE_IDLE)
  {
    g_app_stage = (uint8_t)APP_STAGE_STOPPED;
    g_app_stop_reason = (uint8_t)APP_STOP_CMD;
  }
}

void App_OpenloopDrag_Init(void)
{
  g_app_dbg_start = 0U;
  g_app_dbg_stop = 0U;
  g_app_stage = (uint8_t)APP_STAGE_BOOT;
  g_app_stop_reason = (uint8_t)APP_STOP_NONE;
  g_app_cal_ready = 0U;
  s_v_cmd = 0.0f;
  s_f_cmd = 0.0f;
  s_uart_rx = 0U;
  s_cal_ready_announced = 0U;

  Board_Console_Init();
  Board_Current_Init(APP_CFG_CURRENT_A_PER_COUNT);
  Board_Pwm_Init(App_OnPwmIsr); /* TIM 计数 + 更新 ISR；MOE 保持 0 */

  /* 非阻塞校零：ISR 内共用 UpdateFromInjected 累积；等待期间串口可用 */
  Board_Current_OffsetCal_Start(APP_CFG_OFFSET_SAMPLES,
                                APP_CFG_OFFSET_MID_COUNTS,
                                APP_CFG_OFFSET_MID_TOL);
  Board_Current_ResetPeaks();

  Foc_Openloop_Init(&s_ol, APP_CFG_TS_S);
  Board_Pwm_SetDutyUVW(0.5f, 0.5f, 0.5f);
  Board_Pwm_DisableOutput();

  g_app_stage = (uint8_t)APP_STAGE_IDLE;
  s_last_print_ms = HAL_GetTick();

  Board_Console_Print("APP: idle cal=WAIT MOE=0; start after cal=READY\r\n");
}

void App_OpenloopDrag_Poll(void)
{
  uint32_t now;

  App_HandleCommands();
  Board_Console_Poll();

  if ((Board_Current_IsOffsetValid() != 0U) && (s_cal_ready_announced == 0U))
  {
    s_cal_ready_announced = 1U;
    g_app_cal_ready = 1U;
    Board_Console_Print("APP: cal=READY, send new start ('1' / g_app_dbg_start)\r\n");
  }

  now = HAL_GetTick();
  if ((now - s_last_print_ms) >= APP_CFG_STATUS_PRINT_MS)
  {
    s_last_print_ms = now;
    App_PrintStatus();
  }
}
