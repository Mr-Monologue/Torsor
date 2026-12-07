/**
 * @file app_openloop_drag.c
 * @brief PR60 开环强拖：对齐 → 缓升电频率指令 → 运行 / 保护停机
 *
 * 串口：'1' 启，'0' 停，'?' 查询，'F<Hz>\\r' 设电频率指令（非实测转速）。
 * 默认事件输出；过流快照与保护时序不变。
 */

#include "app_openloop_drag.h"
#include "app_config.h"
#include "app_oc_snapshot.h"
#include "app_vw_probe.h"

#include "board_console.h"
#include "board_current.h"
#include "board_deadline.h"
#include "board_pwm.h"
#include "board_uart_rx.h"
#include "board_vbus.h"
#include "board_encoder.h"
#include "foc_openloop.h"
#include "foc_svpwm.h"

#include "usart.h"

#include <stdio.h>
#include <string.h>

#if defined(APP_OPENLOOP_TEST)
#define APP_START_CRIT_ENTER() do { } while (0)
#define APP_START_CRIT_LEAVE() do { } while (0)
#else
#include "cmsis_compiler.h"
#define APP_START_CRIT_ENTER() __disable_irq()
#define APP_START_CRIT_LEAVE() __enable_irq()
#endif

volatile uint8_t g_app_dbg_start;
volatile uint8_t g_app_dbg_stop;
volatile uint8_t g_app_stage;
volatile uint8_t g_app_stop_reason;
volatile uint8_t g_app_cal_ready;
volatile int32_t g_app_i_u_peak_mA;
volatile int32_t g_app_i_v_peak_mA;
volatile int32_t g_app_i_w_peak_mA;
volatile int32_t g_app_freq_mHz;
volatile int32_t g_app_f_target_mHz;
volatile int32_t g_app_v_mV;

static Foc_Openloop_t s_ol;
static float s_v_cmd;
static float s_f_cmd;
static float s_f_target_hz;
static uint32_t s_stage_start_ms;
static uint32_t s_run_start_ms;
static uint8_t s_uart_rx;
static uint8_t s_cal_ready_announced;
static uint8_t s_announced_stage;

#define APP_CMD_LINE_MAX 24U
static char s_cmd_line[APP_CMD_LINE_MAX];
static uint8_t s_cmd_len;
static uint8_t s_cmd_f_mode;   /* 1=正在收集 F/VWTEST 行 */
static uint8_t s_cmd_discard;  /* 1=丢弃至行尾（超长/取消后残余） */
static uint8_t s_cmd_vw_mode;  /* 1=正在收集 VWTEST 行 */

/* '?' 一次性观测：先抓同份软件快照，再分行走 TryPrint 重试（不阻塞、不丢 RX） */
typedef struct
{
  Board_CurrentObs_t obs;
  Board_VbusSample_t vbus;
  Board_EncoderSample_t enc;
  uint8_t stage;
  uint8_t moe;
  uint8_t stop_reason;
  uint8_t oc_snap;
  int32_t f_target_mHz;
  int32_t f_now_mHz;
  int32_t v_mV;
  int32_t pk_u_mA;
  int32_t pk_v_mA;
  int32_t pk_w_mA;
} App_QuerySnap_t;

static uint8_t s_query_want;     /* 1=等待抓取/打印 */
static uint8_t s_query_have;     /* 1=已抓住同份快照 */
static uint8_t s_query_line;     /* 0=STATUS 1=I_OBS 2=VBUS 3=ENC */
static App_QuerySnap_t s_query;

#if defined(APP_OPENLOOP_TEST)
volatile App_Openloop_TestHook_t App_Openloop_Hook_AfterFirstSampleGate;
volatile App_Openloop_TestHook_t App_Openloop_Hook_BeforeCommit;
static uint8_t *s_start_req_failed;
#endif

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
    case APP_STAGE_VW:        return "VW";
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
  g_app_f_target_mHz = (int32_t)(s_f_target_hz * 1000.0f);
  g_app_v_mV = (int32_t)(s_v_cmd * 1000.0f);
}

static uint8_t App_IsIdleOrStopped(void)
{
  return ((g_app_stage == (uint8_t)APP_STAGE_IDLE) ||
          (g_app_stage == (uint8_t)APP_STAGE_STOPPED)) ? 1U : 0U;
}

static uint8_t App_CanAcceptFreqCmd(void)
{
  return ((Board_Pwm_IsOutputEnabled() == 0U) && (App_IsIdleOrStopped() != 0U)) ? 1U : 0U;
}

/**
 * 不依赖 newlib strtof/printf-float：解析 F 行到 milli-Hz 再转 float。
 * 接受 F2.5 / f=2.5 / 2.5 ，小数最多 3 位。
 */
