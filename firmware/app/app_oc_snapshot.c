/**
 * @file app_oc_snapshot.c
 * @brief 首次过流快照 seqlock 发布/读取/清除 + OC_SNAP 打印状态机
 *
 * 并发：单核；ISR 写、主循环读/清。清除持 live 写锁时 ISR 只写 shadow。
 * 不长期关 TIM1；MOE 清除在 Publish 之前由应用完成，本模块不延后 MOE。
 */

#include "app_oc_snapshot.h"

#include "board_console.h"
#include "board_current.h"

#include <stdio.h>
#include <string.h>

#if !defined(APP_OC_SNAP_TEST)
#include "main.h"
#endif

volatile App_OcSnapshot_t g_app_oc_snap;
volatile uint32_t g_app_oc_snap_seq;
volatile uint8_t g_app_oc_snap_clear;

static volatile uint8_t s_ready;
static volatile uint8_t s_clear_pending;
static volatile uint8_t s_print_pending;
static volatile uint32_t s_record_seq;
static volatile uint32_t s_clear_upto;

/* 清除持锁期间 ISR 发布的暂存；commit 前 live 可被安全擦除 */
static volatile uint8_t s_shadow_valid;
static App_OcSnapshot_t s_shadow;

static uint8_t s_oc_print_line;
/* 在途三行绑定的快照副本；换新 id 时不得打断，完成后可 rearm */
static App_OcSnapshot_t s_print_copy;
static uint8_t s_print_have_copy;
static uint8_t s_print_rearm;
/* 成功启动后置 1：下一笔 PublishFirst 可覆盖旧历史（不擦内容直至新故障写入） */
static uint8_t s_permit_replace;

/** 为新记录请求打印：若旧三行在途则等完成后再打，不重置行进度、不清 pending */
static void App_OcSnap_ArmPrintForNewRecord(void)
{
  if ((s_print_pending != 0U) && (s_print_have_copy != 0U))
  {
    s_print_rearm = 1U;
    return;
  }
  s_print_pending = 1U;
  s_oc_print_line = 0U;
  s_print_have_copy = 0U;
  s_print_rearm = 0U;
}

volatile App_OcSnap_ClearEraseGate_t App_OcSnap_ClearEraseGate;

#if defined(APP_OC_SNAP_TEST)
volatile App_OcSnap_TestHook_t App_OcSnap_Hook_AfterClearSeqBegin;
volatile App_OcSnap_TestHook_t App_OcSnap_Hook_AfterClearDecide;
volatile App_OcSnap_TestHook_t App_OcSnap_Hook_DuringClearErase;
volatile App_OcSnap_TestHook_t App_OcSnap_Hook_BeforeClearSeqEnd;
volatile App_OcSnap_TestHook_t App_OcSnap_Hook_DuringClearStatusUpdate;
volatile App_OcSnap_TestHook_t App_OcSnap_Hook_AfterPublishSeqBegin;
volatile App_OcSnap_TestHook_t App_OcSnap_Hook_BeforePublishSeqEnd;
volatile App_OcSnap_TestHook_t App_OcSnap_Hook_AfterPrintLine;

static void App_OcSnap_Dmb(void)
{
  __asm__ __volatile__("" ::: "memory");
}
#else
static void App_OcSnap_Dmb(void)
{
  __DMB();
}
#endif

static void App_OcSnap_SeqBeginWrite(void)
{
  g_app_oc_snap_seq++;
  App_OcSnap_Dmb();
}

static void App_OcSnap_SeqEndWrite(void)
{
  App_OcSnap_Dmb();
  g_app_oc_snap_seq++;
}

static const char *OcSnap_StageName(uint8_t stage)
{
  switch (stage)
  {
    case 0U: return "BOOT";
    case 1U: return "IDLE";
    case 2U: return "ALIGN";
    case 3U: return "RAMP";
    case 4U: return "RUN";
    case 5U: return "STOPPED";
    default: return "?";
  }
}

static const char *OcSnap_StopName(uint8_t reason)
{
  switch (reason)
  {
    case 0U: return "NONE";
    case 1U: return "CMD";
    case 2U: return "TIMEOUT";
    case 3U: return "OC_U";
    case 4U: return "OC_V";
    case 5U: return "OC_W";
    default: return "?";
  }
}

