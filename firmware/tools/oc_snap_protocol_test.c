/**
 * @file oc_snap_protocol_test.c
 * @brief 主机侧：实际 app_oc_snapshot.c + board_console.c
 *
 * 构建：
 *   gcc -std=c11 -Wall -Wextra -O0 -DAPP_OC_SNAP_TEST -DBOARD_CONSOLE_TEST ^
 *       -DBOARD_CONSOLE_BUF_SIZE=512 -I../app -I../board -I. ^
 *       -o oc_snap_protocol_test.exe ^
 *       oc_snap_protocol_test.c ../app/app_oc_snapshot.c ../board/board_console.c
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#include "app_oc_snapshot.h"
#include "board_console.h"
#include "board_current.h"
#include "usart.h"

static Board_CurrentSample_t s_sample;
static float s_off_u, s_off_v, s_off_w;
static float s_scale = 0.001f;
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

UART_HandleTypeDef huart1;
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *huart, uint8_t *pData,
                                    uint16_t Size, uint32_t Timeout)
{
  (void)huart; (void)pData; (void)Size; (void)Timeout;
  return HAL_OK;
}

static int g_fail;
static int g_pass;

static void expect(int cond, const char *name)
{
  if (cond) { printf("PASS  %s\n", name); g_pass++; }
  else { printf("FAIL  %s\n", name); g_fail++; }
}

static void set_sample(uint16_t raw_u, float i_u)
{
  s_sample.raw_u = raw_u;
  s_sample.raw_v = (uint16_t)(raw_u + 1U);
  s_sample.raw_w = (uint16_t)(raw_u + 2U);
  s_sample.i_u_a = i_u;
  s_sample.i_v_a = i_u * 0.5f;
  s_sample.i_w_a = -i_u;
}

static uint8_t publish(uint8_t reason, uint8_t trip, uint32_t tick)
{
  App_OcSnapPreMoe_t pre = {1U, 1U};
  return App_OcSnap_PublishFirst(&pre, 100U, 200U, 300U, 4000U,
                                 reason, trip, 1U, 2U, 10U, tick,
                                 1.5f, 20.0f, 0.5f, 3.0f);
}

static volatile uint32_t s_inj_tick;
static volatile uint16_t s_inj_raw;
static volatile uint8_t s_moe_path_ok;
static volatile uint8_t s_inj_armed; /* 单次注入，避免 reclaim 环重复触发 */

static void inject_publish(void)
{
  if (s_inj_armed == 0U)
  {
    return;
  }
  s_inj_armed = 0U;
  set_sample(s_inj_raw, 4.0f);
  if (publish(5U, 0U, s_inj_tick) == 1U)
  {
    s_moe_path_ok = 1U;
  }
}

static void expect_even_seq(const char *name)
{
  expect((g_app_oc_snap_seq & 1U) == 0U, name);
}

static int parse_id_after(const char *s, const char *key, unsigned long *out_id)
{
  const char *p = strstr(s, key);
  if (p == 0) { return 0; }
  p = strstr(p, "id=");
  if (p == 0) { return 0; }
  return (sscanf(p, "id=%lu", out_id) == 1);
}

/** 刷出实际 PollPrint 入队内容并核对三行同一 record_id */
static void flush_print_and_check_ids(uint32_t expect_id, const char *tag)
{
  char buf[2048];
  unsigned long id1 = 0, id2 = 0, id3 = 0;
  uint32_t attempts = 0U;
  App_OcSnapshot_t out;

  Board_Console_Init();
  while ((App_OcSnap_IsPrintPending() != 0U) && (attempts < 16U))
  {
    App_OcSnap_PollPrint();
    attempts++;
  }
  expect(App_OcSnap_IsPrintPending() == 0U, tag);
  (void)Board_Console_DrainQueued(buf, (uint16_t)sizeof(buf));

  expect(parse_id_after(buf, "OC_SNAP1", &id1) != 0, "uart has OC_SNAP1 id");
  expect(parse_id_after(buf, "OC_SNAP2", &id2) != 0, "uart has OC_SNAP2 id");
  expect(parse_id_after(buf, "OC_SNAP3", &id3) != 0, "uart has OC_SNAP3 id");
  expect((id1 == id2) && (id2 == id3) && (id1 == (unsigned long)expect_id),
         "uart three lines same record_id");
  expect(App_OcSnap_TryRead(&out) == 1U && out.record_id == expect_id,
         "TryRead matches uart record_id");
}

