/**
 * @file board_console.h
 * @brief 后台串口打印（主循环刷出，不阻塞 PWM/保护路径）
 */
#ifndef BOARD_CONSOLE_H
#define BOARD_CONSOLE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

void Board_Console_Init(void);

/** 主循环调用：非阻塞发送队列中的数据 */
void Board_Console_Poll(void);

/** 尝试入队一行文本（超长截断）；ISR 中请勿调用 */
void Board_Console_Print(const char *text);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_CONSOLE_H */