uint8_t App_OpenloopDrag_ParseFreqLine(const char *line, float *out_hz)
{
  const char *p;
  uint8_t neg = 0U;
  uint32_t ip = 0U;
  uint32_t frac = 0U;
  uint32_t frac_div = 1U;
  uint8_t saw_digit = 0U;
  int32_t milli;

  if ((line == 0) || (out_hz == 0))
  {
    return 0U;
  }

  p = line;
  while ((*p == ' ') || (*p == '\t'))
  {
    p++;
  }
  if ((*p == 'F') || (*p == 'f'))
  {
    p++;
  }
  while ((*p == ' ') || (*p == '\t') || (*p == '='))
  {
    p++;
  }
  if (*p == '+')
  {
    p++;
  }
  else if (*p == '-')
  {
    neg = 1U;
    p++;
  }

  while ((*p >= '0') && (*p <= '9'))
  {
    saw_digit = 1U;
    ip = (ip * 10U) + (uint32_t)(*p - '0');
    if (ip > 100000U)
    {
      return 0U;
    }
    p++;
  }
  if (*p == '.')
  {
    p++;
    while ((*p >= '0') && (*p <= '9'))
    {
      saw_digit = 1U;
      if (frac_div < 1000U)
      {
        frac = (frac * 10U) + (uint32_t)(*p - '0');
        frac_div *= 10U;
      }
      p++;
    }
    while (frac_div < 1000U)
    {
      frac *= 10U;
      frac_div *= 10U;
    }
  }
  if (saw_digit == 0U)
  {
    return 0U;
  }
  while ((*p == ' ') || (*p == '\t') || (*p == '\r') || (*p == '\n'))
  {
    p++;
  }
  if (*p != '\0')
  {
    return 0U;
  }

  milli = (int32_t)(ip * 1000U + frac);
  if (neg != 0U)
  {
    milli = -milli;
  }
  *out_hz = (float)milli / 1000.0f;
  return 1U;
}

uint8_t App_OpenloopDrag_TrySetFreqTarget(float hz, char *err, unsigned err_len)
{
  if (App_CanAcceptFreqCmd() == 0U)
  {
    if ((err != 0) && (err_len > 0U))
    {
      (void)snprintf(err, err_len, "rejected: motor running or output on");
    }
    return 0U;
  }
  if (!((hz >= APP_CFG_F_CMD_MIN_HZ) && (hz <= APP_CFG_F_CMD_MAX_HZ)))
  {
    if ((err != 0) && (err_len > 0U))
    {
      (void)snprintf(err, err_len, "out of range [0.1, 50.0] Hz");
    }
    return 0U;
  }

  s_f_target_hz = hz;
  g_app_f_target_mHz = (int32_t)(s_f_target_hz * 1000.0f);
  return 1U;
}

#if defined(APP_OPENLOOP_TEST)
float App_OpenloopDrag_GetFreqTargetHz(void)
{
  return s_f_target_hz;
}

uint8_t App_OpenloopDrag_GetStopReason(void)
{
  return g_app_stop_reason;
}
#endif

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

/**
 * 过流路径（优先清 MOE）：MOE 前仅 moe_sw/hw → ClearMoe；
 * 再发布电流观测，其后 OC 快照与 FaultStop。
 */
static void App_OnOvercurrent(App_StopReason_t reason,
                              uint8_t trip_phase,
                              uint8_t data_fresh)
{
  App_OcSnapPreMoe_t pre;
  uint8_t stage_before;
  uint32_t stage_elapsed;
  uint32_t tick_now;
  uint32_t ccr_u;
  uint32_t ccr_v;
  uint32_t ccr_w;
  uint32_t arr;

  pre.moe_sw = Board_Pwm_IsOutputEnabled();
  pre.moe_hw = Board_Pwm_GetMoeHw();
  Board_Pwm_ClearMoe();

  /* 故障：ClearMoe 后、诊断前发布本拍观测（ISR 单写者） */
  Board_Current_PublishObs(data_fresh);

  Board_Pwm_GetCcrUVW(&ccr_u, &ccr_v, &ccr_w);
  arr = Board_Pwm_GetArr();
  stage_before = g_app_stage;
  tick_now = HAL_GetTick();
  stage_elapsed = tick_now - s_stage_start_ms;

  (void)App_OcSnap_PublishFirst(&pre,
                                ccr_u, ccr_v, ccr_w, arr,
                                (uint8_t)reason, trip_phase, data_fresh,
                                stage_before, stage_elapsed, tick_now,
                                s_v_cmd, s_f_cmd, s_ol.theta_rad,
                                APP_CFG_I_TRIP_A);

  if (App_VwProbe_IsActive() != 0U)
  {
    App_VwProbe_OnOvercurrent();
  }
  App_FaultStop(reason);
}

