/**
 * @file board_uart_rx.c
 * @brief USART1 非阻塞接收环缓 + 错误恢复
 */

#include "board_uart_rx.h"

#if !defined(BOARD_UART_RX_HOST_TEST)
#include "usart.h"
#endif

#ifndef BOARD_UART_RX_RING
#define BOARD_UART_RX_RING 128U
#endif

static uint8_t s_rx[BOARD_UART_RX_RING];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;
static volatile uint8_t s_rx_overflow;

#if defined(BOARD_UART_RX_HOST_TEST)
/* 主机：有限“硬件”槽（默认 1，模拟 FIFO 关闭） */
static uint8_t s_hw_slot[4];
static uint8_t s_hw_count;
static uint8_t s_hw_cap = 1U;
static uint8_t s_hw_ore;

void Board_UartRx_HostSetCap(uint8_t cap)
{
  s_hw_cap = (cap == 0U) ? 1U : ((cap > 4U) ? 4U : cap);
}

void Board_UartRx_HostResetHw(void)
{
  s_hw_count = 0U;
  s_hw_ore = 0U;
}

uint8_t Board_UartRx_HostPushHw(uint8_t b)
{
  if (s_hw_count >= s_hw_cap)
  {
    s_hw_ore = 1U;
    /* 溢出：丢弃新字节（与常见 UART ORE 行为一致） */
    return 0U;
  }
  s_hw_slot[s_hw_count++] = b;
  return 1U;
}

uint8_t Board_UartRx_HostOre(void)
{
  return s_hw_ore;
}
#endif

void Board_UartRx_Init(void)
{
  s_rx_head = 0U;
  s_rx_tail = 0U;
  s_rx_overflow = 0U;
#if defined(BOARD_UART_RX_HOST_TEST)
  s_hw_count = 0U;
  s_hw_ore = 0U;
#endif
}

static void Board_UartRx_Push(uint8_t b)
{
  uint16_t next = (uint16_t)((s_rx_head + 1U) % BOARD_UART_RX_RING);
  if (next == s_rx_tail)
  {
    s_rx_overflow = 1U;
    return;
  }
  s_rx[s_rx_head] = b;
  s_rx_head = next;
}

void Board_UartRx_PollHw(void)
{
#if defined(BOARD_UART_RX_HOST_TEST)
  if (s_hw_ore != 0U)
  {
    /* 清 ORE：丢弃槽内陈旧数据并复位 */
    s_hw_count = 0U;
    s_hw_ore = 0U;
    s_rx_overflow = 1U;
  }
  while (s_hw_count > 0U)
  {
    uint8_t b = s_hw_slot[0];
    uint8_t i;
    for (i = 1U; i < s_hw_count; i++)
    {
      s_hw_slot[i - 1U] = s_hw_slot[i];
    }
    s_hw_count--;
    Board_UartRx_Push(b);
  }
#else
  USART_TypeDef *usart = huart1.Instance;

  if (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_ORE) != 0U)
  {
    __HAL_UART_CLEAR_FLAG(&huart1, UART_CLEAR_OREF);
    (void)usart->RDR; /* 读 RDR 完成清除序列 */
    s_rx_overflow = 1U;
    huart1.ErrorCode = HAL_UART_ERROR_NONE;
    if (huart1.RxState != HAL_UART_STATE_READY)
    {
      huart1.RxState = HAL_UART_STATE_READY;
    }
  }
  if (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_FE) != 0U)
  {
    __HAL_UART_CLEAR_FLAG(&huart1, UART_CLEAR_FEF);
  }
  if (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_NE) != 0U)
  {
    __HAL_UART_CLEAR_FLAG(&huart1, UART_CLEAR_NEF);
  }

  while (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_RXNE) != 0U)
  {
    uint8_t b = (uint8_t)(usart->RDR & 0xFFU);
    Board_UartRx_Push(b);
  }
#endif
}

uint8_t Board_UartRx_GetByte(uint8_t *out)
{
  uint16_t tail;
  if (out == 0)
  {
    return 0U;
  }
  tail = s_rx_tail;
  if (tail == s_rx_head)
  {
    return 0U;
  }
  *out = s_rx[tail];
  s_rx_tail = (uint16_t)((tail + 1U) % BOARD_UART_RX_RING);
  return 1U;
}

uint8_t Board_UartRx_TakeOverflow(void)
{
  uint8_t v = s_rx_overflow;
  s_rx_overflow = 0U;
  return v;
}
