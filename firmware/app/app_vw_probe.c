/**
 * @file app_vw_probe.c
 * @brief VWTEST：共享限时通流动作；无合规截止资源时拒启
 */

#include "app_vw_probe.h"

#include "app_oc_snapshot.h"
#include "app_openloop_drag.h"
#include "board_console.h"
#include "board_current.h"
#include "board_deadline.h"
#include "board_pwm.h"
#include "foc_svpwm.h"

#include <stdio.h>
#include <string.h>

#if !defined(APP_OPENLOOP_TEST)
#include "main.h"
#include "cmsis_compiler.h"
#define VW_CRIT_ENTER() __disable_irq()
#define VW_CRIT_LEAVE() __enable_irq()
#else
extern uint32_t HAL_GetTick(void);
#define VW_CRIT_ENTER() do { } while (0)
#define VW_CRIT_LEAVE() do { } while (0)
#endif

typedef enum
{
  VW_ST_IDLE = 0,
  VW_ST_ARM_POS,
  VW_ST_RUN_POS,
  VW_ST_WAIT_ZERO,
  VW_ST_ARM_NEG,
  VW_ST_RUN_NEG,
  VW_ST_DONE
} VwState_t;

static volatile uint8_t s_active;
static volatile uint8_t s_moe_permit; /* 使能资格；撤销时先清，再清 MOE */
static volatile uint8_t s_has_result;
static volatile uint8_t s_request;
static volatile VwState_t s_state;
static uint32_t s_trial;
static uint32_t s_beat;
static uint32_t s_seg_beat;
static uint32_t s_moe_on_ms;
static uint32_t s_id_at_moe;
static uint32_t s_zero_wait_start_ms;
static uint8_t s_zero_streak;
static uint8_t s_seg_idx;
static App_VwSegRec_t s_segs[2];
static uint32_t s_seg_normal_beats = APP_CFG_VW_SEG_NORMAL_BEATS;

static uint8_t s_q_want;
static uint8_t s_q_seg;
static uint8_t s_q_line;

/* 硬截止 ISR 可能打断 TIM1：暂存 FOC 指针供关断时拉安全占空 */
static Foc_Openloop_t *s_ol_isr;
static float *s_v_cmd_isr;
static float *s_f_cmd_isr;

static const char *Vw_EndName(uint8_t r)
{
  switch (r)
  {
    case APP_VW_END_MAX_BEATS:     return "MAX";
    case APP_VW_END_STOP:          return "STOP";
    case APP_VW_END_OC:            return "OC";
    case APP_VW_END_CLIP:          return "CLIP";
    case APP_VW_END_SAMPLE_STALE:  return "STALE";
    case APP_VW_END_ZERO_TIMEOUT:  return "ZERO_TO";
    case APP_VW_END_GATE:          return "GATE";
    case APP_VW_END_NO_FLOW:       return "NO_FLOW";
    case APP_VW_END_ZERO_RECHECK:  return "ZERO_RE";
    case APP_VW_END_STALL_TIMEOUT: return "STALL_TO";
    case APP_VW_END_DONE:          return "DONE";
    default:                       return "?";
  }
}

static void Vw_ApplyFixed(Foc_Openloop_t *ol, float *v_cmd, float *f_cmd, float angle)
{
  *v_cmd = APP_CFG_VW_V_MAG_V;
  *f_cmd = 0.0f;
  Foc_Openloop_SetFixed(ol, angle, APP_CFG_VW_V_MAG_V);
  {
    float du, dv, dw;
    Foc_Svpwm_Run(ol->v_alpha, ol->v_beta, APP_CFG_VDC_V, &du, &dv, &dw);
    Board_Pwm_SetDutyUVW(du, dv, dw);
  }
}

static void Vw_HwOff(void)
{
  Board_Pwm_ClearMoe();
  Board_Pwm_SetDutyUVW(0.5f, 0.5f, 0.5f);
}

static uint8_t Vw_StopPending(void)
{
  return (g_app_dbg_stop != 0U) ? 1U : 0U;
}