static void App_OnPwmIsr(void)
{
  uint8_t trip_phase = 0U;
  uint8_t data_fresh;
  uint32_t now;
  uint32_t elapsed;
  float k;

  /* 1) 采样 2) 过流判断 3) 正常路径发布观测；故障路径在 ClearMoe 后发布 */
  data_fresh = Board_Current_UpdateFromInjected(Board_Pwm_IsOutputEnabled());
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
      App_OnOvercurrent(r, trip_phase, data_fresh);
      return;
    }
  }
  Board_Current_PublishObs(data_fresh);

  if (App_VwProbe_OnPwmIsr(&s_ol, &s_v_cmd, &s_f_cmd, data_fresh) != 0U)
  {
    App_PublishDebug();
    return;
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
      s_f_cmd = s_f_target_hz * k;
      s_v_cmd = APP_CFG_V_TRIAL_MAX_V;
      Foc_Openloop_SetCommand(&s_ol, s_f_cmd, s_v_cmd);
      Foc_Openloop_Step(&s_ol);
      App_ApplyVoltage();
      if (elapsed >= APP_CFG_FREQ_RAMP_MS)
      {
        g_app_stage = (uint8_t)APP_STAGE_RUN;
        s_stage_start_ms = now;
        s_f_cmd = s_f_target_hz;
        Foc_Openloop_SetCommand(&s_ol, s_f_cmd, s_v_cmd);
      }
      break;

    case APP_STAGE_RUN:
      s_f_cmd = s_f_target_hz;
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
      break;
  }

  App_PublishDebug();
}

/** 定点 milli → "d.ddd"（不依赖 printf float / newlib-nano） */
static void App_FmtMilli(char *dst, unsigned dst_len, int32_t milli)
{
  uint32_t v;
  if ((dst == 0) || (dst_len < 8U))
  {
    return;
  }
  if (milli < 0)
  {
    v = (uint32_t)(-milli);
    (void)snprintf(dst, dst_len, "-%lu.%03lu",
                   (unsigned long)(v / 1000U),
                   (unsigned long)(v % 1000U));
  }
  else
  {
    v = (uint32_t)milli;
    (void)snprintf(dst, dst_len, "%lu.%03lu",
                   (unsigned long)(v / 1000U),
                   (unsigned long)(v % 1000U));
  }
}

static void App_RequestQuery(void)
{
  /* 不新增命令；进行中的 '?' 不打断，避免混记录 */
  if (s_query_want != 0U)
  {
    return;
  }
  s_query_want = 1U;
  s_query_have = 0U;
  s_query_line = 0U;
}

static uint8_t App_CaptureQuerySnap(void)
{
  const Board_CurrentPeaks_t *pk;
  App_OcSnapshot_t oc;
  Board_CurrentObs_t obs;

  /* 有限次 TryCopy：失败则下轮 Poll 再试，不自旋 */
  if (Board_Current_TryCopyObs(&obs) == 0U)
  {
    return 0U;
  }

  pk = Board_Current_GetPeaks();
  s_query.obs = obs;
  Board_Vbus_Copy(&s_query.vbus, HAL_GetTick());
  Board_Encoder_Copy(&s_query.enc);
  s_query.stage = g_app_stage;
  s_query.moe = Board_Pwm_IsOutputEnabled();
  s_query.stop_reason = g_app_stop_reason;
  s_query.oc_snap = 0U;
  if (App_OcSnap_TryRead(&oc) != 0U)
  {
    s_query.oc_snap = oc.latched;
  }
  s_query.f_target_mHz = (int32_t)(s_f_target_hz * 1000.0f);
  s_query.f_now_mHz = (int32_t)(s_f_cmd * 1000.0f);
  s_query.v_mV = (int32_t)(s_v_cmd * 1000.0f); /* 指令电压，非母线观测 */
  s_query.pk_u_mA = (int32_t)(pk->i_u_peak_a * 1000.0f);
  s_query.pk_v_mA = (int32_t)(pk->i_v_peak_a * 1000.0f);
  s_query.pk_w_mA = (int32_t)(pk->i_w_peak_a * 1000.0f);
  return 1U;
}