/* ---- cases ---- */

static void test_commit_empty_then_isr_before_seqend(void)
{
  App_OcSnapshot_t out;
  App_OcSnap_Init();
  Board_Console_Init();

  set_sample(100U, 3.5f);
  expect(publish(1U, 0U, 1000U) == 1U, "W1 seed old");
  App_OcSnap_RequestClear();

  s_inj_tick = 9000U;
  s_inj_raw = 999U;
  s_moe_path_ok = 0U;
  s_inj_armed = 1U;
  /* Commit 见空返回后、SeqEnd 前注入 → 曾会永久留 shadow */
  App_OcSnap_Hook_BeforeClearSeqEnd = inject_publish;
  App_OcSnap_PollClear();
  App_OcSnap_Hook_BeforeClearSeqEnd = 0;

  expect(s_moe_path_ok == 1U, "W1 Publish in commit-seqend window ok");
  expect_even_seq("W1 seq even");
  expect(App_OcSnap_IsClearPending() == 0U, "W1 clear done");
  expect(App_OcSnap_TryRead(&out) == 1U, "W1 TryRead after reclaim");
  expect(out.record_id == 2U && out.raw_u == 999U && out.tick_ms == 9000U,
         "W1 fault not stuck in shadow");
  /* 启动与历史解耦：有可读故障时清除空闲即允许（不再挡启动） */
  expect(App_OcSnap_IsStartAllowed() == 1U, "W1 clear idle allows start gate");

  /* 后续 Poll / 打印 */
  App_OcSnap_PollClear();
  expect(App_OcSnap_TryRead(&out) == 1U && out.record_id == 2U, "W1 Poll keeps fault");
  flush_print_and_check_ids(2U, "W1 print done");
  expect(App_OcSnap_IsStartAllowed() == 1U, "W1 still clear-idle after print");
}

static void test_decide_erase_status_windows(void)
{
  App_OcSnapshot_t out;

  App_OcSnap_Init();
  set_sample(110U, 3.2f);
  expect(publish(1U, 0U, 1100U) == 1U, "T2 seed");
  App_OcSnap_RequestClear();
  s_inj_tick = 2200U; s_inj_raw = 900U; s_moe_path_ok = 0U; s_inj_armed = 1U;
  App_OcSnap_Hook_AfterClearDecide = inject_publish;
  App_OcSnap_PollClear();
  App_OcSnap_Hook_AfterClearDecide = 0;
  expect(s_moe_path_ok && (App_OcSnap_TryRead(&out) == 1U) && out.tick_ms == 2200U,
         "T2 after-decide retained");
  expect_even_seq("T2 seq even");

  App_OcSnap_Init();
  set_sample(120U, 3.1f);
  expect(publish(1U, 0U, 1200U) == 1U, "T3 seed");
  App_OcSnap_RequestClear();
  s_inj_tick = 3200U; s_inj_raw = 910U; s_moe_path_ok = 0U; s_inj_armed = 1U;
  App_OcSnap_Hook_DuringClearErase = inject_publish;
  App_OcSnap_PollClear();
  App_OcSnap_Hook_DuringClearErase = 0;
  expect(s_moe_path_ok && (App_OcSnap_TryRead(&out) == 1U) && out.raw_u == 910U,
         "T3 during-erase retained");
  expect_even_seq("T3 seq even");

  App_OcSnap_Init();
  set_sample(130U, 3.0f);
  expect(publish(1U, 0U, 1300U) == 1U, "T4 seed");
  App_OcSnap_RequestClear();
  s_inj_tick = 4200U; s_inj_raw = 920U; s_moe_path_ok = 0U; s_inj_armed = 1U;
  App_OcSnap_Hook_DuringClearStatusUpdate = inject_publish;
  App_OcSnap_PollClear();
  App_OcSnap_Hook_DuringClearStatusUpdate = 0;
  expect(s_moe_path_ok && (App_OcSnap_TryRead(&out) == 1U) && out.raw_u == 920U,
         "T4 status-update retained");
  expect(App_OcSnap_IsStartAllowed() == 1U, "T4 clear idle");
  expect_even_seq("T4 seq even");
}

