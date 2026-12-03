/**
 * @file board_current.c
 * @brief 三相电流采样与零偏（校零/运行共用 UpdateFromInjected）
 */

#include "board_current.h"

#if !defined(BOARD_CURRENT_HOST_TEST)
#include "adc.h"
#include "cmsis_compiler.h"
#endif

#include <math.h>
#include <string.h>

#if defined(BOARD_CURRENT_HOST_TEST)
#define BOARD_CURRENT_DMB() do { } while (0)
#else
#define BOARD_CURRENT_DMB() __DMB()
#endif

#ifndef BOARD_CURRENT_OBS_COPY_TRIES
#define BOARD_CURRENT_OBS_COPY_TRIES 8U
#endif

#ifndef BOARD_CURRENT_ADC_FULL_SCALE
#define BOARD_CURRENT_ADC_FULL_SCALE 4095U
#endif

static float s_amp_per_count = 0.01f;
static float s_offset_u;
static float s_offset_v;
static float s_offset_w;
static uint8_t s_offset_valid;
static uint8_t s_last_jeoc_mask;
static uint8_t s_last_update_ok;

static Board_CurrentSample_t s_sample;
static Board_CurrentPeaks_t s_peaks;

/* ISR PublishObs / 主循环 TryCopy：seqlock，奇数=写入中；主循环不发布 */
static volatile uint32_t s_obs_seq;
static Board_CurrentObs_t s_obs;
static uint32_t s_obs_record_seq;

/*
 * 启动门控用「最近完整样本」：仅 UpdateFromInjected 齐套成功时刷新时标。
 * expired_latched：超龄后锁存，直至新完整样本；由缺样路径或 CheckStartSample 刷新。
 * 跨毫秒：sample_tick 略超前时无符号年龄接近 UINT32_MAX，落入 SKEW 窗则视为未过期。
 */
#ifndef BOARD_CURRENT_CROSS_MS_SKEW
#define BOARD_CURRENT_CROSS_MS_SKEW 2U
#endif

static uint8_t s_have_complete;
static uint8_t s_complete_healthy;
static uint8_t s_expired_latched;
static uint32_t s_expired_gen; /* 锁存所针对的样本代；与 s_complete_gen 不一致则忽略 */
static uint32_t s_complete_tick_ms;
static uint32_t s_complete_gen;
static uint32_t s_start_max_age_ms = 50U;
static uint16_t s_complete_raw_u;
static uint16_t s_complete_raw_v;
static uint16_t s_complete_raw_w;

#if defined(BOARD_CURRENT_HOST_TEST)
static uint32_t s_host_tick_ms;
static uint8_t s_host_pending_fresh; /* HostPublish(1) 后供 UpdateFromInjected 消费一次 */
volatile Board_Current_TestHook_t Board_Current_Hook_DuringCopy;
volatile Board_Current_TestHook_t Board_Current_Hook_DuringRefreshExpiry;

uint32_t HAL_GetTick(void)
{
  return s_host_tick_ms;
}

void Board_Current_HostSetTick(uint32_t ms)
{
  s_host_tick_ms = ms;
}
#else
extern uint32_t HAL_GetTick(void);
#endif

uint8_t Board_Current_IsRawClipped(uint16_t raw)
{
  return ((raw == 0U) || (raw >= (uint16_t)BOARD_CURRENT_ADC_FULL_SCALE)) ? 1U : 0U;
}

