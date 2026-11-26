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

/** 清零 MOE，立即关闭总输出；占空比拉到安全值 */
void Board_Pwm_DisableOutput(void);

uint8_t Board_Pwm_IsOutputEnabled(void);

/**
 * @brief 写入三相占空比 [0,1]；按板级映射到 TIM1 CCR
 *        U→CH3，V→CH2，W→CH1
 */
void Board_Pwm_SetDutyUVW(float duty_u, float duty_v, float duty_w);

uint32_t Board_Pwm_GetArr(void);

/** 供 stm32g4xx_it.c 调用 */
void Board_Pwm_OnTim1UpdateIrq(void);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_PWM_H */
