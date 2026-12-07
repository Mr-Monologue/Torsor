/**
 * @file board_vbus.c
 * @brief ADC1 规则组 IN4 停机母线采样（不调用 HAL_ADC_Stop）
 */

#include "board_vbus.h"

#if !defined(BOARD_VBUS_HOST_TEST)
#include "adc.h"
#endif

#include <string.h>

#ifndef BOARD_VBUS_PERIOD_MS_DEFAULT
#define BOARD_VBUS_PERIOD_MS_DEFAULT 100U
#endif
#ifndef BOARD_VBUS_MAX_AGE_MS_DEFAULT
#define BOARD_VBUS_MAX_AGE_MS_DEFAULT 500U
#endif
#ifndef BOARD_VBUS_CONV_TIMEOUT_MS_DEFAULT
#define BOARD_VBUS_CONV_TIMEOUT_MS_DEFAULT 5U
#endif
#ifndef BOARD_VBUS_ADC_FULL_SCALE
#define BOARD_VBUS_ADC_FULL_SCALE 4095U
#endif

enum
{
  VBUS_STATE_IDLE = 0,
  VBUS_STATE_WAIT
};

static uint8_t s_state;
static uint32_t s_period_ms;
static uint32_t s_max_age_ms;
static uint32_t s_conv_timeout_ms;
static uint8_t s_have_last_start; /* 1=已有上次启动时刻，用于周期调度 */
static uint32_t s_last_start_ms;  /* 上次发起规则转换的时刻（uint32 差分可回绕） */
static uint32_t s_wait_start_ms;

static uint8_t s_have_sample;
static uint16_t s_raw;
static uint32_t s_sample_tick_ms;
static uint8_t s_sample_reason; /* OK or FULL_SCALE after DR read */
static uint8_t s_fault_reason;  /* START_FAIL / TIMEOUT；仅及时完成的新转换可清零 */

/** 无符号经过时间；uint32 差分天然支持 tick 回绕 */
static uint32_t Board_Vbus_ElapsedMs(uint32_t now_ms, uint32_t start_ms)
{
  return now_ms - start_ms;
}

static uint8_t Board_Vbus_PeriodDue(uint32_t now_ms)
{
  if (s_have_last_start == 0U)
  {
    return 1U;
  }
  return (Board_Vbus_ElapsedMs(now_ms, s_last_start_ms) >= s_period_ms) ? 1U : 0U;
}

static void Board_Vbus_NoteStart(uint32_t now_ms)
{
  s_have_last_start = 1U;
  s_last_start_ms = now_ms;
  s_wait_start_ms = now_ms;
}

static void Board_Vbus_MarkTimeout(uint32_t now_ms)
{
  s_fault_reason = (uint8_t)BOARD_VBUS_REASON_TIMEOUT;
  s_state = (uint8_t)VBUS_STATE_IDLE;
  /* 从超时时刻起重新计周期，避免长等待后同拍立刻再开转换 */
  s_have_last_start = 1U;
  s_last_start_ms = now_ms;
}

#if defined(BOARD_VBUS_HOST_TEST)
static uint8_t s_host_force_start_fail;
static uint8_t s_host_result_pending;
static uint16_t s_host_result_raw;
static uint8_t s_host_complete_now;
static uint32_t s_host_regular_start;
static uint32_t s_host_regular_stop;
static uint32_t s_host_adc_stop;
static uint32_t s_host_injected_stop;
#endif

uint32_t Board_Vbus_RawToMilliVolts(uint16_t raw)
{
  return ((uint32_t)raw * 36300U + 2047U) / 4095U;
}

const char *Board_Vbus_ReasonName(uint8_t reason)
{
  switch (reason)
  {
    case BOARD_VBUS_REASON_NO_SAMPLE:  return "NO_SAMPLE";
    case BOARD_VBUS_REASON_OK:         return "OK";
    case BOARD_VBUS_REASON_START_FAIL: return "START_FAIL";
    case BOARD_VBUS_REASON_TIMEOUT:    return "TIMEOUT";
    case BOARD_VBUS_REASON_FULL_SCALE: return "FULL_SCALE";
    case BOARD_VBUS_REASON_STALE:      return "STALE";
    default:                           return "?";
  }
}

