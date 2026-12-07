/**
 * @file board_console.c
 * @brief USART1 后台发送环形缓冲（非阻塞 TXE 泵，避免长时间占住主循环丢 RX）
 */

#include "board_console.h"

#if !defined(BOARD_CONSOLE_HOST_TX_TEST) && !defined(BOARD_UART_RX_HOST_TEST)
#include "usart.h"
#endif

#include <string.h>

#ifndef BOARD_CONSOLE_BUF_SIZE
#define BOARD_CONSOLE_BUF_SIZE 1024U
#endif

#ifndef BOARD_CONSOLE_TX_CHUNK
#define BOARD_CONSOLE_TX_CHUNK 16U
#endif

static uint8_t s_buf[BOARD_CONSOLE_BUF_SIZE];
static volatile uint16_t s_head;
static volatile uint16_t s_tail;

#if defined(BOARD_UART_RX_HOST_TEST) || defined(BOARD_CONSOLE_HOST_TX_TEST)
/* 主机：记录“已交给线”的字节；可配置每次 Poll 最多送出数 */
static uint8_t s_host_wire[4096];
static uint16_t s_host_wire_len;
static uint16_t s_host_tx_budget = 0xFFFFU;

void Board_Console_HostResetWire(void)
{
  s_host_wire_len = 0U;
  s_host_wire[0] = 0;
}

void Board_Console_HostSetTxBudget(uint16_t n)
{
  s_host_tx_budget = n;
}

uint16_t Board_Console_HostWireLen(void)
{
  return s_host_wire_len;
}

const char *Board_Console_HostWire(void)
{
  s_host_wire[s_host_wire_len] = 0;
  return (const char *)s_host_wire;
}
#endif

void Board_Console_Init(void)
{
  s_head = 0U;
  s_tail = 0U;
}

uint16_t Board_Console_FreeSpace(void)
{
  uint16_t head = s_head;
  uint16_t tail = s_tail;

  if (head >= tail)
  {
    return (uint16_t)((BOARD_CONSOLE_BUF_SIZE - 1U) - (head - tail));
  }
  return (uint16_t)((tail - head) - 1U);
}

uint8_t Board_Console_TryPrint(const char *text)
{
  uint16_t need = 0U;
  uint16_t head;
  uint16_t next;
  const char *p;

  if (text == 0)
  {
    return 0U;
  }

  p = text;
  while (*p != '\0')
  {
    need++;
    p++;
  }

  if (need == 0U)
  {
    return 1U;
  }
  if (need > Board_Console_FreeSpace())
  {
    return 0U;
  }

  head = s_head;
  p = text;
  while (*p != '\0')
  {
    next = (uint16_t)((head + 1U) % BOARD_CONSOLE_BUF_SIZE);
    s_buf[head] = (uint8_t)(*p);
    head = next;
    p++;
  }
  s_head = head;
  return 1U;
}

void Board_Console_Print(const char *text)
{
  uint16_t head;
  uint16_t next;

  if (text == 0)
  {
    return;
  }

  head = s_head;
  while (*text != '\0')
  {
    next = (uint16_t)((head + 1U) % BOARD_CONSOLE_BUF_SIZE);
    if (next == s_tail)
    {
      break;
    }
    s_buf[head] = (uint8_t)(*text);
    head = next;
    text++;
  }
  s_head = head;
}

void Board_Console_Poll(void)
{
  uint16_t tail = s_tail;
  uint16_t head = s_head;
  uint16_t sent = 0U;

  while ((tail != head) && (sent < BOARD_CONSOLE_TX_CHUNK))
  {
#if defined(BOARD_UART_RX_HOST_TEST) || defined(BOARD_CONSOLE_HOST_TX_TEST)
    if (sent >= s_host_tx_budget)
    {
      break;
    }
    if (s_host_wire_len < (uint16_t)(sizeof(s_host_wire) - 1U))
    {
      s_host_wire[s_host_wire_len++] = s_buf[tail];
    }
    tail = (uint16_t)((tail + 1U) % BOARD_CONSOLE_BUF_SIZE);
    sent++;
#else
    if (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_TXE) == 0U)
    {
      break; /* 硬件未就绪：立即返回，让主循环抽 RX */
    }
    huart1.Instance->TDR = s_buf[tail];
    tail = (uint16_t)((tail + 1U) % BOARD_CONSOLE_BUF_SIZE);
    sent++;
#endif
  }

  if (sent > 0U)
  {
    s_tail = tail;
  }
}

#if defined(BOARD_CONSOLE_TEST)
static uint16_t Board_Console_CopyRange(char *dst, uint16_t dst_cap, uint8_t consume)
{
  uint16_t head;
  uint16_t tail;
  uint16_t n = 0U;

  if ((dst == 0) || (dst_cap == 0U))
  {
    return 0U;
  }

  head = s_head;
  tail = s_tail;
  while ((tail != head) && ((n + 1U) < dst_cap))
  {
    dst[n] = (char)s_buf[tail];
    n++;
    tail = (uint16_t)((tail + 1U) % BOARD_CONSOLE_BUF_SIZE);
  }
  dst[n] = '\0';
  if (consume != 0U)
  {
    s_tail = s_head;
  }
  return n;
}

uint16_t Board_Console_CopyQueued(char *dst, uint16_t dst_cap)
{
  return Board_Console_CopyRange(dst, dst_cap, 0U);
}

uint16_t Board_Console_DrainQueued(char *dst, uint16_t dst_cap)
{
  return Board_Console_CopyRange(dst, dst_cap, 1U);
}
#endif