static uint8_t Vw_SampleIsStale(void)
{
  uint8_t deny = (uint8_t)BOARD_CURRENT_START_DENY_NONE;
  if (Board_Current_CheckStartSample(HAL_GetTick(),
                                     APP_CFG_SAMPLE_START_MAX_AGE_MS,
                                     &deny) == 0U)
  {
    return (deny == (uint8_t)BOARD_CURRENT_START_DENY_STALE) ? 1U : 0U;
  }
  return 0U;
}

static uint8_t Vw_GateOk(void)
{
  uint8_t deny = (uint8_t)BOARD_CURRENT_START_DENY_NONE;
  if (Board_Current_IsOffsetValid() == 0U)
  {
    return 0U;
  }
  if (Vw_StopPending() != 0U)
  {
    return 0U;
  }
  if (Board_Current_CheckStartSample(HAL_GetTick(),
                                     APP_CFG_SAMPLE_START_MAX_AGE_MS,
                                     &deny) == 0U)
  {
    return 0U;
  }
  return 1U;
}

static void Vw_BeginSeg(uint8_t idx, int8_t dir)
{
  App_VwSegRec_t *seg = &s_segs[idx];
  memset(seg, 0, sizeof(*seg));
  seg->trial_id = s_trial;
  seg->direction = dir;
  seg->seg_start_beat = s_beat;
  seg->end_reason = (uint8_t)APP_VW_END_NONE;
  s_seg_idx = idx;
  s_seg_beat = 0U;
  s_moe_on_ms = HAL_GetTick();
  s_id_at_moe = Board_Current_GetCompleteGen();
}

static void Vw_FinishSeg(uint8_t reason)
{
  App_VwSegRec_t *seg = &s_segs[s_seg_idx];
  seg->seg_end_beat = s_beat;
  seg->moe_on_ms = s_moe_on_ms;
  seg->moe_off_ms = HAL_GetTick();
  seg->end_reason = reason;
}

static uint32_t Vw_LatchTargetBeat(uint8_t slot)
{
  uint32_t settle = APP_CFG_VW_SETTLE_BEATS;
  uint32_t span;
  uint32_t normal = s_seg_normal_beats;
  if (slot >= APP_CFG_VW_SAMPLES_PER_SEG)
  {
    return normal;
  }
  if (normal <= settle)
  {
    return settle;
  }
  span = normal - settle;
  return settle + (((uint32_t)slot + 1U) * span) / APP_CFG_VW_SAMPLES_PER_SEG;
}

static void Vw_TryLatchSample(uint8_t data_fresh)
{
  App_VwSegRec_t *seg;
  Board_CurrentObs_t obs;
  const Board_CurrentSample_t *sm;
  uint32_t ccr_u, ccr_v, ccr_w;
  App_VwSampleRec_t *dst;
  uint8_t slot;

  if ((data_fresh == 0U) || (Board_Pwm_GetMoeHw() == 0U))
  {
    return;
  }
  seg = &s_segs[s_seg_idx];
  slot = seg->n_samples;
  if (slot >= APP_CFG_VW_SAMPLES_PER_SEG)
  {
    return;
  }
  if (s_seg_beat < Vw_LatchTargetBeat(slot))
  {
    return;
  }
  if (Board_Current_GetCompleteGen() <= s_id_at_moe)
  {
    return;
  }
  if (Board_Current_TryCopyObs(&obs) == 0U)
  {
    return;
  }
  if (obs.update_ok == 0U)
  {
    return;
  }
  if ((seg->n_samples > 0U) &&
      (obs.record_id == seg->samples[seg->n_samples - 1U].record_id))
  {
    return;
  }
  sm = Board_Current_Get();
  if ((Board_Current_IsRawClipped(sm->raw_u) != 0U) ||
      (Board_Current_IsRawClipped(sm->raw_v) != 0U) ||
      (Board_Current_IsRawClipped(sm->raw_w) != 0U))
  {
    return;
  }
  Board_Pwm_GetCcrUVW(&ccr_u, &ccr_v, &ccr_w);
  dst = &seg->samples[seg->n_samples];
  dst->sample_beat = s_beat;
  dst->record_id = obs.record_id;
  dst->arr = Board_Pwm_GetArr();
  dst->ccr_u = ccr_u;
  dst->ccr_v = ccr_v;
  dst->ccr_w = ccr_w;
  dst->raw_u = obs.raw_u;
  dst->raw_v = obs.raw_v;
  dst->raw_w = obs.raw_w;
  dst->offset_u_mCnt = obs.offset_u_mCnt;
  dst->offset_v_mCnt = obs.offset_v_mCnt;
  dst->offset_w_mCnt = obs.offset_w_mCnt;
  dst->i_u_mA = obs.i_u_mA;
  dst->i_v_mA = obs.i_v_mA;
  dst->i_w_mA = obs.i_w_mA;
  dst->scale_uA = obs.a_per_count_uA;
  dst->cal = obs.offset_valid;
  dst->upd = obs.update_ok;
  dst->jeoc = obs.jeoc_mask;
  seg->n_samples++;
}