static void App_OcSnap_FillRecord(App_OcSnapshot_t *dst,
                                  const App_OcSnapPreMoe_t *pre_moe,
                                  uint32_t ccr_u,
                                  uint32_t ccr_v,
                                  uint32_t ccr_w,
                                  uint32_t arr,
                                  uint8_t stop_reason,
                                  uint8_t trip_phase,
                                  uint8_t data_fresh,
                                  uint8_t stage_before,
                                  uint32_t stage_elapsed_ms,
                                  uint32_t tick_ms,
                                  float v_cmd,
                                  float f_cmd,
                                  float theta_rad,
                                  float i_trip_a,
                                  uint32_t new_id)
{
  const Board_CurrentSample_t *s = Board_Current_Get();
  float off_u;
  float off_v;
  float off_w;
  float scale;

  Board_Current_GetOffsets(&off_u, &off_v, &off_w);
  scale = Board_Current_GetAmpPerCount();

  dst->stop_reason = stop_reason;
  dst->stage_before = stage_before;
  dst->moe_sw_before = pre_moe->moe_sw;
  dst->moe_hw_before = pre_moe->moe_hw;
  dst->data_fresh = data_fresh;
  dst->update_ok = data_fresh;
  dst->jeoc_mask = Board_Current_GetLastJeocMask();
  dst->same_trigger_proven = 0U;
  dst->trip_phase = trip_phase;
  dst->offset_valid = Board_Current_IsOffsetValid();
  dst->record_id = new_id;
  dst->tick_ms = tick_ms;
  dst->stage_elapsed_ms = stage_elapsed_ms;
  dst->v_cmd_mV = (int32_t)(v_cmd * 1000.0f);
  dst->f_cmd_mHz = (int32_t)(f_cmd * 1000.0f);
  dst->theta_mrad = (int32_t)(theta_rad * 1000.0f);
  dst->raw_u = s->raw_u;
  dst->raw_v = s->raw_v;
  dst->raw_w = s->raw_w;
  dst->offset_u_mCnt = (int32_t)(off_u * 1000.0f);
  dst->offset_v_mCnt = (int32_t)(off_v * 1000.0f);
  dst->offset_w_mCnt = (int32_t)(off_w * 1000.0f);
  dst->i_u_mA = (int32_t)(s->i_u_a * 1000.0f);
  dst->i_v_mA = (int32_t)(s->i_v_a * 1000.0f);
  dst->i_w_mA = (int32_t)(s->i_w_a * 1000.0f);
  dst->i_trip_mA = (int32_t)(i_trip_a * 1000.0f);
  dst->a_per_count_uA = (int32_t)(scale * 1000000.0f);
  dst->ccr_u_before = ccr_u;
  dst->ccr_v_before = ccr_v;
  dst->ccr_w_before = ccr_w;
  dst->arr = arr;
  dst->latched = 1U;
}

/**
 * 将 shadow 提交到 live。ISR 可能在拷贝中途改写 shadow：
 * 仅当提交的 record_id 仍与 shadow 一致时才清 valid；否则重试。
 */
static void App_OcSnap_CommitShadowIfAny(void)
{
  while (s_shadow_valid != 0U)
  {
    App_OcSnapshot_t local;
    uint32_t id;

    local = s_shadow;
    App_OcSnap_Dmb();
    id = local.record_id;
    if ((s_shadow_valid == 0U) || (s_shadow.record_id != id) || (local.latched == 0U))
    {
      continue;
    }

    g_app_oc_snap = local;
    s_record_seq = id;
    s_ready = 1U;
    App_OcSnap_ArmPrintForNewRecord();
    App_OcSnap_Dmb();

    if (s_shadow.record_id == id)
    {
      s_shadow_valid = 0U;
      App_OcSnap_Dmb();
    }
    /* else：更新的 shadow 仍 valid，循环再提交 */
  }
}

void App_OcSnap_Init(void)
{
  g_app_oc_snap_seq = 0U;
  s_ready = 0U;
  s_clear_pending = 0U;
  s_print_pending = 0U;
  s_record_seq = 0U;
  s_clear_upto = 0U;
  s_shadow_valid = 0U;
  s_oc_print_line = 0U;
  s_print_have_copy = 0U;
  s_print_rearm = 0U;
  s_permit_replace = 0U;
  memset((void *)&s_print_copy, 0, sizeof(s_print_copy));
  g_app_oc_snap_clear = 0U;
  memset((void *)&g_app_oc_snap, 0, sizeof(g_app_oc_snap));
  memset((void *)&s_shadow, 0, sizeof(s_shadow));
#if defined(APP_OC_SNAP_TEST)
  App_OcSnap_Hook_AfterClearSeqBegin = 0;
  App_OcSnap_Hook_AfterClearDecide = 0;
  App_OcSnap_Hook_DuringClearErase = 0;
  App_OcSnap_Hook_BeforeClearSeqEnd = 0;
  App_OcSnap_Hook_DuringClearStatusUpdate = 0;
  App_OcSnap_Hook_AfterPublishSeqBegin = 0;
  App_OcSnap_Hook_BeforePublishSeqEnd = 0;
  App_OcSnap_Hook_AfterPrintLine = 0;
#endif
  App_OcSnap_ClearEraseGate = 0;
}

