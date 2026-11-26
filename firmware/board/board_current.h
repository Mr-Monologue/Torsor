/**
 * @file board_current.h
 * @brief 三相电流注入采样：U=ADC3_IN12，V=ADC2_IN13，W=ADC1_IN11
 */
#ifndef BOARD_CURRENT_H
#define BOARD_CURRENT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct
{
  float i_u_a;
  float i_v_a;
  float i_w_a;
  uint16_t raw_u;
  uint16_t raw_v;
  uint16_t raw_w;
} Board_CurrentSample_t;

typedef struct
{
  float i_u_peak_a;
  float i_v_peak_a;
  float i_w_peak_a;
} Board_CurrentPeaks_t;

/**
 * @brief 校准 ADC、启动注入组等待 TIM1_TRGO2
 * @note 不负责启动 TIM1；由 Board_Pwm_Init 启动计数
 */
void Board_Current_Init(float amp_per_count);

/**
 * @brief 开始（或重启）零偏采集；不会阻塞
 * @param sample_count 需采满的合格三相样本数
 * @param mid_counts   本板零电流中点（典型 2048）
 * @param mid_tol      允许偏离中点的最大码值；过低零码会被拒绝
 */
void Board_Current_OffsetCal_Start(uint32_t sample_count,
                                   uint16_t mid_counts,
                                   uint16_t mid_tol);

/**
 * @brief 唯一注入采样入口（校零与运行共用）
 * @param pwm_output_on 1=MOE 已开（不累积零偏）；0=可在条件满足时累积
 * @return 1=本拍三相均取得新样本；0=未齐套
 */
uint8_t Board_Current_UpdateFromInjected(uint8_t pwm_output_on);

/** 零偏是否已成功标定（USB 零码 / 不足 / 失败均返回 0） */
uint8_t Board_Current_IsOffsetValid(void);

const Board_CurrentSample_t *Board_Current_Get(void);

/** 任一相 |I| 超过阈值返回 1，trip_phase: 0=U 1=V 2=W */
uint8_t Board_Current_CheckTrip(float limit_a, uint8_t *trip_phase);

void Board_Current_ResetPeaks(void);
const Board_CurrentPeaks_t *Board_Current_GetPeaks(void);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_CURRENT_H */