static uint8_t Vw_SampleClipped(void)
{
  const Board_CurrentSample_t *sm = Board_Current_Get();
  return ((Board_Current_IsRawClipped(sm->raw_u) != 0U) ||
          (Board_Current_IsRawClipped(sm->raw_v) != 0U) ||
          (Board_Current_IsRawClipped(sm->raw_w) != 0U)) ? 1U : 0U;
}

static uint8_t Vw_InZeroBand(void)
{
  const Board_CurrentSample_t *sm = Board_Current_Get();
  float band = APP_CFG_VW_ZERO_BAND_A;
  if ((sm->i_u_a > band) || (sm->i_u_a < -band)) { return 0U; }
  if ((sm->i_v_a > band) || (sm->i_v_a < -band)) { return 0U; }
  if ((sm->i_w_a > band) || (sm->i_w_a < -band)) { return 0U; }
  return 1U;
}

static uint8_t Vw_SegHasVwFlowEvidence(const App_VwSegRec_t *seg)
{
  uint8_t i, n_v = 0U, n_w = 0U;
  int32_t band_mA = (int32_t)(APP_CFG_VW_ZERO_BAND_A * 1000.0f + 0.5f);
  if ((seg == 0) || (band_mA < 1)) { return 0U; }
  for (i = 0U; i < seg->n_samples; i++)
  {
    int32_t av = seg->samples[i].i_v_mA;
    int32_t aw = seg->samples[i].i_w_mA;
    if (av < 0) { av = -av; }
    if (aw < 0) { aw = -aw; }
    if (av > band_mA) { n_v++; }
    if (aw > band_mA) { n_w++; }
  }
  return ((n_v >= APP_CFG_VW_FLOW_NEED_SAMPLES) &&
          (n_w >= APP_CFG_VW_FLOW_NEED_SAMPLES)) ? 1U : 0U;
}

static void Vw_RecordAbortReason(uint8_t reason)
{
  if ((s_state == VW_ST_RUN_POS) || (s_state == VW_ST_RUN_NEG))
  {
    if (s_segs[s_seg_idx].end_reason == (uint8_t)APP_VW_END_NONE)
    {
      Vw_FinishSeg(reason);
    }
  }
  else if ((s_state == VW_ST_WAIT_ZERO) || (s_state == VW_ST_ARM_NEG))
  {
    if (s_segs[1].end_reason == (uint8_t)APP_VW_END_NONE)
    {
      s_seg_idx = 1U;
      s_segs[1].trial_id = s_trial;
      s_segs[1].direction = -1;
      s_segs[1].seg_start_beat = s_beat;
      Vw_FinishSeg(reason);
    }
  }
  else if (s_state == VW_ST_ARM_POS)
  {
    if (s_segs[0].end_reason == (uint8_t)APP_VW_END_NONE)
    {
      s_seg_idx = 0U;
      s_segs[0].trial_id = s_trial;
      s_segs[0].direction = 1;
      s_segs[0].seg_start_beat = s_beat;
      Vw_FinishSeg(reason);
    }
  }
}

/**
 * 撤销许可 + 清 MOE：对使能路径不可分割。
 * 先失效 s_moe_permit/s_active，再 ClearMoe；之后 ISR 不得再 Enable。
 */