static void Board_Current_RefreshExpiry(uint32_t now_ms)
{
  uint32_t sample_tick;
  uint32_t age_ms;
  uint32_t gen;

  if ((s_have_complete == 0U) || (s_complete_healthy == 0U))
  {
    return;
  }

  /* 已对当前代锁存则无需再算 */
  if ((s_expired_latched != 0U) && (s_expired_gen == s_complete_gen))
  {
    return;
  }

  /* 先固定本代身份，再算年龄；钩子/ISR 换代后不得把旧判定写回 */
  gen = s_complete_gen;
  sample_tick = s_complete_tick_ms;
  BOARD_CURRENT_DMB();

#if defined(BOARD_CURRENT_HOST_TEST)
  if (Board_Current_Hook_DuringRefreshExpiry != 0)
  {
    Board_Current_Hook_DuringRefreshExpiry();
  }
#endif

  if (s_complete_gen != gen)
  {
    return; /* 观察期间已换代，丢弃对本代的年龄结论 */
  }

  age_ms = now_ms - sample_tick; /* 无符号差分 */

  /* sample_tick 略超前于 now：年龄落在 [UINT32_MAX-SKEW, UINT32_MAX] */
  if (age_ms >= (0xFFFFFFFFu - (uint32_t)BOARD_CURRENT_CROSS_MS_SKEW))
  {
    return;
  }

  if (age_ms > s_start_max_age_ms)
  {
    if (s_complete_gen == gen)
    {
      s_expired_gen = gen;
      s_expired_latched = 1U;
    }
  }
}

static void Board_Current_NoteCompleteSample(uint16_t raw_u,
                                             uint16_t raw_v,
                                             uint16_t raw_w,
                                             uint32_t tick_ms)
{
  uint8_t clipped;

  clipped = 0U;
  if ((Board_Current_IsRawClipped(raw_u) != 0U) ||
      (Board_Current_IsRawClipped(raw_v) != 0U) ||
      (Board_Current_IsRawClipped(raw_w) != 0U))
  {
    clipped = 1U;
  }

  s_complete_raw_u = raw_u;
  s_complete_raw_v = raw_v;
  s_complete_raw_w = raw_w;
  s_complete_tick_ms = tick_ms;
  s_complete_healthy = (clipped == 0U) ? 1U : 0U;
  s_have_complete = 1U;
  s_complete_gen++;
  s_expired_latched = 0U; /* 新的完整样本才能解除过期锁存 */
  s_expired_gen = 0U;
}

void Board_Current_SetStartMaxAgeMs(uint32_t max_age_ms)
{
  s_start_max_age_ms = max_age_ms;
}

void Board_Current_PollExpiry(uint32_t now_ms)
{
  Board_Current_RefreshExpiry(now_ms);
}

uint8_t Board_Current_CheckStartSample(uint32_t now_ms,
                                       uint32_t max_age_ms,
                                       uint8_t *deny_out)
{
  s_start_max_age_ms = max_age_ms;
  Board_Current_RefreshExpiry(now_ms);

  if (s_have_complete == 0U)
  {
    if (deny_out != 0)
    {
      *deny_out = (uint8_t)BOARD_CURRENT_START_DENY_NO_SAMPLE;
    }
    return 0U;
  }

  if (s_complete_healthy == 0U)
  {
    if (deny_out != 0)
    {
      *deny_out = (uint8_t)BOARD_CURRENT_START_DENY_CLIPPED;
    }
    return 0U;
  }

  /* 锁存只对生成它的那一代有效；新健康样本（新 gen）不受旧 STALE 影响 */
  if ((s_expired_latched != 0U) && (s_expired_gen == s_complete_gen))
  {
    if (deny_out != 0)
    {
      *deny_out = (uint8_t)BOARD_CURRENT_START_DENY_STALE;
    }
    return 0U;
  }

  if (deny_out != 0)
  {
    *deny_out = (uint8_t)BOARD_CURRENT_START_DENY_NONE;
  }
  return 1U;
}

uint32_t Board_Current_GetCompleteGen(void)
{
  return s_complete_gen;
}