static void App_PollQueryPrint(void)
{
  char line[240];
  char fcmd[16];
  char fnow[16];
  char vnow[16];
  int n;
  const Board_CurrentObs_t *o;
  const char *cal;

  if (s_query_want == 0U)
  {
    return;
  }

  if (s_query_have == 0U)
  {
    if (App_CaptureQuerySnap() == 0U)
    {
      return;
    }
    s_query_have = 1U;
    s_query_line = 0U;
  }

  o = &s_query.obs;
  cal = (o->offset_valid != 0U) ? "READY" : "WAIT";

  if (s_query_line == 0U)
  {
    App_FmtMilli(fcmd, sizeof(fcmd), s_query.f_target_mHz);
    App_FmtMilli(fnow, sizeof(fnow), s_query.f_now_mHz);
    App_FmtMilli(vnow, sizeof(vnow), s_query.v_mV);
    n = snprintf(line, sizeof(line),
                 "APP: STATUS stg=%s moe=%u cal=%s stop=%s ocSnap=%u "
                 "fCmd=%sHz(elec) fNow=%sHz(elec) V=%sV "
                 "Iu=%ldmA Iv=%ldmA Iw=%ldmA "
                 "pkU=%ldmA pkV=%ldmA pkW=%ldmA "
                 "raw=%u/%u/%u id=%lu upd=%u\r\n",
                 App_StageName(s_query.stage),
                 (unsigned)s_query.moe,
                 cal,
                 App_StopName(s_query.stop_reason),
                 (unsigned)s_query.oc_snap,
                 fcmd,
                 fnow,
                 vnow,
                 (long)o->i_u_mA,
                 (long)o->i_v_mA,
                 (long)o->i_w_mA,
                 (long)s_query.pk_u_mA,
                 (long)s_query.pk_v_mA,
                 (long)s_query.pk_w_mA,
                 (unsigned)o->raw_u,
                 (unsigned)o->raw_v,
                 (unsigned)o->raw_w,
                 (unsigned long)o->record_id,
                 (unsigned)o->update_ok);
    if ((n <= 0) || (n >= (int)sizeof(line)))
    {
      s_query_want = 0U;
      s_query_have = 0U;
      return;
    }
    if (Board_Console_TryPrint(line) == 0U)
    {
      return; /* 缓冲不足：下轮重试同一行，保持 RX/停机轮询 */
    }
    s_query_line = 1U;
  }

  if (s_query_line == 1U)
  {
    /* 电流标定观测行：同份快照；sameTrig 恒未证明 */
    n = snprintf(line, sizeof(line),
                 "APP: I_OBS id=%lu raw=%u/%u/%u "
                 "off_mCnt=%ld/%ld/%ld scale_uA=%ld "
                 "I_mA=%ld/%ld/%ld cal=%u upd=%u "
                 "jeoc=0x%02X sameTrig=%u\r\n",
                 (unsigned long)o->record_id,
                 (unsigned)o->raw_u,
                 (unsigned)o->raw_v,
                 (unsigned)o->raw_w,
                 (long)o->offset_u_mCnt,
                 (long)o->offset_v_mCnt,
                 (long)o->offset_w_mCnt,
                 (long)o->a_per_count_uA,
                 (long)o->i_u_mA,
                 (long)o->i_v_mA,
                 (long)o->i_w_mA,
                 (unsigned)o->offset_valid,
                 (unsigned)o->update_ok,
                 (unsigned)o->jeoc_mask,
                 (unsigned)o->same_trigger_proven);
    if ((n <= 0) || (n >= (int)sizeof(line)))
    {
      s_query_want = 0U;
      s_query_have = 0U;
      return;
    }
    if (Board_Console_TryPrint(line) == 0U)
    {
      return;
    }
    s_query_line = 2U;
  }

  if (s_query_line == 2U)
  {
    const Board_VbusSample_t *vb = &s_query.vbus;
    n = snprintf(line, sizeof(line),
                 "APP: VBUS id=%lu raw=%u mV=%lu valid=%u age_ms=%lu reason=%s\r\n",
                 (unsigned long)o->record_id,
                 (unsigned)vb->raw,
                 (unsigned long)vb->mV,
                 (unsigned)vb->valid,
                 (unsigned long)vb->age_ms,
                 Board_Vbus_ReasonName(vb->reason));
    if ((n <= 0) || (n >= (int)sizeof(line)))
    {
      s_query_want = 0U;
      s_query_have = 0U;
      return;
    }
    if (Board_Console_TryPrint(line) == 0U)
    {
      return;
    }
    s_query_line = 3U;
  }

  if (s_query_line == 3U)
  {
    const Board_EncoderSample_t *enc = &s_query.enc;
    n = snprintf(line, sizeof(line),
                 "APP: ENC id=%lu cnt=%u total=%lld valid=%u\r\n",
                 (unsigned long)o->record_id,
                 (unsigned)enc->cnt,
                 (long long)enc->total,
                 (unsigned)enc->valid);
    if ((n <= 0) || (n >= (int)sizeof(line)))
    {
      s_query_want = 0U;
      s_query_have = 0U;
      return;
    }
    if (Board_Console_TryPrint(line) == 0U)
    {
      return;
    }
    s_query_want = 0U;
    s_query_have = 0U;
    s_query_line = 0U;
    /* STATUS/I_OBS/VBUS/ENC 之后续打 VW 两段（同一试次可重复 ?） */
    App_VwProbe_BeginQueryPrint();
  }
}

static void App_CancelFreqInput(void);

static void App_EmitStageEvents(void)
{
  char line[96];
  uint8_t st = g_app_stage;

  if (st == s_announced_stage)
  {
    return;
  }

  if (st == (uint8_t)APP_STAGE_ALIGN)
  {
    char fcmd[16];
    char vmax[16];
    App_FmtMilli(fcmd, sizeof(fcmd), (int32_t)(s_f_target_hz * 1000.0f));
    App_FmtMilli(vmax, sizeof(vmax), (int32_t)(APP_CFG_V_TRIAL_MAX_V * 1000.0f));
    (void)snprintf(line, sizeof(line),
                   "APP: START align fCmd=%sHz(elec) Vmax=%sV\r\n",
                   fcmd, vmax);
    Board_Console_Print(line);
  }
  else if (st == (uint8_t)APP_STAGE_RAMP_FREQ)
  {
    Board_Console_Print("APP: STAGE RAMP (freq cmd ramp)\r\n");
  }
  else if (st == (uint8_t)APP_STAGE_RUN)
  {
    char fcmd[16];
    App_FmtMilli(fcmd, sizeof(fcmd), (int32_t)(s_f_target_hz * 1000.0f));
    (void)snprintf(line, sizeof(line),
                   "APP: STAGE RUN fCmd=%sHz(elec)\r\n", fcmd);
    Board_Console_Print(line);
  }
  else if (st == (uint8_t)APP_STAGE_STOPPED)
  {
    (void)snprintf(line, sizeof(line),
                   "APP: STOP reason=%s MOE=0\r\n",
                   App_StopName(g_app_stop_reason));
    Board_Console_Print(line);
  }
  else if (st == (uint8_t)APP_STAGE_IDLE)
  {
    Board_Console_Print("APP: STAGE IDLE\r\n");
  }

  s_announced_stage = st;
}

