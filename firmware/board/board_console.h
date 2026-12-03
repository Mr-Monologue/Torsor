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

/** 尝试入队一行文本（空间不足时截断剩余）；ISR 中请勿调用 */
void Board_Console_Print(const char *text);

/**
 * @brief 整串入队（全有或全无）；空间不足返回 0 且不改动缓冲
 * @return 1=已完整入队，0=不足（可稍后重试）
 */
uint8_t Board_Console_TryPrint(const char *text);

/** 环形缓冲剩余可写字节数（含 1 字节哨兵空位） */
uint16_t Board_Console_FreeSpace(void);

#if defined(BOARD_CONSOLE_TEST)
/**
 * @brief 主机测试：拷贝当前已入队字节（不消费），以 '\\0' 结尾
 * @return 拷贝的数据字节数（不含结尾 0）
 */
uint16_t Board_Console_CopyQueued(char *dst, uint16_t dst_cap);

/** 主机测试：消费并清空已入队数据到 dst */
uint16_t Board_Console_DrainQueued(char *dst, uint16_t dst_cap);
#endif

#if defined(BOARD_UART_RX_HOST_TEST) || defined(BOARD_CONSOLE_HOST_TX_TEST)
void Board_Console_HostResetWire(void);
void Board_Console_HostSetTxBudget(uint16_t n);
uint16_t Board_Console_HostWireLen(void);
const char *Board_Console_HostWire(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* BOARD_CONSOLE_H */