void App_OcSnap_RequestClear(void)
{
  s_clear_upto = s_record_seq;
  s_clear_pending = 1U;
  g_app_oc_snap_clear = 0U;
}

uint8_t App_OcSnap_IsClearPending(void)
{
  return s_clear_pending;
}

uint8_t App_OcSnap_IsReady(void)
{
  return s_ready;
}

uint8_t App_OcSnap_IsStartAllowed(void)
{
  /* 启动与历史可读/打印解耦：仅报告显式清除是否仍在进行 */
  return (s_clear_pending == 0U) ? 1U : 0U;
}

void App_OcSnap_AllowNextFaultReplace(void)
{
  s_permit_replace = 1U;
}

void App_OcSnap_PollClear(void)
{
  uint32_t spins = 0U;
  uint32_t id;
  uint8_t erase;

  if (g_app_oc_snap_clear != 0U)
  {
    s_clear_upto = s_record_seq;
    s_clear_pending = 1U;
    g_app_oc_snap_clear = 0U;
  }

  if (s_clear_pending == 0U)
  {
    return;
  }

  while (((g_app_oc_snap_seq & 1U) != 0U) && (spins < 10000U))
  {
    spins++;
  }
  if ((g_app_oc_snap_seq & 1U) != 0U)
  {
    return;
  }

  /* 清除方取得 live 所有权（奇数 seq）；期间 ISR 只写 shadow */
  App_OcSnap_SeqBeginWrite();
#if defined(APP_OC_SNAP_TEST)
  if (App_OcSnap_Hook_AfterClearSeqBegin != 0)
  {
    App_OcSnap_Hook_AfterClearSeqBegin();
  }
#endif

  id = g_app_oc_snap.record_id;
  erase = ((s_ready == 0U) || (id <= s_clear_upto)) ? 1U : 0U;

  /* 若 ISR 已经 shadow 排队新故障，仍可擦 live 旧记录，稍后 commit */
  if ((s_shadow_valid != 0U) && (s_shadow.record_id > s_clear_upto))
  {
    erase = 1U;
  }

  /*
   * 最终许可与清除一致：门控拒绝则不擦 live。
   * shadow 仍走后续 Commit，保证并发新故障优先；关中断/持锁窗口仍有界。
   */
  if ((erase != 0U) && (App_OcSnap_ClearEraseGate != 0) &&
      (App_OcSnap_ClearEraseGate() == 0U))
  {
    erase = 0U;
  }

#if defined(APP_OC_SNAP_TEST)
  if ((erase != 0U) && (App_OcSnap_Hook_AfterClearDecide != 0))
  {
    App_OcSnap_Hook_AfterClearDecide();
  }
#endif

  if (erase != 0U)
  {
    memset((void *)&g_app_oc_snap, 0, sizeof(g_app_oc_snap));
    s_ready = 0U;
    s_print_pending = 0U;
    s_oc_print_line = 0U;
    s_print_have_copy = 0U;
    s_print_rearm = 0U;
#if defined(APP_OC_SNAP_TEST)
    /* 擦除动作中：ISR 发布进入 shadow，不得写半清的 live */
    if (App_OcSnap_Hook_DuringClearErase != 0)
    {
      App_OcSnap_Hook_DuringClearErase();
    }
#endif
  }

  /*
   * 所有权释放闭环：
   * Commit 见空 →（窗口）ISR 可写 shadow → SeqEnd 后若 shadow 仍 valid，
   * 再取回写锁提交，直到 shadow 空且 seq 为偶数。不得把故障留在 shadow。
   */
  for (;;)
  {
    App_OcSnap_CommitShadowIfAny();
#if defined(APP_OC_SNAP_TEST)
    if (App_OcSnap_Hook_BeforeClearSeqEnd != 0)
    {
      App_OcSnap_Hook_BeforeClearSeqEnd();
    }
#endif
    App_OcSnap_SeqEndWrite();
    if (s_shadow_valid == 0U)
    {
      break;
    }
    App_OcSnap_SeqBeginWrite();
  }

#if defined(APP_OC_SNAP_TEST)
  if (App_OcSnap_Hook_DuringClearStatusUpdate != 0)
  {
    App_OcSnap_Hook_DuringClearStatusUpdate();
  }
#endif

  s_clear_pending = 0U;
}