static void Vw_RevokePermitAndClearMoe(uint8_t reason)
{
  VW_CRIT_ENTER();
  s_moe_permit = 0U;
  s_active = 0U;
  s_request = 0U;
  Board_Deadline_Cancel();
  Board_Pwm_ClearMoe();
  VW_CRIT_LEAVE();

  Board_Pwm_SetDutyUVW(0.5f, 0.5f, 0.5f);
  if ((s_ol_isr != 0) && (s_v_cmd_isr != 0) && (s_f_cmd_isr != 0))
  {
    *s_v_cmd_isr = 0.0f;
    *s_f_cmd_isr = 0.0f;
    Foc_Openloop_SetFixed(s_ol_isr, 0.0f, 0.0f);
  }

  Vw_RecordAbortReason(reason);
  s_state = VW_ST_DONE;
  s_has_result = 1U;
  g_app_dbg_stop = 0U;
  g_app_stage = (uint8_t)APP_STAGE_STOPPED;
  if (g_app_stop_reason == (uint8_t)APP_STOP_NONE)
  {
    g_app_stop_reason = (uint8_t)APP_STOP_CMD;
  }
}

static void Vw_OnHardCutoff(void)
{
  /* 截止先到：整次试验唯一结果为 STALL_TO；已收口则仅保底清 MOE */
  if ((s_active == 0U) && (s_moe_permit == 0U))
  {
    if (Board_Pwm_GetMoeHw() != 0U)
    {
      Board_Pwm_ClearMoe();
    }
    return;
  }
  Vw_RevokePermitAndClearMoe((uint8_t)APP_VW_END_STALL_TIMEOUT);
}

static void Vw_Abort(Foc_Openloop_t *ol, float *v_cmd, float *f_cmd, uint8_t reason)
{
  s_ol_isr = ol;
  s_v_cmd_isr = v_cmd;
  s_f_cmd_isr = f_cmd;
  Vw_RevokePermitAndClearMoe(reason);
}

static uint8_t Vw_CheckClipOrStale(Foc_Openloop_t *ol, float *v_cmd, float *f_cmd,
                                   uint8_t data_fresh)
{
  if ((data_fresh != 0U) && (Vw_SampleClipped() != 0U))
  {
    Vw_Abort(ol, v_cmd, f_cmd, (uint8_t)APP_VW_END_CLIP);
    return 1U;
  }
  if (Vw_SampleIsStale() != 0U)
  {
    Vw_Abort(ol, v_cmd, f_cmd, (uint8_t)APP_VW_END_SAMPLE_STALE);
    return 1U;
  }
  return 0U;
}

/** 共享限时通流：装载硬截止后置一次 MOE */
static uint8_t Vw_TimedEnergize(Foc_Openloop_t *ol, float *v_cmd, float *f_cmd,
                                float angle, int8_t dir, uint8_t seg_idx,
                                uint8_t require_zero, uint8_t data_fresh)
{
  uint8_t ok = 0U;

  if (require_zero != 0U)
  {
    if ((data_fresh == 0U) || (Vw_InZeroBand() == 0U))
    {
      Vw_Abort(ol, v_cmd, f_cmd, (uint8_t)APP_VW_END_ZERO_RECHECK);
      return 0U;
    }
  }
  if (Vw_GateOk() == 0U)
  {
    Vw_Abort(ol, v_cmd, f_cmd, (uint8_t)APP_VW_END_GATE);
    return 0U;
  }

  Vw_ApplyFixed(ol, v_cmd, f_cmd, angle);

  VW_CRIT_ENTER();
  if ((s_active == 0U) || (s_moe_permit == 0U) || (Vw_StopPending() != 0U))
  {
    VW_CRIT_LEAVE();
    Vw_Abort(ol, v_cmd, f_cmd, (uint8_t)APP_VW_END_GATE);
    return 0U;
  }
  /* 使能前装载本段独立硬截止；若定时器已无法装载则失去置位资格 */
  Board_Deadline_ArmMs(APP_CFG_VW_HARD_CUTOFF_MS, Vw_OnHardCutoff);
  if (Board_Deadline_IsArmed() == 0U)
  {
    VW_CRIT_LEAVE();
    Vw_Abort(ol, v_cmd, f_cmd, (uint8_t)APP_VW_END_GATE);
    return 0U;
  }
  Vw_BeginSeg(seg_idx, dir);
  Board_Pwm_EnableOutput();
  ok = (Board_Pwm_GetMoeHw() != 0U) ? 1U : 0U;
  if (ok == 0U)
  {
    Board_Deadline_Cancel();
  }
  VW_CRIT_LEAVE();

  if (ok == 0U)
  {
    Vw_Abort(ol, v_cmd, f_cmd, (uint8_t)APP_VW_END_GATE);
  }
  return ok;
}

