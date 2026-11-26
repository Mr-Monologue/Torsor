/**
 * @file board_current.c
 * @brief 三相电流采样与零偏（校零/运行共用 UpdateFromInjected）
 */

#include "board_current.h"

#include "adc.h"

#include <math.h>

static float s_amp_per_count = 0.01f;
static float s_offset_u;
static float s_offset_v;
static float s_offset_w;
static uint8_t s_offset_valid;

static Board_CurrentSample_t s_sample;
static Board_CurrentPeaks_t s_peaks;

static uint8_t s_cal_active;
static uint32_t s_cal_need;
static uint32_t s_cal_count;
static uint64_t s_cal_sum_u;
static uint64_t s_cal_sum_v;
static uint64_t s_cal_sum_w;
static uint16_t s_cal_mid;
static uint16_t s_cal_tol;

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

void Board_Current_Init(float amp_per_count)
{
  s_amp_per_count = (amp_per_count > 0.0f) ? amp_per_count : 0.01f;
  s_offset_u = 0.0f;
  s_offset_v = 0.0f;
  s_offset_w = 0.0f;
  s_offset_valid = 0U;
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
  /* 三相齐套才读，校零与运行共用同一入口 */
  if ((__HAL_ADC_GET_FLAG(&hadc3, ADC_FLAG_JEOC) == 0U) ||
      (__HAL_ADC_GET_FLAG(&hadc2, ADC_FLAG_JEOC) == 0U) ||
      (__HAL_ADC_GET_FLAG(&hadc1, ADC_FLAG_JEOC) == 0U))
  {
    return 0U;
  }

  s_sample.raw_u = (uint16_t)HAL_ADCEx_InjectedGetValue(&hadc3, ADC_INJECTED_RANK_1);
  s_sample.raw_v = (uint16_t)HAL_ADCEx_InjectedGetValue(&hadc2, ADC_INJECTED_RANK_1);
  s_sample.raw_w = (uint16_t)HAL_ADCEx_InjectedGetValue(&hadc1, ADC_INJECTED_RANK_1);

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
}

uint8_t Board_Current_IsOffsetValid(void)
{
  return s_offset_valid;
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