static const char *App_SampleDenyName(uint8_t deny)
{
  switch (deny)
  {
    case BOARD_CURRENT_START_DENY_NO_SAMPLE: return "NONE";
    case BOARD_CURRENT_START_DENY_CLIPPED:   return "CLIP";
    case BOARD_CURRENT_START_DENY_STALE:     return "STALE";
    default:                                 return "?";
  }
}

/**
 * 本请求内采样观察：首次失败即打印拒因并粘性锁存。
 * 即使随后恢复健康，本请求也不得使能（规则 3）。
 */
static void App_NoteSampleForStart(uint8_t *req_failed)
{
  uint8_t deny = (uint8_t)BOARD_CURRENT_START_DENY_NONE;

  if (Board_Current_CheckStartSample(HAL_GetTick(),
                                     APP_CFG_SAMPLE_START_MAX_AGE_MS,
                                     &deny) != 0U)
  {
    return;
  }

  if (*req_failed == 0U)
  {
    char line[96];
    Board_Pwm_DisableOutput();
    (void)snprintf(line, sizeof(line),
                   "APP: START rejected, sample=%s (need new start after healthy)\r\n",
                   App_SampleDenyName(deny));
    Board_Console_Print(line);
  }
  *req_failed = 1U;
}

/**
 * 两入口共用提交点（规则 2/3/4）：
 * 临界区外做准备与后台；区内复检阶段/校零/样本后恰好一次 EnableOutput。
 * 不发起历史清除；成功后允许下一轮首个真实 OC 替换记录。
 */
#if defined(APP_OPENLOOP_TEST)
void App_OpenloopDrag_TestObserveSample(void)
{
  if (s_start_req_failed != 0)
  {
    App_NoteSampleForStart(s_start_req_failed);
  }
}
#endif

static void App_BeginStart(void)
{
  uint8_t req_failed = 0U;
  uint8_t stop_before;

  if (App_IsIdleOrStopped() == 0U)
  {
    return;
  }

  /* 启动前取消未完成的 F 输入，避免运行后仍卡在行收集态 */
  App_CancelFreqInput();
  stop_before = g_app_stop_reason;

  if (Board_Current_IsOffsetValid() == 0U)
  {
    Board_Pwm_DisableOutput();
    Board_Console_Print("APP: START rejected, cal=WAIT (need new start after READY)\r\n");
    return;
  }

#if defined(APP_OPENLOOP_TEST)
  s_start_req_failed = &req_failed;
#endif

  App_NoteSampleForStart(&req_failed);

#if defined(APP_OPENLOOP_TEST)
  if (App_Openloop_Hook_AfterFirstSampleGate != 0)
  {
    App_Openloop_Hook_AfterFirstSampleGate();
  }
#endif
  App_NoteSampleForStart(&req_failed);

  /* 临界区外准备：不写 MOE、不改 stop_reason、不碰历史清除 */
  Board_Current_ResetPeaks();
  s_v_cmd = 0.0f;
  s_f_cmd = 0.0f;
  Foc_Openloop_Init(&s_ol, APP_CFG_TS_S);
  Foc_Openloop_SetFixed(&s_ol, APP_CFG_ALIGN_ANGLE_RAD, 0.0f);
  Board_Pwm_SetDutyUVW(0.5f, 0.5f, 0.5f);

  s_stage_start_ms = HAL_GetTick();
  s_run_start_ms = s_stage_start_ms;

#if defined(APP_OPENLOOP_TEST)
  if (App_Openloop_Hook_BeforeCommit != 0)
  {
    App_Openloop_Hook_BeforeCommit();
  }
#endif
  App_NoteSampleForStart(&req_failed);

  /* 规则 2：提交前已挂起停止 → 本请求不得使能，停止优先 */
  if (g_app_dbg_stop != 0U)
  {
    req_failed = 1U;
  }

#if defined(APP_OPENLOOP_TEST)
  s_start_req_failed = 0;
#endif

  if (req_failed != 0U)
  {
    if (g_app_dbg_stop != 0U)
    {
      g_app_dbg_stop = 0U;
      Board_Pwm_DisableOutput();
      g_app_stage = (uint8_t)APP_STAGE_STOPPED;
      g_app_stop_reason = (uint8_t)APP_STOP_CMD;
      Board_Console_Print("APP: START rejected, stop pending (need new start)\r\n");
    }
    return;
  }

  /*
   * 有界临界区：仍为可启动停机、校零有效、样本许可、无挂起停止/新保护。
   * 通过后 stop=NONE、ALIGN、恰好一次 EnableOutput。
   */
  APP_START_CRIT_ENTER();
  {
    uint8_t deny = (uint8_t)BOARD_CURRENT_START_DENY_NONE;

    if (App_IsIdleOrStopped() == 0U)
    {
      APP_START_CRIT_LEAVE();
      return;
    }
    if (g_app_dbg_stop != 0U)
    {
      APP_START_CRIT_LEAVE();
      g_app_dbg_stop = 0U;
      Board_Pwm_DisableOutput();
      g_app_stage = (uint8_t)APP_STAGE_STOPPED;
      g_app_stop_reason = (uint8_t)APP_STOP_CMD;
      Board_Console_Print("APP: START rejected, stop pending (need new start)\r\n");
      return;
    }
    /* 提交前新保护：阶段仍停机但 stop_reason 已变为保护类 */
    if ((g_app_stop_reason != stop_before) &&
        (g_app_stop_reason != (uint8_t)APP_STOP_NONE) &&
        (g_app_stop_reason != (uint8_t)APP_STOP_CMD) &&
        (g_app_stop_reason != (uint8_t)APP_STOP_TIMEOUT))
    {
      APP_START_CRIT_LEAVE();
      Board_Pwm_DisableOutput();
      Board_Console_Print("APP: START rejected, new protect event\r\n");
      return;
    }
    if (Board_Current_IsOffsetValid() == 0U)
    {
      APP_START_CRIT_LEAVE();
      Board_Pwm_DisableOutput();
      Board_Console_Print("APP: START rejected, cal=WAIT (need new start after READY)\r\n");
      return;
    }
    if (Board_Current_CheckStartSample(HAL_GetTick(),
                                       APP_CFG_SAMPLE_START_MAX_AGE_MS,
                                       &deny) == 0U)
    {
      APP_START_CRIT_LEAVE();
      Board_Pwm_DisableOutput();
      {
        char line[96];
        (void)snprintf(line, sizeof(line),
                       "APP: START rejected, sample=%s (need new start after healthy)\r\n",
                       App_SampleDenyName(deny));
        Board_Console_Print(line);
      }
      return;
    }

    g_app_stop_reason = (uint8_t)APP_STOP_NONE;
    g_app_stage = (uint8_t)APP_STAGE_ALIGN;
    Board_Pwm_EnableOutput();
    App_OcSnap_AllowNextFaultReplace();
  }
  APP_START_CRIT_LEAVE();
  /* 事件由 App_EmitStageEvents 在 Poll 中输出；历史快照保持可读 */
}

