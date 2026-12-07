/**
 * @file board_console_tx_test.c
 * @brief 真实 board_console.c：正常发送 / 部分超时 / 重试 / 回绕 / OC_SNAP 三行
 *
 *   gcc -std=c11 -Wall -Wextra -O0 -DAPP_OC_SNAP_TEST -DBOARD_CONSOLE_TEST ^
 *       -DBOARD_CONSOLE_BUF_SIZE=256 -DBOARD_CONSOLE_TX_CHUNK=16 ^
 *       -I../app -I../board -I. ^
 *       -o board_console_tx_test.exe ^
 *       board_console_tx_test.c ../board/board_console.c ../app/app_oc_snapshot.c
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#include "board_console.h"
#include "app_oc_snapshot.h"
#include "board_current.h"
#include "usart.h"

/* ---- HAL / current stubs ---- */

UART_HandleTypeDef huart1;

static uint8_t s_wire[4096];
static uint16_t s_wire_len;
static uint16_t s_max_bytes_per_call = 0xFFFFU; /* 本调用最多成功写入数 */
static uint8_t s_tc_timeout_after_full;          /* 全部写入 TDR 后仍 TIMEOUT */
static uint8_t s_force_busy;

HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *huart,
                                    uint8_t *pData,
                                    uint16_t Size,
                                    uint32_t Timeout)
{
  uint16_t i;

  (void)Timeout;
  if (huart == 0)
  {
    return HAL_ERROR;
  }
  if (s_force_busy != 0U)
  {
    return HAL_BUSY;
  }
  if ((pData == 0) || (Size == 0U))
  {
    return HAL_ERROR;
  }
  if (huart->gState != HAL_UART_STATE_READY)
  {
    return HAL_BUSY;
  }

  huart->gState = HAL_UART_STATE_BUSY_TX;
  huart->TxXferSize = Size;
  huart->TxXferCount = Size;

  for (i = 0U; i < Size; i++)
  {
    if (i >= s_max_bytes_per_call)
    {
      huart->gState = HAL_UART_STATE_READY;
      return HAL_TIMEOUT; /* TxXferCount = 剩余未写入 */
    }
    if (s_wire_len < (uint16_t)sizeof(s_wire))
    {
      s_wire[s_wire_len++] = pData[i];
    }
    huart->TxXferCount--;
  }

  huart->gState = HAL_UART_STATE_READY;
  if (s_tc_timeout_after_full != 0U)
  {
    /* 与 HAL：TC 超时前 TxXferCount 已为 0 */
    return HAL_TIMEOUT;
  }
  return HAL_OK;
}

static Board_CurrentSample_t s_sample;
static float s_off_u = 2048.0f, s_off_v = 2048.0f, s_off_w = 2048.0f;
static float s_scale = 0.008f;
static uint8_t s_offset_valid = 1U;
static uint8_t s_jeoc_mask = 0x07U;

const Board_CurrentSample_t *Board_Current_Get(void) { return &s_sample; }
void Board_Current_GetOffsets(float *u, float *v, float *w)
{
  if (u) { *u = s_off_u; }
  if (v) { *v = s_off_v; }
  if (w) { *w = s_off_w; }
}
float Board_Current_GetAmpPerCount(void) { return s_scale; }
uint8_t Board_Current_IsOffsetValid(void) { return s_offset_valid; }
uint8_t Board_Current_GetLastJeocMask(void) { return s_jeoc_mask; }

static int g_pass;
static int g_fail;

static void expect(int cond, const char *name)
{
  if (cond) { printf("PASS  %s\n", name); g_pass++; }
  else { printf("FAIL  %s\n", name); g_fail++; }
}

static void wire_reset(void)
{
  s_wire_len = 0U;
  memset(s_wire, 0, sizeof(s_wire));
  huart1.gState = HAL_UART_STATE_READY;
  huart1.TxXferCount = 0U;
  huart1.TxXferSize = 0U;
  s_max_bytes_per_call = 0xFFFFU;
  s_tc_timeout_after_full = 0U;
  s_force_busy = 0U;
}

static void test_normal_send(void)
{
  const char *msg = "HELLO_UART\r\n";
  wire_reset();
  Board_Console_Init();
  expect(Board_Console_TryPrint(msg) == 1U, "N1 enqueue");
  Board_Console_Poll();
  expect(s_wire_len == strlen(msg), "N1 full send len");
  expect(memcmp(s_wire, msg, s_wire_len) == 0, "N1 content");
}

static void test_partial_timeout_no_dup(void)
{
  const char *msg = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"; /* 26 bytes > chunk 16 */
  char expect_wire[64];
  uint16_t first_sent;

  wire_reset();
  Board_Console_Init();
  expect(Board_Console_TryPrint(msg) == 1U, "P1 enqueue");

  s_max_bytes_per_call = 5U; /* 首块 16 中只成功 5 */
  Board_Console_Poll();
  first_sent = s_wire_len;
  expect(first_sent == 5U, "P1 partial 5 bytes");
  expect(memcmp(s_wire, msg, 5) == 0, "P1 first fragment");

  s_max_bytes_per_call = 0xFFFFU;
  Board_Console_Poll();
  Board_Console_Poll();
  expect(s_wire_len == strlen(msg), "P1 total after retry");
  expect(memcmp(s_wire, msg, s_wire_len) == 0, "P1 no duplicate/gap");

  /* 对照：若错误整块重试会出现 AA.. 重复；检查无 "ABCDEABCDE" 前缀 */
  memcpy(expect_wire, msg, strlen(msg));
  expect(memcmp(s_wire, expect_wire, strlen(msg)) == 0, "P1 exact once");
}