/**
 * 正常完成关断：先清 MOE，确认硬件关断后再取消截止。
 * 若清 MOE 过程中硬截止抢占并已收口，不得再写 MAX 或改状态。
 */
static void Vw_EndSegHealthy(Foc_Openloop_t *ol, float *v_cmd, float *f_cmd)
{
  Board_Pwm_ClearMoe();
  if (Board_Pwm_GetMoeHw() == 0U)
  {
    Board_Deadline_Cancel();
  }
  if ((s_active == 0U) || (s_moe_permit == 0U) || (s_state == VW_ST_DONE))
  {
    return;
  }
  if (s_segs[s_seg_idx].end_reason != (uint8_t)APP_VW_END_NONE)
  {
    return;
  }
  *v_cmd = 0.0f;
  *f_cmd = 0.0f;
  Foc_Openloop_SetFixed(ol, 0.0f, 0.0f);
  Board_Pwm_SetDutyUVW(0.5f, 0.5f, 0.5f);
  Vw_FinishSeg((uint8_t)APP_VW_END_MAX_BEATS);
}

void App_VwProbe_Init(void)
{
  Board_Deadline_Init();
  s_active = 0U;
  s_moe_permit = 0U;
  s_has_result = 0U;
  s_request = 0U;
  s_state = VW_ST_IDLE;
  s_trial = 0U;
  s_beat = 0U;
  s_seg_beat = 0U;
  s_q_want = 0U;
  s_q_seg = 0U;
  s_q_line = 0U;
  s_seg_normal_beats = APP_CFG_VW_SEG_NORMAL_BEATS;
  s_ol_isr = 0;
  s_v_cmd_isr = 0;
  s_f_cmd_isr = 0;
  memset(s_segs, 0, sizeof(s_segs));
}

uint8_t App_VwProbe_Request(void)
{
  if (s_active != 0U)
  {
    return 0U;
  }
  if (!((g_app_stage == (uint8_t)APP_STAGE_IDLE) ||
        (g_app_stage == (uint8_t)APP_STAGE_STOPPED)))
  {
    return 0U;
  }
  if (Board_Pwm_IsOutputEnabled() != 0U)
  {
    return 0U;
  }
  if (Vw_GateOk() == 0U)
  {
    return 0U;
  }
  if (Vw_StopPending() != 0U)
  {
    return 0U;
  }

  /* 无合规独立截止资源：消费请求，首次使能前拒绝；保留既有停机原因 */
  if (Board_Deadline_IsConfigured() == 0U)
  {
    VW_CRIT_ENTER();
    s_request = 0U;
    s_active = 0U;
    s_moe_permit = 0U;
    s_state = VW_ST_IDLE;
    VW_CRIT_LEAVE();
    Board_Pwm_ClearMoe();
    Board_Console_Print("APP: VWTEST rejected: 截止资源未配置\r\n");
    if (g_app_stage != (uint8_t)APP_STAGE_STOPPED)
    {
      g_app_stage = (uint8_t)APP_STAGE_STOPPED;
    }
    if (g_app_stop_reason == (uint8_t)APP_STOP_NONE)
    {
      g_app_stop_reason = (uint8_t)APP_STOP_CMD;
    }
    return 0U;
  }

  /* 只准备试次与两段槽；尚未置 MOE */
  s_trial++;
  memset(s_segs, 0, sizeof(s_segs));
  s_segs[0].trial_id = s_trial;
  s_segs[0].direction = 1;
  s_segs[1].trial_id = s_trial;
  s_segs[1].direction = -1;
  s_beat = 0U;
  s_seg_beat = 0U;
  s_zero_streak = 0U;
  s_q_want = 0U;
  s_has_result = 0U;

  VW_CRIT_ENTER();
  s_request = 1U;
  s_active = 1U;
  s_moe_permit = 1U;
  s_state = VW_ST_ARM_POS;
  g_app_stop_reason = (uint8_t)APP_STOP_NONE;
  g_app_stage = (uint8_t)APP_STAGE_VW;
  VW_CRIT_LEAVE();

  App_OcSnap_AllowNextFaultReplace();
  Board_Console_Print("APP: VWTEST armed (+pi/2 then -pi/2)\r\n");
  return 1U;
}