static void App_CancelFreqInput(void)
{
  s_cmd_f_mode = 0U;
  s_cmd_vw_mode = 0U;
  s_cmd_discard = 0U;
  s_cmd_len = 0U;
}

static void App_FinishVwLine(void)
{
  s_cmd_line[s_cmd_len] = '\0';
  /* 错行已在行模式下收齐至 EOL；拒绝时不得使能（en 保持 0） */
  if (strcmp(s_cmd_line, "VWTEST") != 0)
  {
    Board_Console_Print("APP: VWTEST rejected, need exact VWTEST\\r\r\n");
    return;
  }
  if (App_VwProbe_Request() == 0U)
  {
    Board_Console_Print("APP: VWTEST rejected (need idle/stopped, cal, healthy sample)\r\n");
  }
}

static uint8_t App_IsOutputActive(void)
{
  return ((Board_Pwm_IsOutputEnabled() != 0U) || (App_IsIdleOrStopped() == 0U)) ? 1U : 0U;
}

static void App_FinishFreqLine(void)
{
  float hz = 0.0f;
  char err[64];
  char line[80];

  s_cmd_line[s_cmd_len] = '\0';
  if (App_OpenloopDrag_ParseFreqLine(s_cmd_line, &hz) == 0U)
  {
    Board_Console_Print("APP: F cmd bad format (use F<Hz> e.g. F5.0)\r\n");
    return;
  }
  if (App_OpenloopDrag_TrySetFreqTarget(hz, err, (unsigned)sizeof(err)) == 0U)
  {
    (void)snprintf(line, sizeof(line), "APP: F cmd %s\r\n", err);
    Board_Console_Print(line);
    return;
  }
  {
    char fcmd[16];
    App_FmtMilli(fcmd, sizeof(fcmd), (int32_t)(s_f_target_hz * 1000.0f));
    (void)snprintf(line, sizeof(line),
                   "APP: fCmd set to %s Hz (elec cmd, not measured rpm)\r\n",
                   fcmd);
    Board_Console_Print(line);
  }
}

