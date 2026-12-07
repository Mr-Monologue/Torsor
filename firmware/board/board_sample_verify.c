/**
 * @file board_sample_verify.c
 * @brief 板级三相电流注入采样验证实现
 *
 * 流程：分别校准 ADC1/2/3 → 三路注入组等待外部触发 → 启动 TIM1 计数。
 * 全程不启动 PWM 通道、不置位 MOE，仅用 TRGO2 触发采样。
 */

#include "board_sample_verify.h"

#include "adc.h"
#include "tim.h"
#include "usart.h"

#include <stdio.h>
#include <string.h>

#define BOARD_SAMPLE_STATS_PERIOD_MS 1000U

typedef struct
{
  uint32_t count;
  uint64_t sum;
  uint16_t min;
  uint16_t max;
} Board_SampleAccum_t;

static Board_SampleAccum_t s_acc_u;
static Board_SampleAccum_t s_acc_v;
static Board_SampleAccum_t s_acc_w;
static Board_SampleVerifyStats_t s_stats;
static uint32_t s_period_start_ms;

static void Board_SampleAccum_Reset(Board_SampleAccum_t *acc)
{
  acc->count = 0U;
  acc->sum = 0U;
  acc->min = 0xFFFFU;
  acc->max = 0U;
}

static void Board_SampleAccum_Push(Board_SampleAccum_t *acc, uint16_t raw)
{
  acc->count++;
  acc->sum += raw;
  if (raw < acc->min)
  {
    acc->min = raw;
  }
  if (raw > acc->max)
  {
    acc->max = raw;
  }
}

static void Board_SampleAccum_ToStats(const Board_SampleAccum_t *acc,
                                     Board_SamplePhaseStats_t *out)
{
  out->sample_count = acc->count;
  if (acc->count == 0U)
  {
    out->mean = 0U;
    out->min = 0U;
    out->max = 0U;
    return;
  }

  out->mean = (uint16_t)(acc->sum / acc->count);
  out->min = acc->min;
  out->max = acc->max;
}

static void Board_SampleVerify_EnsureMoeOff(void)
{
  __HAL_TIM_MOE_DISABLE_UNCONDITIONALLY(&htim1);
}

static void Board_SampleVerify_Report(void)
{
  char line[160];
  int n;

  n = snprintf(line, sizeof(line),
               "U cps=%lu mean=%u min=%u max=%u | "
               "V cps=%lu mean=%u min=%u max=%u | "
               "W cps=%lu mean=%u min=%u max=%u\r\n",
               (unsigned long)s_stats.u.sample_count,
               s_stats.u.mean, s_stats.u.min, s_stats.u.max,
               (unsigned long)s_stats.v.sample_count,
               s_stats.v.mean, s_stats.v.min, s_stats.v.max,
               (unsigned long)s_stats.w.sample_count,
               s_stats.w.mean, s_stats.w.min, s_stats.w.max);

  if (n > 0)
  {
    (void)HAL_UART_Transmit(&huart1, (uint8_t *)line, (uint16_t)n, 100U);
  }
}

void Board_SampleVerify_Init(void)
{
  Board_SampleAccum_Reset(&s_acc_u);
  Board_SampleAccum_Reset(&s_acc_v);
  Board_SampleAccum_Reset(&s_acc_w);
  memset(&s_stats, 0, sizeof(s_stats));
  s_stats.period_ms = BOARD_SAMPLE_STATS_PERIOD_MS;

  /* 全程关闭主输出，禁止 PWM 驱动功率级 */
  Board_SampleVerify_EnsureMoeOff();

  /* 分别校准三个 ADC（单端） */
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

  /* 三路注入组进入等待外部触发（TIM1_TRGO2） */
  if (HAL_ADCEx_InjectedStart(&hadc1) != HAL_OK) /* W = ADC1_IN11 */
  {
    Error_Handler();
  }
  if (HAL_ADCEx_InjectedStart(&hadc2) != HAL_OK) /* V = ADC2_IN13 */
  {
    Error_Handler();
  }
  if (HAL_ADCEx_InjectedStart(&hadc3) != HAL_OK) /* U = ADC3_IN12 */
  {
    Error_Handler();
  }

  /* 仅启动计数器产生 TRGO2，不启动 PWM 通道、不置位 MOE */
  Board_SampleVerify_EnsureMoeOff();
  if (HAL_TIM_Base_Start(&htim1) != HAL_OK)
  {
    Error_Handler();
  }
  Board_SampleVerify_EnsureMoeOff();

  s_period_start_ms = HAL_GetTick();
}

void Board_SampleVerify_Poll(void)
{
  uint32_t now;

  /* U = ADC3 */
  if (__HAL_ADC_GET_FLAG(&hadc3, ADC_FLAG_JEOC) != 0U)
  {
    uint16_t raw = (uint16_t)HAL_ADCEx_InjectedGetValue(&hadc3, ADC_INJECTED_RANK_1);
    Board_SampleAccum_Push(&s_acc_u, raw);
  }

  /* V = ADC2 */
  if (__HAL_ADC_GET_FLAG(&hadc2, ADC_FLAG_JEOC) != 0U)
  {
    uint16_t raw = (uint16_t)HAL_ADCEx_InjectedGetValue(&hadc2, ADC_INJECTED_RANK_1);
    Board_SampleAccum_Push(&s_acc_v, raw);
  }

  /* W = ADC1 */
  if (__HAL_ADC_GET_FLAG(&hadc1, ADC_FLAG_JEOC) != 0U)
  {
    uint16_t raw = (uint16_t)HAL_ADCEx_InjectedGetValue(&hadc1, ADC_INJECTED_RANK_1);
    Board_SampleAccum_Push(&s_acc_w, raw);
  }

  now = HAL_GetTick();
  if ((now - s_period_start_ms) >= BOARD_SAMPLE_STATS_PERIOD_MS)
  {
    Board_SampleAccum_ToStats(&s_acc_u, &s_stats.u);
    Board_SampleAccum_ToStats(&s_acc_v, &s_stats.v);
    Board_SampleAccum_ToStats(&s_acc_w, &s_stats.w);
    s_stats.period_ms = BOARD_SAMPLE_STATS_PERIOD_MS;

    Board_SampleVerify_Report();

    Board_SampleAccum_Reset(&s_acc_u);
    Board_SampleAccum_Reset(&s_acc_v);
    Board_SampleAccum_Reset(&s_acc_w);
    s_period_start_ms = now;
  }
}

const Board_SampleVerifyStats_t *Board_SampleVerify_GetStats(void)
{
  return &s_stats;
}