uint8_t App_VwProbe_IsActive(void) { return s_active; }
uint8_t App_VwProbe_HasResult(void) { return s_has_result; }
uint32_t App_VwProbe_GetTrialId(void) { return s_trial; }

const App_VwSegRec_t *App_VwProbe_GetSeg(uint8_t idx)
{
  if (idx > 1U) { return 0; }
  return &s_segs[idx];
}

void App_VwProbe_OnOvercurrent(void)
{
  if ((s_active == 0U) && (s_moe_permit == 0U))
  {
    return;
  }
  if ((s_state == VW_ST_RUN_POS) || (s_state == VW_ST_RUN_NEG))
  {
    if (s_segs[s_seg_idx].end_reason == (uint8_t)APP_VW_END_NONE)
    {
      Vw_FinishSeg((uint8_t)APP_VW_END_OC);
    }
  }
  VW_CRIT_ENTER();
  s_moe_permit = 0U;
  s_active = 0U;
  s_request = 0U;
  Board_Deadline_Cancel();
  VW_CRIT_LEAVE();
  s_state = VW_ST_DONE;
  s_has_result = 1U;
  g_app_stage = (uint8_t)APP_STAGE_STOPPED;
}

void App_VwProbe_Poll(void)
{
  if ((s_active == 0U) && (s_moe_permit == 0U))
  {
    if ((g_app_stage == (uint8_t)APP_STAGE_STOPPED) &&
        (s_has_result != 0U) && (Board_Pwm_GetMoeHw() != 0U))
    {
      Vw_HwOff();
    }
    return;
  }

  if (Vw_StopPending() != 0U)
  {
    Vw_RevokePermitAndClearMoe((uint8_t)APP_VW_END_STOP);
    return;
  }
  if (Vw_SampleIsStale() != 0U)
  {
    Vw_RevokePermitAndClearMoe((uint8_t)APP_VW_END_SAMPLE_STALE);
    return;
  }
  /* 硬截止由已配置的独立定时执行；未配置时 Request 已拒启 */
}