void Board_Current_PublishObs(uint8_t update_ok)
{
  Board_CurrentObs_t local;

  local.record_id = s_obs_record_seq + 1U;
  local.raw_u = s_sample.raw_u;
  local.raw_v = s_sample.raw_v;
  local.raw_w = s_sample.raw_w;
  local.offset_u_mCnt = (int32_t)(s_offset_u * 1000.0f);
  local.offset_v_mCnt = (int32_t)(s_offset_v * 1000.0f);
  local.offset_w_mCnt = (int32_t)(s_offset_w * 1000.0f);
  local.a_per_count_uA = (int32_t)(s_amp_per_count * 1000000.0f);
  local.i_u_mA = (int32_t)(s_sample.i_u_a * 1000.0f);
  local.i_v_mA = (int32_t)(s_sample.i_v_a * 1000.0f);
  local.i_w_mA = (int32_t)(s_sample.i_w_a * 1000.0f);
  local.offset_valid = s_offset_valid;
  local.update_ok = update_ok;
  local.jeoc_mask = s_last_jeoc_mask;
  local.same_trigger_proven = 0U; /* 未证明 ADC 同拍 */

  s_obs_seq++;                 /* 奇数：写开始 */
  BOARD_CURRENT_DMB();         /* 写屏障：seq 对读者可见后再写载荷 */
  s_obs = local;
  s_obs_record_seq = local.record_id;
  BOARD_CURRENT_DMB();         /* 写屏障：载荷完成后再放行偶 seq */
  s_obs_seq++;
}

static uint8_t s_cal_active;
static uint32_t s_cal_need;
static uint32_t s_cal_count;
static uint64_t s_cal_sum_u;
static uint64_t s_cal_sum_v;
static uint64_t s_cal_sum_w;
static uint16_t s_cal_mid;
static uint16_t s_cal_tol;

#if !defined(BOARD_CURRENT_HOST_TEST)
static void Board_Current_UpdatePeak(float *peak, float i_a)
{
  float a = fabsf(i_a);
  if (a > *peak)
  {
    *peak = a;
  }
}

static uint8_t Board_Current_RawNearMid(uint16_t raw)
{
  uint16_t lo;
  uint16_t hi;

  if (s_cal_tol >= s_cal_mid)
  {
    lo = 1U; /* 仍拒绝 0 码 */
  }
  else
  {
    lo = (uint16_t)(s_cal_mid - s_cal_tol);
  }
  hi = (uint16_t)(s_cal_mid + s_cal_tol);
  if (hi > 4095U)
  {
    hi = 4095U;
  }

  /* USB 单供常见近 0 码：落在 lo 之下直接拒绝 */
  if (raw < lo)
  {
    return 0U;
  }
  if (raw > hi)
  {
    return 0U;
  }
  return 1U;
}

static void Board_Current_OffsetCal_OnTriplet(void)
{
  if ((s_cal_active == 0U) || (s_offset_valid != 0U))
  {
    return;
  }

  if ((Board_Current_RawNearMid(s_sample.raw_u) == 0U) ||
      (Board_Current_RawNearMid(s_sample.raw_v) == 0U) ||
      (Board_Current_RawNearMid(s_sample.raw_w) == 0U))
  {
    return; /* 零码或偏离中点：本拍不计 */
  }

  s_cal_sum_u += s_sample.raw_u;
  s_cal_sum_v += s_sample.raw_v;
  s_cal_sum_w += s_sample.raw_w;
  s_cal_count++;

  if (s_cal_count >= s_cal_need)
  {
    s_offset_u = (float)s_cal_sum_u / (float)s_cal_count;
    s_offset_v = (float)s_cal_sum_v / (float)s_cal_count;
    s_offset_w = (float)s_cal_sum_w / (float)s_cal_count;
    s_offset_valid = 1U;
    s_cal_active = 0U;
  }
}
#endif /* !BOARD_CURRENT_HOST_TEST */

