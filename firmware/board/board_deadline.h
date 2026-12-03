/**
 * @file board_deadline.h
 * @brief VW 段硬截止资源抽象
 *
 * 板级：CubeMX 已生成 TIM6（htim6，PSC/ARR/OPM/NVIC）时 IsConfigured()==1。
 * 主机：可装备软件截止模型；BOARD_DEADLINE_UNCONFIGURED 强制未配置拒启。
 */
#ifndef BOARD_DEADLINE_H
#define BOARD_DEADLINE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef void (*Board_DeadlineFn)(void);

void Board_Deadline_Init(void);

/** 1=已装备可用的独立截止；0=未配置（不得通电） */
uint8_t Board_Deadline_IsConfigured(void);

/**
 * 装载一次性截止。
 * 板级：清旧 UIF、CNT 归零并 Start_IT；保留 CubeMX ARR，不按 delay_ms 改写。
 * 未配置或启动失败时 IsArmed 保持 0。
 */
void Board_Deadline_ArmMs(uint32_t delay_ms, Board_DeadlineFn cb);

void Board_Deadline_Cancel(void);

uint8_t Board_Deadline_IsArmed(void);

#if defined(BOARD_CURRENT_HOST_TEST) || defined(APP_OPENLOOP_TEST)
#if !defined(BOARD_DEADLINE_UNCONFIGURED)
void Board_Deadline_HostOnPwmPeriod(void);
void Board_Deadline_HostOnTick(uint32_t now_ms);
#endif
#endif

#ifdef __cplusplus
}
#endif

#endif /* BOARD_DEADLINE_H */