uint8_t App_OcSnap_PublishFirst(const App_OcSnapPreMoe_t *pre_moe,
                                uint32_t ccr_u,
                                uint32_t ccr_v,
                                uint32_t ccr_w,
                                uint32_t arr,
                                uint8_t stop_reason,
                                uint8_t trip_phase,
                                uint8_t data_fresh,
                                uint8_t stage_before,
                                uint32_t stage_elapsed_ms,
                                uint32_t tick_ms,
                                float v_cmd,
                                float f_cmd,
                                float theta_rad,
                                float i_trip_a)
{
  uint32_t new_id;
  uint8_t clear_owns;

  if (pre_moe == 0)
  {
    return 0U;
  }

  /*
   * 同轮首次保留：已有记录且未显式清除、未允许新一轮替换 → 拒绝覆盖。
   * 成功启动后 AllowNextFaultReplace 允许下一笔真实 OC 以新 id 替换。
   */
  if ((s_ready != 0U) && (s_clear_pending == 0U) && (s_shadow_valid == 0U) &&
      (s_permit_replace == 0U))
  {
    return 0U;
  }

  new_id = s_record_seq + 1U;
  clear_owns = ((g_app_oc_snap_seq & 1U) != 0U) ? 1U : 0U;

  if (clear_owns != 0U)
  {
    /* 清除持有 live：完整记录进 shadow，不改 seq，不延迟调用方（MOE 已在外完成） */
    App_OcSnap_FillRecord(&s_shadow,
                          pre_moe, ccr_u, ccr_v, ccr_w, arr,
                          stop_reason, trip_phase, data_fresh,
                          stage_before, stage_elapsed_ms, tick_ms,
                          v_cmd, f_cmd, theta_rad, i_trip_a, new_id);
    s_record_seq = new_id;
    s_shadow_valid = 1U;
    s_permit_replace = 0U;
    App_OcSnap_Dmb();
    return 1U;
  }

  App_OcSnap_SeqBeginWrite();
#if defined(APP_OC_SNAP_TEST)
  if (App_OcSnap_Hook_AfterPublishSeqBegin != 0)
  {
    App_OcSnap_Hook_AfterPublishSeqBegin();
  }
#endif

  App_OcSnap_FillRecord((App_OcSnapshot_t *)&g_app_oc_snap,
                        pre_moe, ccr_u, ccr_v, ccr_w, arr,
                        stop_reason, trip_phase, data_fresh,
                        stage_before, stage_elapsed_ms, tick_ms,
                        v_cmd, f_cmd, theta_rad, i_trip_a, new_id);

  s_record_seq = new_id;
  s_ready = 1U;
  s_permit_replace = 0U;
  App_OcSnap_ArmPrintForNewRecord();

#if defined(APP_OC_SNAP_TEST)
  if (App_OcSnap_Hook_BeforePublishSeqEnd != 0)
  {
    App_OcSnap_Hook_BeforePublishSeqEnd();
  }
#endif
  App_OcSnap_SeqEndWrite();
  return 1U;
}

uint8_t App_OcSnap_TryRead(App_OcSnapshot_t *out)
{
  uint32_t s1;
  uint32_t s2;
  uint32_t tries = 0U;

  if (out == 0)
  {
    return 0U;
  }

  do
  {
    s1 = g_app_oc_snap_seq;
    if ((s1 & 1U) != 0U)
    {
      tries++;
      continue;
    }
    *out = g_app_oc_snap;
    App_OcSnap_Dmb();
    s2 = g_app_oc_snap_seq;
    if ((s1 == s2) && ((s2 & 1U) == 0U) && (out->latched != 0U))
    {
      return 1U;
    }
    tries++;
  } while (tries < 32U);

  return 0U;
}

uint8_t App_OcSnap_IsPrintPending(void)
{
  return s_print_pending;
}

void App_OcSnap_MarkPrintDone(void)
{
  s_print_pending = 0U;
  s_print_have_copy = 0U;
}

void App_OcSnap_ResetPrintProgress(void)
{
  s_oc_print_line = 0U;
  s_print_have_copy = 0U;
  s_print_rearm = 0U;
}

uint8_t App_OcSnap_GetPrintLine(void)
{
  return s_oc_print_line;
}