static void App_FeedUartByte(uint8_t c)
{
  /* 行收集/丢弃期间：运行中单字节 '0' 立即停机，但丢弃态保持到行尾 */
  if ((s_cmd_f_mode != 0U) || (s_cmd_vw_mode != 0U) || (s_cmd_discard != 0U))
  {
    if ((c == (uint8_t)'0') && (App_IsOutputActive() != 0U))
    {
      s_cmd_f_mode = 0U;
      s_cmd_vw_mode = 0U;
      s_cmd_len = 0U;
      s_cmd_discard = 1U; /* 不停 discard：同行走 '1' 不得启动 */
      App_OpenloopDrag_RequestStop();
      return;
    }
    if ((c == (uint8_t)'\r') || (c == (uint8_t)'\n'))
    {
      if ((s_cmd_discard == 0U) && (s_cmd_f_mode != 0U))
      {
        App_FinishFreqLine();
      }
      else if ((s_cmd_discard == 0U) && (s_cmd_vw_mode != 0U))
      {
        App_FinishVwLine();
      }
      App_CancelFreqInput();
      return;
    }
    if (s_cmd_discard != 0U)
    {
      return; /* 含嵌入的 '1' 一律丢弃至行尾 */
    }
    if (s_cmd_len + 1U < APP_CMD_LINE_MAX)
    {
      s_cmd_line[s_cmd_len++] = (char)c;
    }
    else
    {
      s_cmd_f_mode = 0U;
      s_cmd_vw_mode = 0U;
      s_cmd_len = 0U;
      s_cmd_discard = 1U;
      Board_Console_Print("APP: line too long, discard to EOL\r\n");
    }
    return;
  }

  if ((c == (uint8_t)'F') || (c == (uint8_t)'f'))
  {
    if (App_CanAcceptFreqCmd() == 0U)
    {
      Board_Console_Print("APP: F cmd rejected: motor running or output on\r\n");
      s_cmd_discard = 1U; /* 本行后续（含误触发 '1'）丢弃至 EOL */
      return;
    }
    s_cmd_f_mode = 1U;
    s_cmd_vw_mode = 0U;
    s_cmd_discard = 0U;
    s_cmd_len = 0U;
    s_cmd_line[s_cmd_len++] = (char)c;
    return;
  }

  if ((c == (uint8_t)'V') || (c == (uint8_t)'v'))
  {
    if (App_IsIdleOrStopped() == 0U)
    {
      Board_Console_Print("APP: VWTEST rejected: not idle/stopped\r\n");
      s_cmd_discard = 1U;
      return;
    }
    s_cmd_vw_mode = 1U;
    s_cmd_f_mode = 0U;
    s_cmd_discard = 0U;
    s_cmd_len = 0U;
    s_cmd_line[s_cmd_len++] = (char)'V'; /* 规范为大写匹配 */
    return;
  }

  if (c == (uint8_t)'1')
  {
    App_OpenloopDrag_RequestStart();
  }
  else if (c == (uint8_t)'0')
  {
    App_OpenloopDrag_RequestStop();
  }
  else if (c == (uint8_t)'?')
  {
    App_RequestQuery();
  }
  else if ((c == (uint8_t)'\r') || (c == (uint8_t)'\n'))
  {
    /* 空行：忽略 */
  }
  else
  {
    /*
     * 行首非完整命令前缀：整行丢弃至 EOL。
     * 保证 XVWTEST\\r 不会在中间的 'V' 上误入 VW 行模式（en=0）。
     */
    s_cmd_discard = 1U;
    s_cmd_f_mode = 0U;
    s_cmd_vw_mode = 0U;
    s_cmd_len = 0U;
  }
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

  Board_UartRx_PollHw();
  if (Board_UartRx_TakeOverflow() != 0U)
  {
    /* 溢出：取消 F 收集并丢弃至行尾，避免残余 '1' 误启动 */
    s_cmd_f_mode = 0U;
    s_cmd_len = 0U;
    s_cmd_discard = 1U;
    Board_Console_Print("APP: UART RX overflow/error, discard to EOL\r\n");
  }

  while (Board_UartRx_GetByte(&s_uart_rx) != 0U)
  {
    App_FeedUartByte(s_uart_rx);
  }
}

void App_OpenloopDrag_RequestStart(void)
{
  App_BeginStart();
}

void App_OpenloopDrag_RequestStop(void)
{
  if (App_VwProbe_IsActive() != 0U)
  {
    /* 标记停止；下一拍 ISR 清 MOE 并消费本次 VWTEST */
    g_app_dbg_stop = 1U;
    return;
  }

  if (Board_Pwm_IsOutputEnabled() != 0U)
  {
    App_FaultStop(APP_STOP_CMD);
    return;
  }

  /* 已自动停机：不得用 CMD 覆盖 TIMEOUT/OC 等原因 */
  if (g_app_stage == (uint8_t)APP_STAGE_STOPPED)
  {
    Board_Console_Print("APP: already stopped; stop reason unchanged\r\n");
    return;
  }

  if (g_app_stage != (uint8_t)APP_STAGE_IDLE)
  {
    g_app_stage = (uint8_t)APP_STAGE_STOPPED;
    g_app_stop_reason = (uint8_t)APP_STOP_CMD;
  }
}

