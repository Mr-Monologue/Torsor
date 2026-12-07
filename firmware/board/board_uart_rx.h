/**
 * @file board_uart_rx.h
 * @brief USART1 接收环缓：清 ORE 等错误后抽干 RXNE，供主循环取字节
 *
 * 硬件 FIFO 在 CubeMX 中关闭时，RDR 实质深度为 1。阻塞发送期间若不抽 RX，
 * 易 ORE 丢字节（运行中 '0' 丢失的高可信原因）。本模块不改 CubeMX。
 */
#ifndef BOARD_UART_RX_H
#define BOARD_UART_RX_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

void Board_UartRx_Init(void);

/** 清错误标志并尽可能抽干硬件 RX 到环缓（主循环高频调用） */
void Board_UartRx_PollHw(void);

/**
 * @brief 从软件环缓取 1 字节
 * @return 1=取到，0=空
 */
uint8_t Board_UartRx_GetByte(uint8_t *out);

/** 环缓曾溢出（置位后保持至 ClearOverflow） */
uint8_t Board_UartRx_TakeOverflow(void);

#if defined(BOARD_UART_RX_HOST_TEST)
void Board_UartRx_HostSetCap(uint8_t cap);
void Board_UartRx_HostResetHw(void);
uint8_t Board_UartRx_HostPushHw(uint8_t b);
uint8_t Board_UartRx_HostOre(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* BOARD_UART_RX_H */