static void Board_Vbus_AcceptRaw(uint16_t raw, uint32_t now_ms)
{
  s_have_sample = 1U;
  s_raw = raw;
  s_sample_tick_ms = now_ms;
  s_fault_reason = 0U;
  if (raw >= (uint16_t)BOARD_VBUS_ADC_FULL_SCALE)
  {
    s_sample_reason = (uint8_t)BOARD_VBUS_REASON_FULL_SCALE;
  }
  else
  {
    s_sample_reason = (uint8_t)BOARD_VBUS_REASON_OK;
  }
}

static void Board_Vbus_StopRegularOnly(void)
{
#if defined(BOARD_VBUS_HOST_TEST)
  s_host_regular_stop++;
  /* 主机路径故意不碰 injected / HAL_ADC_Stop 计数 */
  (void)s_host_adc_stop;
  (void)s_host_injected_stop;
#else
  (void)HAL_ADCEx_RegularStop(&hadc1);
#endif
}

static uint8_t Board_Vbus_StartRegular(void)
{
#if defined(BOARD_VBUS_HOST_TEST)
  if (s_host_force_start_fail != 0U)
  {
    return 0U;
  }
  s_host_regular_start++;
  return 1U;
#else
  return (HAL_ADC_Start(&hadc1) == HAL_OK) ? 1U : 0U;
#endif
}

static uint8_t Board_Vbus_RegularReady(uint16_t *raw_out)
{
#if defined(BOARD_VBUS_HOST_TEST)
  if (s_host_result_pending == 0U)
  {
    return 0U;
  }
  if (s_host_complete_now == 0U)
  {
    return 0U;
  }
  s_host_result_pending = 0U;
  s_host_complete_now = 0U;
  if (raw_out != 0)
  {
    *raw_out = s_host_result_raw;
  }
  return 1U;
#else
  if (__HAL_ADC_GET_FLAG(&hadc1, ADC_FLAG_EOC) == 0U)
  {
    return 0U;
  }
  if (raw_out != 0)
  {
    *raw_out = (uint16_t)HAL_ADC_GetValue(&hadc1);
  }
  return 1U;
#endif
}

void Board_Vbus_Init(void)
{
  s_state = (uint8_t)VBUS_STATE_IDLE;
  s_period_ms = BOARD_VBUS_PERIOD_MS_DEFAULT;
  s_max_age_ms = BOARD_VBUS_MAX_AGE_MS_DEFAULT;
  s_conv_timeout_ms = BOARD_VBUS_CONV_TIMEOUT_MS_DEFAULT;
  s_have_last_start = 0U;
  s_last_start_ms = 0U;
  s_wait_start_ms = 0U;
  s_have_sample = 0U;
  s_raw = 0U;
  s_sample_tick_ms = 0U;
  s_sample_reason = (uint8_t)BOARD_VBUS_REASON_NO_SAMPLE;
  s_fault_reason = 0U;
#if defined(BOARD_VBUS_HOST_TEST)
  s_host_force_start_fail = 0U;
  s_host_result_pending = 0U;
  s_host_result_raw = 0U;
  s_host_complete_now = 0U;
  Board_Vbus_HostResetCounters();
#endif
}

void Board_Vbus_SetTiming(uint32_t period_ms, uint32_t max_age_ms, uint32_t conv_timeout_ms)
{
  s_period_ms = (period_ms > 0U) ? period_ms : BOARD_VBUS_PERIOD_MS_DEFAULT;
  s_max_age_ms = max_age_ms;
  s_conv_timeout_ms = (conv_timeout_ms > 0U) ? conv_timeout_ms
                                             : BOARD_VBUS_CONV_TIMEOUT_MS_DEFAULT;
}

void Board_Vbus_Copy(Board_VbusSample_t *out, uint32_t now_ms)
{
  uint32_t age;

  if (out == 0)
  {
    return;
  }

  (void)memset(out, 0, sizeof(*out));
  out->raw = s_raw;
  out->mV = Board_Vbus_RawToMilliVolts(s_raw);
  out->have_sample = s_have_sample;

  if (s_fault_reason != 0U)
  {
    out->valid = 0U;
    out->reason = s_fault_reason;
    if (s_have_sample != 0U)
    {
      out->age_ms = Board_Vbus_ElapsedMs(now_ms, s_sample_tick_ms);
    }
    return;
  }

  if (s_have_sample == 0U)
  {
    out->valid = 0U;
    out->reason = (uint8_t)BOARD_VBUS_REASON_NO_SAMPLE;
    out->age_ms = 0U;
    return;
  }

  age = Board_Vbus_ElapsedMs(now_ms, s_sample_tick_ms);
  out->age_ms = age;

  if (s_sample_reason == (uint8_t)BOARD_VBUS_REASON_FULL_SCALE)
  {
    out->valid = 0U;
    out->reason = (uint8_t)BOARD_VBUS_REASON_FULL_SCALE;
    return;
  }

  if (age > s_max_age_ms)
  {
    out->valid = 0U;
    out->reason = (uint8_t)BOARD_VBUS_REASON_STALE;
    return;
  }

  out->valid = 1U;
  out->reason = (uint8_t)BOARD_VBUS_REASON_OK;
}