void App_OcSnap_PollPrint(void)
{
  char line[220];
  int n;
  const char *fresh;
  uint32_t done_id;

  if (App_OcSnap_IsPrintPending() == 0U)
  {
    return;
  }

  /* 三行绑定同一份副本；中途 live 换 id 不影响本趟输出 */
  if (s_print_have_copy == 0U)
  {
    if (App_OcSnap_TryRead(&s_print_copy) == 0U)
    {
      return;
    }
    s_print_have_copy = 1U;
  }

  fresh = (s_print_copy.data_fresh != 0U) ? "1" : "0";

  if (s_oc_print_line == 0U)
  {
    n = snprintf(line, sizeof(line),
                 "OC_SNAP1 id=%lu stop=%s stg=%s el=%lums trip=%u dataFresh=%s upd=%u "
                 "jeoc=0x%02X sameTrig=%u moeSW=%u moeHW=%u\r\n",
                 (unsigned long)s_print_copy.record_id,
                 OcSnap_StopName(s_print_copy.stop_reason),
                 OcSnap_StageName(s_print_copy.stage_before),
                 (unsigned long)s_print_copy.stage_elapsed_ms,
                 (unsigned)s_print_copy.trip_phase,
                 fresh,
                 (unsigned)s_print_copy.update_ok,
                 (unsigned)s_print_copy.jeoc_mask,
                 (unsigned)s_print_copy.same_trigger_proven,
                 (unsigned)s_print_copy.moe_sw_before,
                 (unsigned)s_print_copy.moe_hw_before);
    if ((n <= 0) || (n >= (int)sizeof(line)))
    {
      return;
    }
    if (Board_Console_TryPrint(line) == 0U)
    {
      return;
    }
    s_oc_print_line = 1U;
#if defined(APP_OC_SNAP_TEST)
    if (App_OcSnap_Hook_AfterPrintLine != 0)
    {
      App_OcSnap_Hook_AfterPrintLine();
    }
#endif
  }

  if (s_oc_print_line == 1U)
  {
    n = snprintf(line, sizeof(line),
                 "OC_SNAP2 id=%lu V=%ldmV f=%ldmHz th=%ldmrad "
                 "raw=%u/%u/%u off_m=%ld/%ld/%ld "
                 "I_mA=%ld/%ld/%ld lim=%ldmA scale_uA=%ld\r\n",
                 (unsigned long)s_print_copy.record_id,
                 (long)s_print_copy.v_cmd_mV,
                 (long)s_print_copy.f_cmd_mHz,
                 (long)s_print_copy.theta_mrad,
                 (unsigned)s_print_copy.raw_u,
                 (unsigned)s_print_copy.raw_v,
                 (unsigned)s_print_copy.raw_w,
                 (long)s_print_copy.offset_u_mCnt,
                 (long)s_print_copy.offset_v_mCnt,
                 (long)s_print_copy.offset_w_mCnt,
                 (long)s_print_copy.i_u_mA,
                 (long)s_print_copy.i_v_mA,
                 (long)s_print_copy.i_w_mA,
                 (long)s_print_copy.i_trip_mA,
                 (long)s_print_copy.a_per_count_uA);
    if ((n <= 0) || (n >= (int)sizeof(line)))
    {
      return;
    }
    if (Board_Console_TryPrint(line) == 0U)
    {
      return;
    }
    s_oc_print_line = 2U;
#if defined(APP_OC_SNAP_TEST)
    if (App_OcSnap_Hook_AfterPrintLine != 0)
    {
      App_OcSnap_Hook_AfterPrintLine();
    }
#endif
  }

  if (s_oc_print_line == 2U)
  {
    n = snprintf(line, sizeof(line),
                 "OC_SNAP3 id=%lu ccrUVW=%lu/%lu/%lu arr=%lu tick=%lu "
                 "note=dataFresh_ne_sameTrigger\r\n",
                 (unsigned long)s_print_copy.record_id,
                 (unsigned long)s_print_copy.ccr_u_before,
                 (unsigned long)s_print_copy.ccr_v_before,
                 (unsigned long)s_print_copy.ccr_w_before,
                 (unsigned long)s_print_copy.arr,
                 (unsigned long)s_print_copy.tick_ms);
    if ((n <= 0) || (n >= (int)sizeof(line)))
    {
      return;
    }
    if (Board_Console_TryPrint(line) == 0U)
    {
      return;
    }
    done_id = s_print_copy.record_id;
    s_oc_print_line = 0U;
    App_OcSnap_MarkPrintDone();

    /* 旧 id 打完不得吞掉新 id：rearm 或 live 已是更新记录则再开一趟 */
    if (s_print_rearm != 0U)
    {
      s_print_rearm = 0U;
      s_print_pending = 1U;
    }
    else
    {
      App_OcSnapshot_t live;
      if ((App_OcSnap_TryRead(&live) != 0U) && (live.record_id != done_id))
      {
        s_print_pending = 1U;
      }
    }
  }
}