void Board_Current_Init(float amp_per_count)
{
  s_amp_per_count = (amp_per_count > 0.0f) ? amp_per_count : 0.01f;
  s_offset_u = 0.0f;
  s_offset_v = 0.0f;
  s_offset_w = 0.0f;
  s_offset_valid = 0U;
  s_last_jeoc_mask = 0U;
  s_last_update_ok = 0U;
  s_cal_active = 0U;
  s_cal_need = 0U;
  s_cal_count = 0U;
  s_cal_sum_u = 0U;
  s_cal_sum_v = 0U;
  s_cal_sum_w = 0U;
  s_cal_mid = 2048U;
  s_cal_tol = 256U;

  s_sample.i_u_a = 0.0f;
  s_sample.i_v_a = 0.0f;
  s_sample.i_w_a = 0.0f;
  s_sample.raw_u = 0U;
  s_sample.raw_v = 0U;
  s_sample.raw_w = 0U;
  Board_Current_ResetPeaks();

  s_obs_seq = 0U;
  s_obs_record_seq = 0U;
  (void)memset(&s_obs, 0, sizeof(s_obs));
  s_have_complete = 0U;
  s_complete_healthy = 0U;
  s_expired_latched = 0U;
  s_expired_gen = 0U;
  s_complete_tick_ms = 0U;
  s_complete_gen = 0U;
  s_complete_raw_u = 0U;
  s_complete_raw_v = 0U;
  s_complete_raw_w = 0U;
  /* 启动一次空快照（非主循环轮询；之后仅 ISR PublishObs） */
  Board_Current_PublishObs(0U);

#if defined(BOARD_CURRENT_HOST_TEST)
  Board_Current_Hook_DuringCopy = 0;
  Board_Current_Hook_DuringRefreshExpiry = 0;
#endif

#if !defined(BOARD_CURRENT_HOST_TEST)
  if (HAL_ADCEx_Calibration_Start(&hadc1, ADC_SINGLE_ENDED) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_ADCEx_Calibration_Start(&hadc2, ADC_SINGLE_ENDED) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_ADCEx_Calibration_Start(&hadc3, ADC_SINGLE_ENDED) != HAL_OK)
  {
    Error_Handler();
  }

  if (HAL_ADCEx_InjectedStart(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_ADCEx_InjectedStart(&hadc2) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_ADCEx_InjectedStart(&hadc3) != HAL_OK)
  {
    Error_Handler();
  }
#endif
}

void Board_Current_OffsetCal_Start(uint32_t sample_count,
                                   uint16_t mid_counts,
                                   uint16_t mid_tol)
{
  s_offset_valid = 0U;
  s_cal_active = 1U;
  s_cal_need = (sample_count > 0U) ? sample_count : 1U;
  s_cal_count = 0U;
  s_cal_sum_u = 0U;
  s_cal_sum_v = 0U;
  s_cal_sum_w = 0U;
  s_cal_mid = mid_counts;
  s_cal_tol = mid_tol;
  s_offset_u = 0.0f;
  s_offset_v = 0.0f;
  s_offset_w = 0.0f;
}

uint8_t Board_Current_UpdateFromInjected(uint8_t pwm_output_on)
{
#if defined(BOARD_CURRENT_HOST_TEST)
  (void)pwm_output_on;
  if (s_host_pending_fresh != 0U)
  {
    s_host_pending_fresh = 0U;
    s_last_update_ok = 1U;
    return 1U;
  }
  /* 主机模拟持续缺样：不刷新完整样本，但按 now 刷新过期锁存 */
  s_last_update_ok = 0U;
  Board_Current_RefreshExpiry(HAL_GetTick());
  return 0U;
#else
  uint8_t jeoc_w = (__HAL_ADC_GET_FLAG(&hadc1, ADC_FLAG_JEOC) != 0U) ? 1U : 0U;
  uint8_t jeoc_v = (__HAL_ADC_GET_FLAG(&hadc2, ADC_FLAG_JEOC) != 0U) ? 1U : 0U;
  uint8_t jeoc_u = (__HAL_ADC_GET_FLAG(&hadc3, ADC_FLAG_JEOC) != 0U) ? 1U : 0U;

  s_last_jeoc_mask = (uint8_t)(jeoc_w | (uint8_t)(jeoc_v << 1) | (uint8_t)(jeoc_u << 2));

  /* 三相齐套才读；读 JDR 会清除对应 JEOC。观测发布由 ISR 在过流判断后调用。 */
  if ((jeoc_u == 0U) || (jeoc_v == 0U) || (jeoc_w == 0U))
  {
    s_last_update_ok = 0U;
    Board_Current_RefreshExpiry(HAL_GetTick());
    return 0U;
  }

  s_sample.raw_u = (uint16_t)HAL_ADCEx_InjectedGetValue(&hadc3, ADC_INJECTED_RANK_1);
  s_sample.raw_v = (uint16_t)HAL_ADCEx_InjectedGetValue(&hadc2, ADC_INJECTED_RANK_1);
  s_sample.raw_w = (uint16_t)HAL_ADCEx_InjectedGetValue(&hadc1, ADC_INJECTED_RANK_1);
  s_last_update_ok = 1U;
  Board_Current_NoteCompleteSample(s_sample.raw_u,
                                   s_sample.raw_v,
                                   s_sample.raw_w,
                                   HAL_GetTick());

  if ((pwm_output_on == 0U) && (s_cal_active != 0U) && (s_offset_valid == 0U))
  {
    Board_Current_OffsetCal_OnTriplet();
  }

  if (s_offset_valid != 0U)
  {
    s_sample.i_u_a = ((float)s_sample.raw_u - s_offset_u) * s_amp_per_count;
    s_sample.i_v_a = ((float)s_sample.raw_v - s_offset_v) * s_amp_per_count;
    s_sample.i_w_a = ((float)s_sample.raw_w - s_offset_w) * s_amp_per_count;
    Board_Current_UpdatePeak(&s_peaks.i_u_peak_a, s_sample.i_u_a);
    Board_Current_UpdatePeak(&s_peaks.i_v_peak_a, s_sample.i_v_a);
    Board_Current_UpdatePeak(&s_peaks.i_w_peak_a, s_sample.i_w_a);
  }
  else
  {
    s_sample.i_u_a = 0.0f;
    s_sample.i_v_a = 0.0f;
    s_sample.i_w_a = 0.0f;
  }

  return 1U;
#endif
}

uint8_t Board_Current_IsOffsetValid(void)
{
  return s_offset_valid;
}

uint8_t Board_Current_GetLastJeocMask(void)
{
  return s_last_jeoc_mask;
}

uint8_t Board_Current_GetLastUpdateOk(void)
{
  return s_last_update_ok;
}

void Board_Current_GetOffsets(float *offset_u, float *offset_v, float *offset_w)
{
  if (offset_u != 0)
  {
    *offset_u = s_offset_u;
  }
  if (offset_v != 0)
  {
    *offset_v = s_offset_v;
  }
  if (offset_w != 0)
  {
    *offset_w = s_offset_w;
  }
}

float Board_Current_GetAmpPerCount(void)
{
  return s_amp_per_count;
}

const Board_CurrentSample_t *Board_Current_Get(void)
{
  return &s_sample;
}

uint8_t Board_Current_CheckTrip(float limit_a, uint8_t *trip_phase)
{
  float lim = fabsf(limit_a);

  if (s_offset_valid == 0U)
  {
    return 0U;
  }

  if (fabsf(s_sample.i_u_a) > lim)
  {
    if (trip_phase != 0)
    {
      *trip_phase = 0U;
    }
    return 1U;
  }
  if (fabsf(s_sample.i_v_a) > lim)
  {
    if (trip_phase != 0)
    {
      *trip_phase = 1U;
    }
    return 1U;
  }
  if (fabsf(s_sample.i_w_a) > lim)
  {
    if (trip_phase != 0)
    {
      *trip_phase = 2U;
    }
    return 1U;
  }
  return 0U;
}

void Board_Current_ResetPeaks(void)
{
  s_peaks.i_u_peak_a = 0.0f;
  s_peaks.i_v_peak_a = 0.0f;
  s_peaks.i_w_peak_a = 0.0f;
}

const Board_CurrentPeaks_t *Board_Current_GetPeaks(void)
{
  return &s_peaks;
}

uint8_t Board_Current_TryCopyObs(Board_CurrentObs_t *out)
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
    s1 = s_obs_seq;
    if ((s1 & 1U) != 0U)
    {
      tries++;
      continue; /* 写端忙碌：有限次后放弃，不自旋 */
    }
    BOARD_CURRENT_DMB(); /* 读屏障：看到偶 seq 后再读载荷 */

    /* 逐字段拷贝，便于 HOST 在中途注入 Publish（结构体整体赋值无法插入） */
    out->record_id = s_obs.record_id;
    out->raw_u = s_obs.raw_u;
#if defined(BOARD_CURRENT_HOST_TEST)
    if (Board_Current_Hook_DuringCopy != 0)
    {
      Board_Current_Hook_DuringCopy();
    }
#endif
    out->raw_v = s_obs.raw_v;
    out->raw_w = s_obs.raw_w;
    out->offset_u_mCnt = s_obs.offset_u_mCnt;
    out->offset_v_mCnt = s_obs.offset_v_mCnt;
    out->offset_w_mCnt = s_obs.offset_w_mCnt;
    out->a_per_count_uA = s_obs.a_per_count_uA;
    out->i_u_mA = s_obs.i_u_mA;
    out->i_v_mA = s_obs.i_v_mA;
    out->i_w_mA = s_obs.i_w_mA;
    out->offset_valid = s_obs.offset_valid;
    out->update_ok = s_obs.update_ok;
    out->jeoc_mask = s_obs.jeoc_mask;
    out->same_trigger_proven = s_obs.same_trigger_proven;

    BOARD_CURRENT_DMB(); /* 读屏障：载荷读完后再采样 seq */
    s2 = s_obs_seq;
    if ((s1 == s2) && ((s2 & 1U) == 0U))
    {
      return 1U;
    }
    tries++;
  } while (tries < BOARD_CURRENT_OBS_COPY_TRIES);

  return 0U;
}