uint8_t App_VwProbe_OnPwmIsr(Foc_Openloop_t *ol,
                             float *v_cmd,
                             float *f_cmd,
                             uint8_t data_fresh)
{
  s_ol_isr = ol;
  s_v_cmd_isr = v_cmd;
  s_f_cmd_isr = f_cmd;

  if ((s_active == 0U) || (s_moe_permit == 0U))
  {
    if ((g_app_stage == (uint8_t)APP_STAGE_STOPPED) &&
        (s_has_result != 0U) && (Board_Pwm_GetMoeHw() != 0U))
    {
      Board_Pwm_ClearMoe();
    }
    return 0U;
  }
  if ((ol == 0) || (v_cmd == 0) || (f_cmd == 0))
  {
    return 0U;
  }

  s_beat++;

  if (Vw_StopPending() != 0U)
  {
    Vw_Abort(ol, v_cmd, f_cmd, (uint8_t)APP_VW_END_STOP);
    return 1U;
  }
  if (Vw_SampleIsStale() != 0U)
  {
    Vw_Abort(ol, v_cmd, f_cmd, (uint8_t)APP_VW_END_SAMPLE_STALE);
    return 1U;
  }

  /* 硬截止已清 MOE：消费请求，不得再使能 */
  if ((Board_Pwm_GetMoeHw() == 0U) &&
      ((s_state == VW_ST_RUN_POS) || (s_state == VW_ST_RUN_NEG)))
  {
    Vw_Abort(ol, v_cmd, f_cmd, (uint8_t)APP_VW_END_STALL_TIMEOUT);
    return 1U;
  }

  switch (s_state)
  {
    case VW_ST_ARM_POS:
      if (Vw_TimedEnergize(ol, v_cmd, f_cmd,
                           APP_CFG_VW_ANGLE_POS_RAD, 1, 0U,
                           0U, data_fresh) != 0U)
      {
        s_state = VW_ST_RUN_POS;
      }
      break;

    case VW_ST_RUN_POS:
    case VW_ST_RUN_NEG:
      s_seg_beat++;
      Vw_ApplyFixed(ol, v_cmd, f_cmd,
                    (s_state == VW_ST_RUN_POS) ?
                    APP_CFG_VW_ANGLE_POS_RAD : APP_CFG_VW_ANGLE_NEG_RAD);
      /* 矢量写期间硬截止可能已收口：不得继续锁样/转反向 */
      if ((s_active == 0U) || (s_moe_permit == 0U) || (s_state == VW_ST_DONE))
      {
        break;
      }
      if (Vw_CheckClipOrStale(ol, v_cmd, f_cmd, data_fresh) != 0U)
      {
        break;
      }
      Vw_TryLatchSample(data_fresh);

      if (s_seg_beat >= s_seg_normal_beats)
      {
        Vw_EndSegHealthy(ol, v_cmd, f_cmd);
        if ((s_active == 0U) || (s_moe_permit == 0U) || (s_state == VW_ST_DONE))
        {
          break;
        }
        if (s_segs[s_seg_idx].end_reason != (uint8_t)APP_VW_END_MAX_BEATS)
        {
          break;
        }
        if (s_state == VW_ST_RUN_POS)
        {
          if (Vw_SegHasVwFlowEvidence(&s_segs[0]) == 0U)
          {
            s_segs[0].end_reason = (uint8_t)APP_VW_END_NO_FLOW;
            Vw_RevokePermitAndClearMoe((uint8_t)APP_VW_END_NO_FLOW);
            break;
          }
          s_state = VW_ST_WAIT_ZERO;
          s_zero_wait_start_ms = HAL_GetTick();
          s_zero_streak = 0U;
        }
        else
        {
          VW_CRIT_ENTER();
          s_moe_permit = 0U;
          s_active = 0U;
          s_request = 0U;
          if (Board_Pwm_GetMoeHw() == 0U)
          {
            Board_Deadline_Cancel();
          }
          VW_CRIT_LEAVE();
          s_state = VW_ST_DONE;
          s_has_result = 1U;
          g_app_stage = (uint8_t)APP_STAGE_STOPPED;
          g_app_stop_reason = (uint8_t)APP_STOP_CMD;
        }
      }
      break;

    case VW_ST_WAIT_ZERO:
      Board_Pwm_ClearMoe();
      *v_cmd = 0.0f;
      *f_cmd = 0.0f;
      Board_Pwm_SetDutyUVW(0.5f, 0.5f, 0.5f);
      if (Vw_CheckClipOrStale(ol, v_cmd, f_cmd, data_fresh) != 0U)
      {
        break;
      }
      if ((HAL_GetTick() - s_zero_wait_start_ms) > APP_CFG_VW_ZERO_WAIT_MAX_MS)
      {
        Vw_Abort(ol, v_cmd, f_cmd, (uint8_t)APP_VW_END_ZERO_TIMEOUT);
        break;
      }
      if (data_fresh != 0U)
      {
        s_zero_streak = (Vw_InZeroBand() != 0U) ?
                        (uint8_t)(s_zero_streak + 1U) : 0U;
      }
      if (s_zero_streak >= APP_CFG_VW_ZERO_NEED_COMPLETE)
      {
        s_state = VW_ST_ARM_NEG;
      }
      break;

    case VW_ST_ARM_NEG:
      if (Vw_CheckClipOrStale(ol, v_cmd, f_cmd, data_fresh) != 0U)
      {
        break;
      }
      if (Vw_TimedEnergize(ol, v_cmd, f_cmd,
                           APP_CFG_VW_ANGLE_NEG_RAD, -1, 1U,
                           1U, data_fresh) != 0U)
      {
        s_state = VW_ST_RUN_NEG;
      }
      break;

    default:
      s_active = 0U;
      s_moe_permit = 0U;
      break;
  }

  return 1U;
}

void App_VwProbe_BeginQueryPrint(void)
{
  if (s_has_result == 0U) { s_q_want = 0U; return; }
  s_q_want = 1U;
  s_q_seg = 0U;
  s_q_line = 0U;
}

uint8_t App_VwProbe_QueryPrintBusy(void) { return s_q_want; }