void Board_Vbus_Poll(uint32_t now_ms, uint8_t allow)
{
  uint16_t raw = 0U;
  uint32_t wait_elapsed;

  if (s_state == (uint8_t)VBUS_STATE_WAIT)
  {
    wait_elapsed = Board_Vbus_ElapsedMs(now_ms, s_wait_start_ms);

    /*
     * 先判时限：超过转换时限后才读到的 EOC 一律无效，不得 AcceptRaw 恢复 valid。
     * 读走 DR/清主机 pending，避免残留；仅下一笔及时完成的新转换可清 fault。
     */
    if (Board_Vbus_RegularReady(&raw) != 0U)
    {
      if ((allow == 0U) || (wait_elapsed > s_conv_timeout_ms))
      {
        Board_Vbus_StopRegularOnly();
        Board_Vbus_MarkTimeout(now_ms);
        return;
      }
      Board_Vbus_AcceptRaw(raw, now_ms);
      s_state = (uint8_t)VBUS_STATE_IDLE;
      return;
    }

    if ((allow == 0U) || (wait_elapsed > s_conv_timeout_ms))
    {
      Board_Vbus_StopRegularOnly();
      Board_Vbus_MarkTimeout(now_ms);
    }
    return;
  }

  /* IDLE */
  if (allow == 0U)
  {
    return;
  }

  if (Board_Vbus_PeriodDue(now_ms) == 0U)
  {
    return;
  }

  if (Board_Vbus_StartRegular() == 0U)
  {
    s_fault_reason = (uint8_t)BOARD_VBUS_REASON_START_FAIL;
    Board_Vbus_NoteStart(now_ms); /* 失败也推进周期，避免空转连打 */
    s_state = (uint8_t)VBUS_STATE_IDLE;
    return;
  }

  Board_Vbus_NoteStart(now_ms);
  s_state = (uint8_t)VBUS_STATE_WAIT;

  /* 主机可配置为同拍完成，便于无阻塞联测；同拍经过时间为 0，必及时 */
  if (Board_Vbus_RegularReady(&raw) != 0U)
  {
    Board_Vbus_AcceptRaw(raw, now_ms);
    s_state = (uint8_t)VBUS_STATE_IDLE;
  }
}

#if defined(BOARD_VBUS_HOST_TEST)
void Board_Vbus_HostSetPeriodMs(uint32_t period_ms)
{
  s_period_ms = (period_ms > 0U) ? period_ms : 1U;
}

void Board_Vbus_HostSetMaxAgeMs(uint32_t max_age_ms)
{
  s_max_age_ms = max_age_ms;
}

void Board_Vbus_HostSetConvTimeoutMs(uint32_t timeout_ms)
{
  s_conv_timeout_ms = timeout_ms;
}

void Board_Vbus_HostArmResult(uint16_t raw, uint8_t complete_now)
{
  s_host_result_raw = raw;
  s_host_result_pending = 1U;
  s_host_complete_now = (complete_now != 0U) ? 1U : 0U;
}

void Board_Vbus_HostForceStartFail(uint8_t enable)
{
  s_host_force_start_fail = (enable != 0U) ? 1U : 0U;
}

void Board_Vbus_HostResetCounters(void)
{
  s_host_regular_start = 0U;
  s_host_regular_stop = 0U;
  s_host_adc_stop = 0U;
  s_host_injected_stop = 0U;
}

uint32_t Board_Vbus_HostRegularStartCount(void)
{
  return s_host_regular_start;
}

uint32_t Board_Vbus_HostRegularStopCount(void)
{
  return s_host_regular_stop;
}

uint32_t Board_Vbus_HostAdcStopCount(void)
{
  return s_host_adc_stop;
}

uint32_t Board_Vbus_HostInjectedStopCount(void)
{
  return s_host_injected_stop;
}
#endif
