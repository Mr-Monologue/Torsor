/**
 * @file board_console.c
 * @brief USART1 后台发送环形缓冲
 */

#include "board_console.h"

#include "usart.h"

#include <string.h>

#define BOARD_CONSOLE_BUF_SIZE 1024U

static uint8_t s_buf[BOARD_CONSOLE_BUF_SIZE];
static volatile uint16_t s_head;
static volatile uint16_t s_tail;

void Board_Console_Init(void)
{
  s_head = 0U;
  s_tail = 0U;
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
      break; /* 满则丢弃剩余，避免阻塞 */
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
  uint16_t n;
  uint16_t chunk;

  if (tail == head)
  {
    return;
  }

  if (head > tail)
  {
    n = (uint16_t)(head - tail);
  }
  else
  {
    n = (uint16_t)(BOARD_CONSOLE_BUF_SIZE - tail);
  }

  /* 每次最多送 64 字节，避免长时间占住主循环 */
  chunk = (n > 64U) ? 64U : n;
  if (HAL_UART_Transmit(&huart1, &s_buf[tail], chunk, 5U) == HAL_OK)
  {
    tail = (uint16_t)((tail + chunk) % BOARD_CONSOLE_BUF_SIZE);
    s_tail = tail;
  }
}