uint8_t App_VwProbe_PollQueryPrint(void)
{
  char line[280];
  int n;
  const App_VwSegRec_t *seg;
  const App_VwSampleRec_t *sm;

  if (s_q_want == 0U) { return 0U; }
  if (s_q_seg > 1U) { s_q_want = 0U; return 0U; }
  seg = &s_segs[s_q_seg];

  if (s_q_line == 0U)
  {
    uint32_t on_beats = 0U, dur_ms = 0U;
    uint32_t max_ms = APP_CFG_VW_HARD_CUTOFF_MS;
    if (seg->seg_end_beat >= seg->seg_start_beat)
    {
      on_beats = seg->seg_end_beat - seg->seg_start_beat;
    }
    if (seg->moe_off_ms >= seg->moe_on_ms)
    {
      dur_ms = seg->moe_off_ms - seg->moe_on_ms;
    }
    n = snprintf(line, sizeof(line),
                 "APP: VW_SEG trial=%lu dir=%+d beats=%lu..%lu "
                 "onBeats=%lu durMs=%lu moeMs=%lu..%lu "
                 "normalBeats=%lu maxBeats=%lu maxMs=%lu basis=%luHz end=%s n=%u\r\n",
                 (unsigned long)seg->trial_id, (int)seg->direction,
                 (unsigned long)seg->seg_start_beat,
                 (unsigned long)seg->seg_end_beat,
                 (unsigned long)on_beats, (unsigned long)dur_ms,
                 (unsigned long)seg->moe_on_ms,
                 (unsigned long)seg->moe_off_ms,
                 (unsigned long)APP_CFG_VW_SEG_NORMAL_BEATS,
                 (unsigned long)APP_CFG_VW_SEG_MAX_BEATS,
                 (unsigned long)max_ms, (unsigned long)APP_CFG_PWM_HZ,
                 Vw_EndName(seg->end_reason), (unsigned)seg->n_samples);
    if ((n <= 0) || (n >= (int)sizeof(line))) { s_q_want = 0U; return 0U; }
    if (Board_Console_TryPrint(line) == 0U) { return 1U; }
    s_q_line = 1U;
  }

  while (s_q_line <= seg->n_samples)
  {
    sm = &seg->samples[s_q_line - 1U];
    n = snprintf(line, sizeof(line),
                 "APP: VW_SAMP trial=%lu dir=%+d beat=%lu id=%lu "
                 "arr=%lu ccr=%lu/%lu/%lu raw=%u/%u/%u "
                 "off_mCnt=%ld/%ld/%ld I_mA=%ld/%ld/%ld "
                 "scale_uA=%ld cal=%u upd=%u jeoc=0x%02X\r\n",
                 (unsigned long)seg->trial_id, (int)seg->direction,
                 (unsigned long)sm->sample_beat, (unsigned long)sm->record_id,
                 (unsigned long)sm->arr, (unsigned long)sm->ccr_u,
                 (unsigned long)sm->ccr_v, (unsigned long)sm->ccr_w,
                 (unsigned)sm->raw_u, (unsigned)sm->raw_v, (unsigned)sm->raw_w,
                 (long)sm->offset_u_mCnt, (long)sm->offset_v_mCnt,
                 (long)sm->offset_w_mCnt, (long)sm->i_u_mA, (long)sm->i_v_mA,
                 (long)sm->i_w_mA, (long)sm->scale_uA,
                 (unsigned)sm->cal, (unsigned)sm->upd, (unsigned)sm->jeoc);
    if ((n <= 0) || (n >= (int)sizeof(line))) { s_q_want = 0U; return 0U; }
    if (Board_Console_TryPrint(line) == 0U) { return 1U; }
    s_q_line++;
  }
  s_q_seg++;
  s_q_line = 0U;
  if (s_q_seg > 1U) { s_q_want = 0U; return 0U; }
  return 1U;
}

#if defined(APP_OPENLOOP_TEST)
void App_VwProbe_HostSetSegMaxBeats(uint32_t beats)
{
  /* 仅钉死正常拍数；硬截止始终 APP_CFG_VW_HARD_CUTOFF_MS */
  s_seg_normal_beats = (beats > 0U) ? beats : 1U;
}

uint32_t App_VwProbe_HostGetSegMaxBeats(void)
{
  return s_seg_normal_beats;
}
#endif