static void test_pending_new_and_start_gate(void)
{
  App_OcSnapshot_t out;
  App_OcSnap_Init();
  set_sample(200U, 3.5f);
  expect(publish(1U, 0U, 2000U) == 1U, "T5 old");
  App_OcSnap_RequestClear();
  set_sample(201U, 4.0f);
  expect(publish(2U, 1U, 2100U) == 1U, "T5 new during pending");
  App_OcSnap_PollClear();
  expect(App_OcSnap_TryRead(&out) == 1U && out.record_id == 2U, "T5 kept");
  expect(App_OcSnap_IsStartAllowed() == 1U, "T5 clear idle");

  App_OcSnap_Init();
  set_sample(1U, 3.0f);
  expect(publish(1U, 0U, 1U) == 1U, "T6 first");
  expect(publish(2U, 0U, 2U) == 0U, "T6 reject overwrite");
  App_OcSnap_AllowNextFaultReplace();
  expect(publish(2U, 0U, 3U) == 1U, "T6 replace after start arm");
  expect(App_OcSnap_TryRead(&out) == 1U && out.record_id == 2U && out.tick_ms == 3U,
         "T6 new id after arm");
}

static void test_uart_retry_same_id(void)
{
  App_OcSnapshot_t out;
  char filler[100];
  App_OcSnap_Init();
  Board_Console_Init();
  set_sample(400U, 6.0f);
  expect(publish(4U, 0U, 4000U) == 1U, "T7 publish");
  expect(App_OcSnap_TryRead(&out) == 1U, "T7 read");

  memset(filler, 'X', sizeof(filler) - 3U);
  filler[sizeof(filler) - 3U] = '\r';
  filler[sizeof(filler) - 2U] = '\n';
  filler[sizeof(filler) - 1U] = '\0';
  while (Board_Console_TryPrint(filler) != 0U) { }
  App_OcSnap_PollPrint();
  expect(App_OcSnap_IsPrintPending() == 1U, "T7 pending after full buf");

  Board_Console_Init();
  flush_print_and_check_ids(out.record_id, "T7 print drained");
}

/** 将环缓抽到 HostWire（Poll 每轮最多 16 字节） */
static void flush_console_to_wire(void)
{
  uint16_t prev = 0U;
  uint32_t stable = 0U;
  uint32_t guard = 0U;
  while (guard < 8192U)
  {
    Board_Console_Poll();
    if (Board_Console_HostWireLen() == prev)
    {
      stable++;
      if (stable > 8U)
      {
        break;
      }
    }
    else
    {
      stable = 0U;
      prev = Board_Console_HostWireLen();
    }
    guard++;
  }
}

/** 统计 buf 中 OC_SNAP{k} 行的 id 序列是否恰好为 expect_ids */
static void expect_snap_id_sequence(const char *buf, const unsigned long *expect_ids,
                                    unsigned n_expect, const char *tag)
{
  unsigned long got[8];
  unsigned n_got = 0U;
  const char *p = buf;
  unsigned i;

  while ((n_got < 8U) && (p != 0) && (*p != '\0'))
  {
    const char *s1 = strstr(p, "OC_SNAP");
    unsigned long id = 0UL;
    if (s1 == 0)
    {
      break;
    }
    if (sscanf(s1, "OC_SNAP%*u id=%lu", &id) == 1)
    {
      got[n_got++] = id;
    }
    p = s1 + 7;
  }
  expect(n_got == n_expect, tag);
  for (i = 0U; (i < n_expect) && (i < n_got); i++)
  {
    expect(got[i] == expect_ids[i], tag);
  }
}

static volatile uint8_t s_print_inj_armed;

/** SNAP1 入队后注入 OC_W（只触发一次） */
static void inject_oc_w_after_snap1(void)
{
  if (s_print_inj_armed == 0U)
  {
    return;
  }
  if (App_OcSnap_GetPrintLine() != 1U)
  {
    return;
  }
  s_print_inj_armed = 0U;
  App_OcSnap_AllowNextFaultReplace();
  set_sample(20U, 4.0f);
  (void)publish(5U, 2U, 200U);
}