void App_OpenloopDrag_Init(void)
{
#if defined(APP_OPENLOOP_TEST)
  App_Openloop_Hook_AfterFirstSampleGate = 0;
  App_Openloop_Hook_BeforeCommit = 0;
#endif
  g_app_dbg_start = 0U;
  g_app_dbg_stop = 0U;
  g_app_stage = (uint8_t)APP_STAGE_BOOT;
  g_app_stop_reason = (uint8_t)APP_STOP_NONE;
  g_app_cal_ready = 0U;
  s_v_cmd = 0.0f;
  s_f_cmd = 0.0f;
  s_f_target_hz = APP_CFG_F_ELEC_HZ;
  g_app_f_target_mHz = (int32_t)(s_f_target_hz * 1000.0f);
  s_uart_rx = 0U;
  s_cal_ready_announced = 0U;
  s_announced_stage = (uint8_t)APP_STAGE_BOOT;
  s_cmd_len = 0U;
  s_cmd_f_mode = 0U;
  s_cmd_vw_mode = 0U;
  s_cmd_discard = 0U;
  s_query_want = 0U;
  s_query_have = 0U;
  s_query_line = 0U;

  Board_Console_Init();
  Board_UartRx_Init();
  App_OcSnap_Init();
  App_VwProbe_Init();
  Board_Current_Init(APP_CFG_CURRENT_A_PER_COUNT);
  Board_Current_SetStartMaxAgeMs(APP_CFG_SAMPLE_START_MAX_AGE_MS);
  Board_Vbus_Init();
  Board_Vbus_SetTiming(APP_CFG_VBUS_PERIOD_MS,
                       APP_CFG_VBUS_MAX_AGE_MS,
                       APP_CFG_VBUS_CONV_TIMEOUT_MS);
  Board_Encoder_Init();
  Board_Pwm_Init(App_OnPwmIsr);

  Board_Current_OffsetCal_Start(APP_CFG_OFFSET_SAMPLES,
                                APP_CFG_OFFSET_MID_COUNTS,
                                APP_CFG_OFFSET_MID_TOL);
  Board_Current_ResetPeaks();

  Foc_Openloop_Init(&s_ol, APP_CFG_TS_S);
  Board_Pwm_SetDutyUVW(0.5f, 0.5f, 0.5f);
  Board_Pwm_DisableOutput();

  g_app_stage = (uint8_t)APP_STAGE_IDLE;
  s_announced_stage = (uint8_t)APP_STAGE_IDLE;

  Board_Console_Print(
      "APP: idle cal=WAIT MOE=0; cmds: 1=start 0=stop ?=status F<Hz>=fCmd VWTEST=vw\r\n");
}

#if defined(APP_OPENLOOP_TEST)
void App_OpenloopDrag_TestRunPwmIsr(void)
{
  App_OnPwmIsr();
#if !defined(BOARD_DEADLINE_UNCONFIGURED)
  /* 健康路径先跑完；再计入本拍并按墙钟滞后评估硬截止（主机模型） */
  Board_Deadline_HostOnPwmPeriod();
  Board_Deadline_HostOnTick(HAL_GetTick());
#endif
}
#endif

void App_OpenloopDrag_Poll(void)
{
  /*
   * 边界：停止经软件环缓 → Feed → RequestStop；非独立急停。
   * 主循环须交错 PollHw 与短 TX，否则 FIFO 关闭时阻塞发送易 ORE 丢 '0'。
   * 停机判龄：即使 TIM1/ADC 回调全停，也按 HAL 毫秒推进过期锁存。
   */
  Board_Current_PollExpiry(HAL_GetTick());
  {
    uint8_t vbus_allow = 0U;
    if (((g_app_stage == (uint8_t)APP_STAGE_IDLE) ||
         (g_app_stage == (uint8_t)APP_STAGE_STOPPED)) &&
        (Board_Pwm_GetMoeHw() == 0U))
    {
      vbus_allow = 1U;
    }
    Board_Vbus_Poll(HAL_GetTick(), vbus_allow);
  }
  Board_Encoder_Poll();
#if defined(APP_OPENLOOP_TEST) && !defined(BOARD_DEADLINE_UNCONFIGURED)
  Board_Deadline_HostOnTick(HAL_GetTick());
#endif
  App_VwProbe_Poll(); /* 停止/过期；有截止资源时由独立定时关断 */
  App_OcSnap_PollClear();
  Board_UartRx_PollHw();
  App_HandleCommands();
  App_VwProbe_Poll();
  Board_UartRx_PollHw();
  Board_Console_Poll();
  Board_UartRx_PollHw();
  App_OcSnap_PollPrint();
  Board_UartRx_PollHw();
  App_PollQueryPrint();
  (void)App_VwProbe_PollQueryPrint();
  Board_UartRx_PollHw();
  Board_Console_Poll();

  if ((Board_Current_IsOffsetValid() != 0U) && (s_cal_ready_announced == 0U))
  {
    s_cal_ready_announced = 1U;
    g_app_cal_ready = 1U;
    Board_Console_Print("APP: cal=READY, send new start ('1' / g_app_dbg_start)\r\n");
  }

  App_EmitStageEvents();
  Board_UartRx_PollHw();
  App_HandleCommands();
  Board_UartRx_PollHw();
  App_PollQueryPrint();
  Board_Console_Poll();
}
