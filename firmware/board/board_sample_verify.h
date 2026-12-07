/**
 * @file board_sample_verify.h
 * @brief 板级三相电流注入采样验证（MOE 关闭）
 *
 * 通道映射：
 *   U = ADC3_IN12
 *   V = ADC2_IN13
 *   W = ADC1_IN11
 */
#ifndef BOARD_SAMPLE_VERIFY_H
#define BOARD_SAMPLE_VERIFY_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct
{
  uint32_t sample_count; /* 上一统计周期内采样次数 */
  uint16_t mean;         /* 原始值均值 */
  uint16_t min;          /* 原始值最小值 */
  uint16_t max;          /* 原始值最大值 */
} Board_SamplePhaseStats_t;

typedef struct
{
  Board_SamplePhaseStats_t u;
  Board_SamplePhaseStats_t v;
  Board_SamplePhaseStats_t w;
  uint32_t period_ms; /* 统计窗口，通常为 1000 */
} Board_SampleVerifyStats_t;

/**
 * @brief 校准三路 ADC，启动注入组等待 TIM1_TRGO2，启动 TIM1（保持 MOE=0）
 */
void Board_SampleVerify_Init(void);

/**
 * @brief 主循环轮询：收集采样并按秒刷新统计
 */
void Board_SampleVerify_Poll(void);

/**
 * @brief 读取最近一次完整秒窗口的统计结果
 */
const Board_SampleVerifyStats_t *Board_SampleVerify_GetStats(void);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_SAMPLE_VERIFY_H */