/**
 * 规则 4：旧 id 第 1 行入队后换新 id；两组各完整三行，不混、不丢。
 * TX 畅通与 TX 先满后恢复各验一次。
 */
static void test_print_rearm_two_records(void)
{
  App_OcSnapshot_t out;
  char buf[4096];
  unsigned long seq_free[6] = {1UL, 1UL, 1UL, 2UL, 2UL, 2UL};
  unsigned long seq_busy[6] = {1UL, 1UL, 1UL, 2UL, 2UL, 2UL};
  char filler[100];
  uint32_t attempts;

  /* ---- TX 畅通：SNAP1(id=1) 钩子内发布 id=2 ---- */
  App_OcSnap_Init();
  Board_Console_Init();
  Board_Console_HostResetWire();
  Board_Console_HostSetTxBudget(0xFFFF);
  set_sample(10U, 3.0f);
  expect(publish(4U, 1U, 100U) == 1U, "P8 seed V");
  expect(App_OcSnap_TryRead(&out) == 1U && out.record_id == 1U, "P8 id1");
  s_print_inj_armed = 1U;
  App_OcSnap_Hook_AfterPrintLine = inject_oc_w_after_snap1;
  attempts = 0U;
  while ((App_OcSnap_IsPrintPending() != 0U) && (attempts < 64U))
  {
    App_OcSnap_PollPrint();
    Board_Console_Poll(); /* 抽空环缓，避免 6 行撑爆 512 */
    attempts++;
  }
  App_OcSnap_Hook_AfterPrintLine = 0;
  flush_console_to_wire();
  expect(App_OcSnap_IsPrintPending() == 0U, "P8 free drained");
  expect(App_OcSnap_TryRead(&out) == 1U && out.record_id == 2U, "P8 id2 live");
  expect_snap_id_sequence(Board_Console_HostWire(), seq_free, 6U, "P8 free 1,1,1,2,2,2");

  /* ---- TX 填满：副本已取、SNAP1 未出队时换 id，恢复后两组完整 ---- */
  App_OcSnap_Init();
  Board_Console_Init();
  Board_Console_HostResetWire();
  set_sample(11U, 3.1f);
  expect(publish(4U, 1U, 110U) == 1U, "P9 seed V");
  memset(filler, 'Y', sizeof(filler) - 3U);
  filler[sizeof(filler) - 3U] = '\r';
  filler[sizeof(filler) - 2U] = '\n';
  filler[sizeof(filler) - 1U] = '\0';
  while (Board_Console_TryPrint(filler) != 0U) { }
  App_OcSnap_PollPrint(); /* 取副本；TryPrint 失败则 line 仍 0、have_copy=1 */
  App_OcSnap_AllowNextFaultReplace();
  set_sample(21U, 4.1f);
  expect(publish(5U, 2U, 210U) == 1U, "P9 publish W");
  Board_Console_Init(); /* 腾空环缓中的填充物 */
  Board_Console_HostResetWire();
  Board_Console_HostSetTxBudget(0xFFFF);
  attempts = 0U;
  while ((App_OcSnap_IsPrintPending() != 0U) && (attempts < 64U))
  {
    App_OcSnap_PollPrint();
    Board_Console_Poll();
    attempts++;
  }
  flush_console_to_wire();
  expect(App_OcSnap_IsPrintPending() == 0U, "P9 busy drained");
  expect_snap_id_sequence(Board_Console_HostWire(), seq_busy, 6U, "P9 busy 1,1,1,2,2,2");
  (void)buf;
}

int main(void)
{
  printf("oc_snap host test (shadow reclaim + uart id capture)\n\n");

  test_commit_empty_then_isr_before_seqend();
  test_decide_erase_status_windows();
  test_pending_new_and_start_gate();
  test_uart_retry_same_id();
  test_print_rearm_two_records();

  printf("\nRESULT: %d passed, %d failed\n", g_pass, g_fail);
  printf("Unverified: board TIM1/MOE/UART HW, sameTrig.\n");
  return (g_fail == 0) ? 0 : 1;
}
