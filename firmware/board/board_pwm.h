/**
 * @file board_pwm.h
 * @brief TIM1 三相互补 PWM：板上 U=CH3、V=CH2、W=CH1，默认 MOE=0
 */
#ifndef BOARD_PWM_H
#define BOARD_PWM_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef void (*Board_PwmIsrFn)(void);

/** PWM 载波频率（中心对齐），约 20 kHz */
#define BOARD_PWM_FREQ_HZ 20000U

/**
 * @brief 使能通道与计数/更新中断，保持 MOE=0（静态 TIM 参数由 CubeMX 生成）
 */
void Board_Pwm_Init(Board_PwmIsrFn isr_cb);

/** 置位 MOE，允许功率输出 */
void Board_Pwm_EnableOutput(void);

/** 仅清除硬件/软件 MOE（不改 CCR）；过流路径优先调用 */
void Board_Pwm_ClearMoe(void);

/** 清零 MOE，并将占空比拉到安全中点 */
void Board_Pwm_DisableOutput(void);

uint8_t Board_Pwm_IsOutputEnabled(void);

/**
 * @brief 写入三相占空比 [0,1]；按板级映射到 TIM1 CCR
 *        U→CH3，V→CH2，W→CH1
 */
void Board_Pwm_SetDutyUVW(float duty_u, float duty_v, float duty_w);

uint32_t Board_Pwm_GetArr(void);

/** 读回 CCR：按相 U/V/W（映射 CH3/CH2/CH1） */
void Board_Pwm_GetCcrUVW(uint32_t *ccr_u, uint32_t *ccr_v, uint32_t *ccr_w);

/** 硬件 BDTR.MOE 实际位（1=置位） */
uint8_t Board_Pwm_GetMoeHw(void);

/** 供 stm32g4xx_it.c 调用 */
void Board_Pwm_OnTim1UpdateIrq(void);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_PWM_H */