#if defined(BOARD_CURRENT_HOST_TEST)
void Board_Current_HostSetLive(uint16_t raw_u, uint16_t raw_v, uint16_t raw_w,
                               float off_u, float off_v, float off_w,
                               float i_u, float i_v, float i_w,
                               uint8_t offset_valid, uint8_t jeoc_mask)
{
  s_sample.raw_u = raw_u;
  s_sample.raw_v = raw_v;
  s_sample.raw_w = raw_w;
  s_sample.i_u_a = i_u;
  s_sample.i_v_a = i_v;
  s_sample.i_w_a = i_w;
  s_offset_u = off_u;
  s_offset_v = off_v;
  s_offset_w = off_w;
  s_offset_valid = offset_valid;
  s_last_jeoc_mask = jeoc_mask;
}

void Board_Current_HostPublish(uint8_t update_ok)
{
  if (update_ok != 0U)
  {
    /* 主机测：齐套发布时同步刷新完整样本时标（tick 由测试注入到 s_sample 前设定） */
    Board_Current_NoteCompleteSample(s_sample.raw_u,
                                     s_sample.raw_v,
                                     s_sample.raw_w,
                                     HAL_GetTick());
    s_host_pending_fresh = 1U; /* 下一拍 UpdateFromInjected 视为齐套 */
  }
  else
  {
    s_host_pending_fresh = 0U;
    Board_Current_RefreshExpiry(HAL_GetTick());
  }
  Board_Current_PublishObs(update_ok);
}

void Board_Current_HostHoldWrite(void)
{
  /* 模拟 ISR 写到一半：seq 奇数，主循环 TryCopy 应失败且不自旋死等 */
  s_obs_seq++;
}

void Board_Current_HostReleaseWrite(void)
{
  if ((s_obs_seq & 1U) != 0U)
  {
    s_obs_seq++;
  }
}
#endif