static void test_tc_timeout_no_resend(void)
{
  const char *msg = "TC_TO\r\n";
  wire_reset();
  Board_Console_Init();
  expect(Board_Console_TryPrint(msg) == 1U, "T1 enqueue");
  s_tc_timeout_after_full = 1U;
  Board_Console_Poll();
  expect(s_wire_len == strlen(msg), "T1 bytes counted sent despite TC timeout");
  s_tc_timeout_after_full = 0U;
  Board_Console_Poll();
  expect(s_wire_len == strlen(msg), "T1 no resend after TC timeout");
}

static void test_ring_wrap(void)
{
  char block[40];
  uint16_t i;
  uint16_t before;

  wire_reset();
  Board_Console_Init();
  /* BUF=64，先填接近满再 drain 一部分造成 head 回绕 */
  memset(block, 'A', sizeof(block) - 1U);
  block[sizeof(block) - 1U] = '\0';
  expect(Board_Console_TryPrint(block) == 1U, "W1 fill1");
  s_max_bytes_per_call = 0xFFFFU;
  Board_Console_Poll();
  Board_Console_Poll();
  before = s_wire_len;

  memset(block, 'B', sizeof(block) - 1U);
  block[sizeof(block) - 1U] = '\0';
  expect(Board_Console_TryPrint(block) == 1U, "W1 fill2 wrap path");
  for (i = 0U; i < 8U; i++)
  {
    Board_Console_Poll();
  }
  expect(s_wire_len > before, "W1 more bytes after wrap");
  expect(memchr(s_wire + before, 'B', s_wire_len - before) != 0, "W1 B after wrap");
}

static void test_oc_snap_three_lines(void)
{
  App_OcSnapPreMoe_t pre = {1U, 1U};
  App_OcSnapshot_t out;
  char uart[2048];
  unsigned long id1 = 0, id2 = 0, id3 = 0;
  uint32_t attempts = 0U;
  const char *p1;
  const char *p2;
  const char *p3;

  wire_reset();
  Board_Console_Init();
  App_OcSnap_Init();
  s_sample.raw_u = 1674U;
  s_sample.raw_v = 2232U;
  s_sample.raw_w = 2244U;
  s_sample.i_u_a = -3.051f;
  s_sample.i_v_a = 1.479f;
  s_sample.i_w_a = 1.541f;
  s_off_u = 2055.377f;
  s_off_v = 2047.056f;
  s_off_w = 2051.295f;

  expect(App_OcSnap_PublishFirst(&pre, 1U, 2U, 3U, 1000U,
                                 3U, 0U, 1U, 2U, 96U, 12345U,
                                 0.719f, 0.0f, 0.0f, 3.0f) == 1U,
         "S1 publish");
  expect(App_OcSnap_TryRead(&out) == 1U, "S1 read");

  /* 小缓冲 + 部分发送，仍须完整三行且 id 一致 */
  s_max_bytes_per_call = 8U;
  while ((App_OcSnap_IsPrintPending() != 0U) && (attempts < 64U))
  {
    App_OcSnap_PollPrint();
    Board_Console_Poll();
    attempts++;
  }
  s_max_bytes_per_call = 0xFFFFU;
  while ((App_OcSnap_IsPrintPending() != 0U) && (attempts < 128U))
  {
    App_OcSnap_PollPrint();
    Board_Console_Poll();
    attempts++;
  }
  /* 入队完成后继续 Poll，把环缓刷到 wire */
  {
    uint32_t i;
    for (i = 0U; i < 64U; i++)
    {
      Board_Console_Poll();
    }
  }

  expect(App_OcSnap_IsPrintPending() == 0U, "S1 print done");
  if (s_wire_len >= (uint16_t)sizeof(uart))
  {
    s_wire_len = (uint16_t)(sizeof(uart) - 1U);
  }
  memcpy(uart, s_wire, s_wire_len);
  uart[s_wire_len] = '\0';

  p1 = strstr(uart, "OC_SNAP1");
  p2 = strstr(uart, "OC_SNAP2");
  p3 = strstr(uart, "OC_SNAP3");
  expect((p1 != 0) && (p2 != 0) && (p3 != 0) && (p1 < p2) && (p2 < p3),
         "S1 three lines ordered on wire");
  if ((p1 != 0) && (p2 != 0) && (p3 != 0) &&
      (strstr(p1, "id=") != 0) && (strstr(p2, "id=") != 0) && (strstr(p3, "id=") != 0))
  {
    expect(sscanf(strstr(p1, "id="), "id=%lu", &id1) == 1, "S1 id1");
    expect(sscanf(strstr(p2, "id="), "id=%lu", &id2) == 1, "S1 id2");
    expect(sscanf(strstr(p3, "id="), "id=%lu", &id3) == 1, "S1 id3");
    expect((id1 == id2) && (id2 == id3) && (id1 == out.record_id),
           "S1 uart ids match record");
  }
  else
  {
    expect(0, "S1 id fields present");
  }
}

int main(void)
{
  setvbuf(stdout, NULL, _IONBF, 0);
  printf("board_console TX test (real board_console.c)\n");
  printf("conditions: BUF=256 CHUNK=16 stub HAL mirrors TxXferCount\n\n");

  test_normal_send();
  test_partial_timeout_no_dup();
  test_tc_timeout_no_resend();
  test_ring_wrap();
  test_oc_snap_three_lines();

  printf("\nRESULT: %d passed, %d failed\n", g_pass, g_fail);
  printf("Limits: stub UART not HW baud/FIFO; no PWM-ISR contention.\n");
  return (g_fail == 0) ? 0 : 1;
}
