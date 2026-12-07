/**
 * @file app_openloop_cmd_test.c
 * @brief UART RX 环缓 + 启动采样门控；联编真实 board_current.c
 *
 *   gcc -std=c11 -Wall -Wextra -O0 ^
 *       -DAPP_OPENLOOP_TEST -DAPP_OC_SNAP_TEST -DBOARD_CONSOLE_TEST ^
 *       -DBOARD_UART_RX_HOST_TEST -DBOARD_CURRENT_HOST_TEST -DBOARD_VBUS_HOST_TEST ^
 *       -I../app -I../board -I../foc -I. ^
 *       -o app_openloop_cmd_test.exe ^
 *       app_openloop_cmd_test.c ../app/app_openloop_drag.c ../app/app_oc_snapshot.c ^
 *       ../app/app_vw_probe.c ^
 *       ../board/board_current.c ../board/board_console.c ../board/board_uart_rx.c ^
 *       ../board/board_deadline.c ../board/board_vbus.c ^
 *       ../foc/foc_openloop.c ../foc/foc_svpwm.c -lm
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#include "app_openloop_drag.h"
#include "app_config.h"
#include "app_oc_snapshot.h"
#include "app_vw_probe.h"
#include "board_console.h"
#include "board_current.h"
#include "board_pwm.h"
#include "board_uart_rx.h"
#include "board_vbus.h"
#include "usart.h"

UART_HandleTypeDef huart1;
static uint32_t s_tick;
static uint8_t s_moe, s_moe_hw;
static uint32_t s_enable_count;
static uint32_t s_clear_moe_count;
static uint32_t s_hook_inject_mode; /* 1=clip 2=stale-by-age */
static uint32_t s_ccr_u, s_ccr_v, s_ccr_w;
static const uint32_t s_arr_host = 1000U;

HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *h, uint8_t *p, uint16_t n, uint32_t t)
{ (void)h;(void)p;(void)n;(void)t; return HAL_OK; }
HAL_StatusTypeDef HAL_UART_Receive(UART_HandleTypeDef *h, uint8_t *p, uint16_t n, uint32_t t)
{ (void)h;(void)p;(void)n;(void)t; return HAL_TIMEOUT; }

void Board_Pwm_Init(void (*cb)(void))
{
  (void)cb;
  s_moe = 0;
  s_moe_hw = 0;
  s_ccr_u = s_arr_host / 2U;
  s_ccr_v = s_arr_host / 2U;
  s_ccr_w = s_arr_host / 2U;
}
void Board_Pwm_EnableOutput(void) { s_moe = 1; s_moe_hw = 1; s_enable_count++; }
void Board_Pwm_DisableOutput(void) { s_moe = 0; s_moe_hw = 0; }
void Board_Pwm_ClearMoe(void) { s_moe = 0; s_moe_hw = 0; s_clear_moe_count++; }
uint8_t Board_Pwm_IsOutputEnabled(void) { return s_moe; }
uint8_t Board_Pwm_GetMoeHw(void) { return s_moe_hw; }
void Board_Pwm_SetDutyUVW(float u, float v, float w)
{
  if (u < 0.f) { u = 0.f; }
  if (u > 1.f) { u = 1.f; }
  if (v < 0.f) { v = 0.f; }
  if (v > 1.f) { v = 1.f; }
  if (w < 0.f) { w = 0.f; }
  if (w > 1.f) { w = 1.f; }
  s_ccr_u = (uint32_t)(u * (float)s_arr_host + 0.5f);
  s_ccr_v = (uint32_t)(v * (float)s_arr_host + 0.5f);
  s_ccr_w = (uint32_t)(w * (float)s_arr_host + 0.5f);
}
void Board_Pwm_GetCcrUVW(uint32_t *u, uint32_t *v, uint32_t *w)
{
  if (u) { *u = s_ccr_u; }
  if (v) { *v = s_ccr_v; }
  if (w) { *w = s_ccr_w; }
}
uint32_t Board_Pwm_GetArr(void) { return s_arr_host; }

static int g_pass, g_fail;
static void expect(int c, const char *n)
{
  if (c) { printf("PASS  %s\n", n); g_pass++; }
  else { printf("FAIL  %s\n", n); g_fail++; }
}

static void host_set_tick(uint32_t ms)
{
  s_tick = ms;
  Board_Current_HostSetTick(ms);
}

static void host_reset_counters(void)
{
  s_enable_count = 0U;
  s_clear_moe_count = 0U;
  s_moe = 0U;
  s_moe_hw = 0U;
}

/** 经真实 board_current 记下一组完整样本（含校零有效） */
static void host_note_complete(uint16_t ru, uint16_t rv, uint16_t rw, uint32_t tick_ms)
{
  float iu = ((float)ru - 2048.f) * 0.008f;
  float iv = ((float)rv - 2048.f) * 0.008f;
  float iw = ((float)rw - 2048.f) * 0.008f;
  host_set_tick(tick_ms);
  Board_Current_HostSetLive(ru, rv, rw,
                            2048.f, 2048.f, 2048.f,
                            iu, iv, iw,
                            1U, 7U);
  Board_Current_HostPublish(1U);
}

static void host_arm_healthy_now(uint16_t ru, uint16_t rv, uint16_t rw)
{
  host_note_complete(ru, rv, rw, s_tick);
}

static void host_arm_healthy_default(void)
{
  host_arm_healthy_now(2055U, 2047U, 2051U);
}

/** 缺一拍：不刷新完整时标 */
static void host_miss_beat(void)
{
  Board_Current_HostPublish(0U);
}

static void host_hook_inject_clip(void)
{
  host_note_complete(0U, 2048U, 2048U, s_tick);
}

static void host_hook_inject_stale(void)
{
  /* 保持原完整样本时标，把观察时钟推过有效期 */
  host_set_tick(s_tick + APP_CFG_SAMPLE_START_MAX_AGE_MS + 1U);
}

static void host_hook_dispatch(void)
{
  if (s_hook_inject_mode == 1U)
  {
    host_hook_inject_clip();
  }
  else if (s_hook_inject_mode == 2U)
  {
    host_hook_inject_stale();
  }
}

static void host_hook_cross_ms_publish(void)
{
  /* 首检 now=100 已传入；此处发布 101 ms 健康样本 */
  host_note_complete(2055U, 2047U, 2051U, 101U);
  host_set_tick(100U); /* 复检若误用旧 now=100 且无符号差分会误 STALE */
}

static void host_hook_pend_stop(void)
{
  g_app_dbg_stop = 1U;
}

/** RefreshExpiry 已锁定旧代后、写锁存前：发布 151 ms 健康新样本 */
static void host_hook_refresh_publish_151(void)
{
  host_note_complete(2055U, 2047U, 2051U, 151U);
}

/** 模拟逐字节到达：每字节先尝试压入 1 槽硬件，再 Poll（交错短 TX） */
static void feed_str_limited(const char *s)
{
  while (*s)
  {
    (void)Board_UartRx_HostPushHw((uint8_t)(*s));
    App_OpenloopDrag_Poll();
    s++;
  }
}

static void pump(unsigned n)
{
  unsigned i;
  for (i = 0; i < n; i++)
  {
    App_OpenloopDrag_Poll();
  }
}

static void start_via_uart(void)
{
  feed_str_limited("1");
  pump(20);
}

static void start_via_dbg(void)
{
  g_app_dbg_start = 1U;
  pump(20);
}

static void test_parse_and_fixed_print(void)
{
  float hz = 0.f;
  expect(App_OpenloopDrag_ParseFreqLine("F2.5", &hz) && fabsf(hz - 2.5f) < 1e-4f, "P F2.5");
  expect(App_OpenloopDrag_ParseFreqLine("F2.5\r", &hz) && fabsf(hz - 2.5f) < 1e-4f, "P F2.5 CR in str");
  expect(App_OpenloopDrag_ParseFreqLine("f=12.5", &hz) && fabsf(hz - 12.5f) < 1e-4f, "P f=12.5");
  expect(App_OpenloopDrag_ParseFreqLine("Fabc", &hz) == 0U, "P bad");

  host_set_tick(1U);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2050U, 2040U, 2030U);
  Board_Console_HostResetWire();
  Board_Console_HostSetTxBudget(0xFFFF);
  feed_str_limited("?");
  pump(40);
  expect(strstr(Board_Console_HostWire(), "fCmd=") != 0, "Q has fCmd=");
  expect(strstr(Board_Console_HostWire(), "fCmd=5.000Hz") != 0 ||
         strstr(Board_Console_HostWire(), "fCmd=5.000Hz(elec)") != 0,
         "Q fCmd numeric not empty");
  expect(strstr(Board_Console_HostWire(), "%.") == 0, "Q no raw %%f");
  expect(strstr(Board_Console_HostWire(), "APP: I_OBS id=") != 0, "Q has I_OBS");
  expect(strstr(Board_Console_HostWire(), "raw=2050/2040/2030") != 0, "Q same raw");
  expect(strstr(Board_Console_HostWire(), "scale_uA=8000") != 0, "Q scale");
  expect(strstr(Board_Console_HostWire(), "sameTrig=0") != 0, "Q sameTrig unproven");
  expect(strstr(Board_Console_HostWire(), "off_mCnt=2048000/2048000/2048000") != 0,
         "Q offsets");
}

static void test_f25_crlf_variants(void)
{
  host_set_tick(10U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  Board_UartRx_HostSetCap(1);
  Board_Console_HostSetTxBudget(8); /* 每 Poll 少送，迫使交错 */

  Board_Console_HostResetWire();
  feed_str_limited("F2.5\r");
  pump(20);
  expect(fabsf(App_OpenloopDrag_GetFreqTargetHz() - 2.5f) < 1e-4f, "F2.5\\r ok");

  feed_str_limited("F3.0\n");
  pump(20);
  expect(fabsf(App_OpenloopDrag_GetFreqTargetHz() - 3.0f) < 1e-4f, "F3.0\\n ok");

  feed_str_limited("F4.0\r\n");
  pump(20);
  expect(fabsf(App_OpenloopDrag_GetFreqTargetHz() - 4.0f) < 1e-4f, "F4.0 CRLF ok");
}

static void test_run_stop_under_tx(void)
{
  host_set_tick(20U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  host_reset_counters();
  Board_UartRx_HostSetCap(1);
  Board_Console_HostSetTxBudget(4);

  feed_str_limited("1");
  pump(30);
  expect(Board_Pwm_IsOutputEnabled() == 1U, "R started");
  expect(s_enable_count == 1U, "R enable once");

  feed_str_limited("0");
  pump(10);
  expect(Board_Pwm_IsOutputEnabled() == 0U, "R 0 stops under limited TX");
  expect(App_OpenloopDrag_GetStopReason() == (uint8_t)APP_STOP_CMD, "R CMD");
}

static void test_f101_stop_no_restart(void)
{
  host_set_tick(30U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  Board_UartRx_HostSetCap(1);
  Board_Console_HostSetTxBudget(8);

  feed_str_limited("1");
  pump(20);
  feed_str_limited("F101\r");
  pump(40);
  expect(Board_Pwm_IsOutputEnabled() == 0U, "F101 stopped");
  expect(g_app_stage == (uint8_t)APP_STAGE_STOPPED, "F101 no restart on 1");

  host_arm_healthy_default();
  feed_str_limited("1");
  pump(20);
  expect(Board_Pwm_IsOutputEnabled() == 1U, "after EOL start ok");
}

static void test_overflow_and_long(void)
{
  host_set_tick(40U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  Board_UartRx_HostSetCap(1);
  Board_Console_HostSetTxBudget(0); /* 完全不抽 TX，制造“来不及 PollHw”场景 */

  /* 连续压入超过 1 槽 → ORE */
  (void)Board_UartRx_HostPushHw('F');
  expect(Board_UartRx_HostPushHw('9') == 0U, "O HW drop on full");
  Board_Console_HostSetTxBudget(16);
  pump(5);
  expect(strstr(Board_Console_HostWire(), "overflow") != 0 ||
         Board_UartRx_TakeOverflow() == 0U, "O overflow handled");

  /* 超长行含 1 */
  host_set_tick(41U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  host_reset_counters();
  Board_Console_HostSetTxBudget(16);
  {
    char longf[48];
    unsigned i;
    longf[0] = 'F';
    for (i = 1; i < 40; i++) longf[i] = (i == 20) ? '1' : '9';
    longf[40] = '1';
    longf[41] = '\r';
    longf[42] = 0;
    feed_str_limited(longf);
  }
  pump(10);
  expect(Board_Pwm_IsOutputEnabled() == 0U, "L no start from long");
  expect(s_enable_count == 0U, "L no enable from long");
}

static void test_stop_reason_keep(void)
{
  host_set_tick(50U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  Board_Console_HostSetTxBudget(32);
  feed_str_limited("1");
  pump(10);
  Board_Pwm_DisableOutput();
  g_app_stage = (uint8_t)APP_STAGE_STOPPED;
  g_app_stop_reason = (uint8_t)APP_STOP_TIMEOUT;
  feed_str_limited("0");
  pump(10);
  expect(App_OpenloopDrag_GetStopReason() == (uint8_t)APP_STOP_TIMEOUT, "K reason kept");
}

static void test_incomplete_f_then_0(void)
{
  host_set_tick(60U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  Board_Console_HostSetTxBudget(8);
  feed_str_limited("1");
  pump(15);
  feed_str_limited("F12"); /* 无 EOL */
  pump(5);
  expect(Board_Pwm_IsOutputEnabled() == 1U, "I still running");
  feed_str_limited("0");
  pump(5);
  expect(Board_Pwm_IsOutputEnabled() == 0U, "I 0 without EOL");
}

/** TryCopy 暂失败时 '?' 延后抓取，不自旋；随后完整输出 */
static void test_query_copy_retry(void)
{
  host_set_tick(70U);
  App_OpenloopDrag_Init();
  host_note_complete(2100U, 2101U, 2102U, s_tick);
  Board_Current_HostHoldWrite(); /* seq 奇数：TryCopy 失败 */
  Board_UartRx_HostSetCap(1);
  Board_Console_HostResetWire();
  Board_Console_HostSetTxBudget(0xFFFF);
  feed_str_limited("?");
  pump(3);
  expect(strstr(Board_Console_HostWire(), "I_OBS") == 0, "QR no print while copy fail");
  Board_Current_HostReleaseWrite();
  Board_Current_HostPublish(1U);
  pump(20);
  expect(strstr(Board_Console_HostWire(), "APP: I_OBS id=") != 0, "QR print after copy ok");
  expect(strstr(Board_Console_HostWire(), "raw=2100/2101/2102") != 0, "QR coherent raw");
}

/** TX 缓冲紧张时分片重试；STATUS / I_OBS / VBUS 同 id */
static void test_query_tx_retry(void)
{
  host_set_tick(80U);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(1999U, 2000U, 2001U);
  Board_Vbus_HostArmResult(1U, 1U);
  App_OpenloopDrag_Poll();
  Board_UartRx_HostSetCap(1);
  Board_Console_HostResetWire();
  Board_Console_HostSetTxBudget(12); /* 每 Poll 少送，迫使 TryPrint 重试 */
  feed_str_limited("?");
  pump(400);
  expect(strstr(Board_Console_HostWire(), "APP: STATUS") != 0, "QT has STATUS");
  expect(strstr(Board_Console_HostWire(), "APP: I_OBS id=") != 0, "QT has I_OBS");
  expect(strstr(Board_Console_HostWire(), "APP: VBUS id=") != 0, "QT has VBUS");
  expect(strstr(Board_Console_HostWire(), "raw=1999/2000/2001") != 0, "QT STATUS same raw");
  expect(strstr(Board_Console_HostWire(), "sameTrig=0") != 0, "QT sameTrig");
  expect(strstr(Board_Console_HostWire(), "mV=9") != 0, "QT VBUS mV");
}

/** 查询输出进行中仍可 '0' 停机 */
static void test_query_stop_during_print(void)
{
  host_set_tick(90U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  Board_UartRx_HostSetCap(1);
  Board_Console_HostSetTxBudget(4);

  feed_str_limited("1");
  pump(30);
  expect(Board_Pwm_IsOutputEnabled() == 1U, "QS started");

  feed_str_limited("?");
  pump(2); /* 开始入队但远未刷完 */
  feed_str_limited("0");
  pump(20);
  expect(Board_Pwm_IsOutputEnabled() == 0U, "QS 0 during query");
  expect(App_OpenloopDrag_GetStopReason() == (uint8_t)APP_STOP_CMD, "QS CMD");
  pump(200);
  expect(strstr(Board_Console_HostWire(), "I_OBS") != 0, "QS query still completes");
}

/**
 * PR60 四行行为表（联编真实 board_current / oc_snapshot）：
 * 主循环判龄、提交点、粘性拒绝、历史与启动解耦。
 */
static void expect_reject_then_recover(const char *tag, int via_dbg)
{
  uint32_t en0 = s_enable_count;
  uint8_t stop_before = g_app_stop_reason;

  Board_Console_HostResetWire();
  if (via_dbg) start_via_dbg(); else start_via_uart();
  expect(s_enable_count == en0, tag);
  expect(Board_Pwm_IsOutputEnabled() == 0U, tag);
  expect(g_app_stage != (uint8_t)APP_STAGE_ALIGN, tag);
  expect(strstr(Board_Console_HostWire(), "APP: START rejected, sample=") != 0, tag);
  expect(g_app_stop_reason == stop_before, tag);

  host_arm_healthy_default();
  pump(30);
  expect(s_enable_count == en0, tag);

  Board_Console_HostResetWire();
  if (via_dbg) start_via_dbg(); else start_via_uart();
  expect(s_enable_count == en0 + 1U, tag);
  expect(Board_Pwm_IsOutputEnabled() == 1U, tag);
  expect(g_app_stage == (uint8_t)APP_STAGE_ALIGN, tag);

  feed_str_limited("0");
  pump(10);
  host_arm_healthy_default();
}

static void host_latch_oc_v(uint32_t *out_id)
{
  App_OcSnapPreMoe_t pre;
  App_OcSnapshot_t snap;
  pre.moe_sw = 1U;
  pre.moe_hw = 1U;
  expect(App_OcSnap_PublishFirst(&pre,
                                 1U, 2U, 3U, 1000U,
                                 (uint8_t)APP_STOP_OC_V, 1U, 1U,
                                 (uint8_t)APP_STAGE_RUN, 10U, s_tick,
                                 0.25f, 5.0f, 0.1f,
                                 APP_CFG_I_TRIP_A) == 1U,
         "OC_V publish");
  expect(App_OcSnap_TryRead(&snap) == 1U, "OC_V readable");
  expect(snap.stop_reason == (uint8_t)APP_STOP_OC_V, "OC_V reason");
  if (out_id != 0)
  {
    *out_id = snap.record_id;
  }
  g_app_stop_reason = (uint8_t)APP_STOP_OC_V;
  g_app_stage = (uint8_t)APP_STAGE_STOPPED;
}

static void expect_reject_keep_oc(const char *tag, int via_dbg, uint32_t snap_id)
{
  App_OcSnapshot_t snap;
  uint32_t en0 = s_enable_count;

  Board_Console_HostResetWire();
  if (via_dbg) start_via_dbg(); else start_via_uart();
  expect(s_enable_count == en0, tag);
  expect(Board_Pwm_IsOutputEnabled() == 0U, tag);
  expect(g_app_stop_reason == (uint8_t)APP_STOP_OC_V, tag);
  expect(App_OcSnap_TryRead(&snap) == 1U, tag);
  expect(snap.record_id == snap_id, tag);
  expect(snap.stop_reason == (uint8_t)APP_STOP_OC_V, tag);
  expect(snap.latched != 0U, tag);
  expect(strstr(Board_Console_HostWire(), "APP: START rejected, sample=") != 0, tag);
}

static void expect_start_keep_oc(const char *tag, int via_dbg, uint32_t snap_id)
{
  App_OcSnapshot_t snap;
  uint32_t en0 = s_enable_count;

  Board_Console_HostResetWire();
  if (via_dbg) start_via_dbg(); else start_via_uart();
  expect(s_enable_count == en0 + 1U, tag);
  expect(Board_Pwm_IsOutputEnabled() == 1U, tag);
  expect(g_app_stage == (uint8_t)APP_STAGE_ALIGN, tag);
  expect(g_app_stop_reason == (uint8_t)APP_STOP_NONE, tag);
  expect(App_OcSnap_TryRead(&snap) == 1U, tag);
  expect(snap.record_id == snap_id, tag);
  expect(snap.stop_reason == (uint8_t)APP_STOP_OC_V, tag);
  expect(snap.latched != 0U, tag);
}

/** TIM1 回调仍跑但 ADC 缺样：HostPublish(0) */
static void host_miss_until(uint32_t now_ms)
{
  host_set_tick(now_ms);
  host_miss_beat();
}

/** TIM1/ADC 回调全停：仅主循环 PollExpiry + 毫秒时钟 */
static void host_poll_until(uint32_t now_ms)
{
  host_set_tick(now_ms);
  pump(3);
}

static void expect_stale_both_entries(const char *tag)
{
  host_reset_counters();
  Board_Console_HostResetWire();
  start_via_uart();
  expect(s_enable_count == 0U && Board_Pwm_IsOutputEnabled() == 0U &&
         strstr(Board_Console_HostWire(), "sample=STALE") != 0,
         tag);
  host_reset_counters();
  Board_Console_HostResetWire();
  start_via_dbg();
  expect(s_enable_count == 0U && Board_Pwm_IsOutputEnabled() == 0U &&
         strstr(Board_Console_HostWire(), "sample=STALE") != 0,
         tag);
}

/** 判坏后同请求内恢复健康：粘性拒绝 */
static void host_hook_clip_observe_recover(void)
{
  host_hook_inject_clip();
  App_OpenloopDrag_TestObserveSample();
  host_arm_healthy_default();
}

static void test_start_sample_gate(void)
{
  uint8_t deny = 0U;
  uint32_t snap_id = 0U;
  App_OcSnapshot_t snap;
  App_OcSnapPreMoe_t pre;
  const uint32_t t0 = 1000U;

  Board_UartRx_HostSetCap(1);
  Board_Console_HostSetTxBudget(0xFFFF);
  App_Openloop_Hook_AfterFirstSampleGate = 0;
  App_Openloop_Hook_BeforeCommit = 0;
  s_hook_inject_mode = 0U;

  /* ---- 正常：50/51、窗内缺拍、跨毫秒、有/无历史 ---- */
  host_set_tick(t0);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2055U, 2047U, 2051U);
  expect(Board_Current_CheckStartSample(t0, APP_CFG_SAMPLE_START_MAX_AGE_MS, &deny) == 1U,
         "AGE 0 ok");
  expect(Board_Current_CheckStartSample(t0 + APP_CFG_SAMPLE_START_MAX_AGE_MS,
                                        APP_CFG_SAMPLE_START_MAX_AGE_MS, &deny) == 1U,
         "AGE 50 ok");
  expect(Board_Current_CheckStartSample(t0 + APP_CFG_SAMPLE_START_MAX_AGE_MS + 1U,
                                        APP_CFG_SAMPLE_START_MAX_AGE_MS, &deny) == 0U,
         "AGE 51 stale");
  expect(deny == (uint8_t)BOARD_CURRENT_START_DENY_STALE, "AGE deny STALE");

  host_set_tick(t0);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2055U, 2047U, 2051U);
  host_set_tick(t0 + APP_CFG_SAMPLE_START_MAX_AGE_MS);
  host_reset_counters();
  start_via_uart();
  expect(s_enable_count == 1U && g_app_stop_reason == (uint8_t)APP_STOP_NONE,
         "AGE50 uart en=1");
  feed_str_limited("0");
  pump(10);
  host_arm_healthy_default();
  host_set_tick(s_tick + APP_CFG_SAMPLE_START_MAX_AGE_MS);
  host_reset_counters();
  start_via_dbg();
  expect(s_enable_count == 1U, "AGE50 dbg en=1");
  feed_str_limited("0");
  pump(10);

  host_set_tick(4000U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  host_miss_beat();
  host_reset_counters();
  start_via_uart();
  expect(s_enable_count == 1U, "MISS-beat uart en=1");
  feed_str_limited("0");
  pump(10);
  host_arm_healthy_default();
  host_miss_beat();
  host_reset_counters();
  start_via_dbg();
  expect(s_enable_count == 1U, "MISS-beat dbg en=1");
  feed_str_limited("0");
  pump(10);

  host_set_tick(100U);
  App_OpenloopDrag_Init();
  host_note_complete(2050U, 2048U, 2046U, 50U);
  App_Openloop_Hook_AfterFirstSampleGate = host_hook_cross_ms_publish;
  host_reset_counters();
  start_via_uart();
  expect(s_enable_count == 1U && g_app_stage == (uint8_t)APP_STAGE_ALIGN,
         "XMS uart allow");
  feed_str_limited("0");
  pump(10);
  host_set_tick(100U);
  host_note_complete(2050U, 2048U, 2046U, 50U);
  App_Openloop_Hook_AfterFirstSampleGate = host_hook_cross_ms_publish;
  host_reset_counters();
  start_via_dbg();
  expect(s_enable_count == 1U && g_app_stage == (uint8_t)APP_STAGE_ALIGN,
         "XMS dbg allow");
  feed_str_limited("0");
  pump(10);
  App_Openloop_Hook_AfterFirstSampleGate = 0;

  /* 无历史正常启动 */
  host_set_tick(1500U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  host_reset_counters();
  start_via_uart();
  expect(s_enable_count == 1U && g_app_stop_reason == (uint8_t)APP_STOP_NONE,
         "NORM no-OC uart");
  feed_str_limited("0");
  pump(10);

  /* 有历史：成功启动保留 OC_V，stop=NONE / ocSnap 仍可读 */
  host_set_tick(1600U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  host_latch_oc_v(&snap_id);
  host_arm_healthy_default();
  host_reset_counters();
  expect_start_keep_oc("HIST start uart", 0, snap_id);
  feed_str_limited("0");
  pump(10);
  host_arm_healthy_default();
  g_app_stop_reason = (uint8_t)APP_STOP_OC_V;
  g_app_stage = (uint8_t)APP_STAGE_STOPPED;
  host_reset_counters();
  expect_start_keep_oc("HIST start dbg", 1, snap_id);
  feed_str_limited("0");
  pump(10);

  /* ---- 失效：缺样回调仍在 / 回调全停 → 2^31 与 2^32+10 ---- */
  host_set_tick(t0);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2055U, 2047U, 2051U);
  g_app_stop_reason = (uint8_t)APP_STOP_TIMEOUT;
  host_miss_until(t0 + 0x80000000u);
  expect_stale_both_entries("MISS 2^31 STALE");

  host_set_tick(t0);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2055U, 2047U, 2051U);
  g_app_stop_reason = (uint8_t)APP_STOP_TIMEOUT;
  host_miss_until(t0 + 0x80000000u);
  host_miss_until(t0 + 10U);
  expect_stale_both_entries("MISS 2^32+10 STALE");

  host_set_tick(t0);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2055U, 2047U, 2051U);
  g_app_stop_reason = (uint8_t)APP_STOP_TIMEOUT;
  host_poll_until(t0 + 0x80000000u); /* 回调全停，仅 Poll */
  expect_stale_both_entries("POLL 2^31 STALE");

  host_set_tick(t0);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2055U, 2047U, 2051U);
  g_app_stop_reason = (uint8_t)APP_STOP_TIMEOUT;
  host_poll_until(t0 + 0x80000000u);
  host_poll_until(t0 + 10U);
  expect_stale_both_entries("POLL 2^32+10 STALE");

  /* 预锁 OC：首检后注入削顶/超龄，拒启且历史保留（启动不再清 OC） */
  host_set_tick(2000U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  host_latch_oc_v(&snap_id);
  host_arm_healthy_default();
  s_hook_inject_mode = 1U;
  App_Openloop_Hook_AfterFirstSampleGate = host_hook_dispatch;
  host_reset_counters();
  expect_reject_keep_oc("OC+CLIP uart", 0, snap_id);
  expect_reject_keep_oc("OC+CLIP dbg", 1, snap_id);

  host_arm_healthy_default();
  host_set_tick(s_tick);
  s_hook_inject_mode = 2U;
  App_Openloop_Hook_AfterFirstSampleGate = host_hook_dispatch;
  host_reset_counters();
  expect_reject_keep_oc("OC+STALE uart", 0, snap_id);
  host_set_tick(2100U);
  host_arm_healthy_default();
  g_app_stop_reason = (uint8_t)APP_STOP_OC_V;
  g_app_stage = (uint8_t)APP_STAGE_STOPPED;
  s_hook_inject_mode = 2U;
  host_reset_counters();
  expect_reject_keep_oc("OC+STALE dbg", 1, snap_id);
  App_Openloop_Hook_AfterFirstSampleGate = 0;
  s_hook_inject_mode = 0U;

  /* ---- 规则 3：本请求判坏后恢复，仍不得使能 ---- */
  host_set_tick(3000U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  App_Openloop_Hook_BeforeCommit = host_hook_clip_observe_recover;
  host_reset_counters();
  Board_Console_HostResetWire();
  start_via_uart();
  expect(s_enable_count == 0U && strstr(Board_Console_HostWire(), "sample=CLIP") != 0,
         "STICKY uart en=0");
  host_reset_counters();
  Board_Console_HostResetWire();
  start_via_dbg();
  expect(s_enable_count == 0U && strstr(Board_Console_HostWire(), "sample=CLIP") != 0,
         "STICKY dbg en=0");
  App_Openloop_Hook_BeforeCommit = 0;
  host_arm_healthy_default();
  host_reset_counters();
  start_via_uart();
  expect(s_enable_count == 1U, "STICKY new cmd en=1");
  feed_str_limited("0");
  pump(10);

  /* 拒绝后仅 Poll 不自启（有/无旧快照） */
  host_set_tick(5000U);
  App_OpenloopDrag_Init();
  host_note_complete(0U, 0U, 0U, s_tick);
  g_app_stop_reason = (uint8_t)APP_STOP_CMD;
  host_reset_counters();
  expect_reject_then_recover("ZERO recover uart", 0);
  host_note_complete(0U, 0U, 0U, s_tick);
  host_reset_counters();
  expect_reject_then_recover("ZERO recover dbg", 1);

  host_set_tick(5100U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  host_latch_oc_v(&snap_id);
  host_note_complete(0U, 0U, 0U, s_tick);
  host_reset_counters();
  expect_reject_then_recover("OC+ZERO recover uart", 0);

  /* ---- 规则 4：健康重启不发起清除；新 OC_W 替换 ---- */
  host_set_tick(6000U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  host_latch_oc_v(&snap_id);
  host_arm_healthy_default();
  host_reset_counters();
  start_via_uart();
  expect(s_enable_count == 1U, "R4 start en=1");
  expect(App_OcSnap_TryRead(&snap) == 1U && snap.record_id == snap_id, "R4 keep OC_V");
  expect(App_OcSnap_IsClearPending() == 0U, "R4 no clear pending");
  /* 新运行首个 OC_W */
  pre.moe_sw = 1U;
  pre.moe_hw = 1U;
  expect(App_OcSnap_PublishFirst(&pre,
                                 4U, 5U, 6U, 1000U,
                                 (uint8_t)APP_STOP_OC_W, 2U, 1U,
                                 (uint8_t)APP_STAGE_ALIGN, 1U, s_tick,
                                 0.2f, 5.0f, 0.2f,
                                 APP_CFG_I_TRIP_A) == 1U,
         "R4 OC_W publish");
  expect(App_OcSnap_TryRead(&snap) == 1U &&
         snap.record_id != snap_id &&
         snap.stop_reason == (uint8_t)APP_STOP_OC_W,
         "R4 new id OC_W");
  feed_str_limited("0");
  pump(10);

  /* ---- 规则 2：BeforeCommit 挂起停止 → en=0，须新命令 ---- */
  host_set_tick(7000U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  App_Openloop_Hook_BeforeCommit = host_hook_pend_stop;
  host_reset_counters();
  Board_Console_HostResetWire();
  start_via_uart();
  expect(s_enable_count == 0U && Board_Pwm_IsOutputEnabled() == 0U, "STOPPRI uart en=0");
  expect(g_app_stage == (uint8_t)APP_STAGE_STOPPED, "STOPPRI uart STOPPED");
  expect(g_app_stop_reason == (uint8_t)APP_STOP_CMD, "STOPPRI uart CMD");
  expect(strstr(Board_Console_HostWire(), "stop pending") != 0, "STOPPRI uart msg");
  host_reset_counters();
  Board_Console_HostResetWire();
  start_via_dbg();
  expect(s_enable_count == 0U && Board_Pwm_IsOutputEnabled() == 0U, "STOPPRI dbg en=0");
  App_Openloop_Hook_BeforeCommit = 0;
  host_arm_healthy_default();
  host_reset_counters();
  start_via_uart();
  expect(s_enable_count == 1U, "STOPPRI new cmd en=1");
  feed_str_limited("0");
  pump(10);

  /* ---- 规则 1：RefreshExpiry 判定中 ISR 换代 → 新样本可启动 ---- */
  host_set_tick(100U);
  App_OpenloopDrag_Init();
  host_note_complete(2055U, 2047U, 2051U, 100U);
  Board_Current_Hook_DuringRefreshExpiry = host_hook_refresh_publish_151;
  host_set_tick(160U); /* 相对 100 ms 已超龄；钩子发布 151 */
  Board_Current_PollExpiry(160U);
  Board_Current_Hook_DuringRefreshExpiry = 0;
  expect(Board_Current_CheckStartSample(160U, APP_CFG_SAMPLE_START_MAX_AGE_MS, &deny) == 1U,
         "GEN race allow");
  host_reset_counters();
  start_via_uart();
  expect(s_enable_count == 1U, "GEN race uart en=1");
  feed_str_limited("0");
  pump(10);
  host_set_tick(100U);
  host_note_complete(2055U, 2047U, 2051U, 100U);
  Board_Current_Hook_DuringRefreshExpiry = host_hook_refresh_publish_151;
  host_set_tick(160U);
  Board_Current_PollExpiry(160U);
  Board_Current_Hook_DuringRefreshExpiry = 0;
  host_reset_counters();
  start_via_dbg();
  expect(s_enable_count == 1U, "GEN race dbg en=1");
  feed_str_limited("0");
  pump(10);
  /* 持续停采仍拒启 */
  host_set_tick(100U);
  App_OpenloopDrag_Init();
  host_note_complete(2055U, 2047U, 2051U, 100U);
  host_poll_until(100U + APP_CFG_SAMPLE_START_MAX_AGE_MS + 1U);
  expect_stale_both_entries("GEN miss still STALE");
}

/** 一拍：齐套新样本 + PWM ISR（供 VW 状态机） */
static void vw_beat(uint16_t ru, uint16_t rv, uint16_t rw)
{
  host_note_complete(ru, rv, rw, s_tick);
  App_OpenloopDrag_TestRunPwmIsr();
  host_set_tick(s_tick + 1U);
}

/** 同毫秒多拍：模拟满速率 PWM，避免 1ms/拍 扭曲通电墙钟 */
static void vw_beat_same_ms(uint16_t ru, uint16_t rv, uint16_t rw)
{
  host_note_complete(ru, rv, rw, s_tick);
  App_OpenloopDrag_TestRunPwmIsr();
}

static void vw_beat_zero(void)
{
  vw_beat(2048U, 2048U, 2048U);
}

static void vw_beat_excite(void)
{
  /* 非零但远低于过流：便于锁存与回零区分 */
  vw_beat(2100U, 2200U, 1900U);
}

static void vw_run_to_idle_ready(void)
{
  host_set_tick(9000U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  Board_UartRx_HostSetCap(1);
  Board_Console_HostSetTxBudget(0xFFFF);
  Board_Console_HostResetWire();
  App_VwProbe_HostSetSegMaxBeats(8U);
  host_reset_counters();
}

static void test_vw_happy_path_and_query(void)
{
  const App_VwSegRec_t *s0;
  const App_VwSegRec_t *s1;
  uint32_t trial;
  uint32_t ccr_v_pos = 0U;
  uint32_t ccr_w_pos = 0U;
  uint32_t ccr_v_neg = 0U;
  uint32_t ccr_w_neg = 0U;
  unsigned i;
  const char *w1;
  const char *w2;

  printf("\n-- VWTEST happy path --\n");
  vw_run_to_idle_ready();

  /* 精确触发：VWTEST\\r（拒绝近似串） */
  feed_str_limited("VW\r");
  pump(5);
  expect(App_VwProbe_IsActive() == 0U, "VW exact reject short");
  feed_str_limited("VWTESTX\r");
  pump(5);
  expect(App_VwProbe_IsActive() == 0U, "VW exact reject trailing");

  feed_str_limited("VWTEST\r");
  pump(5);
  expect(App_VwProbe_IsActive() == 1U, "VW armed");
  expect(g_app_stage == (uint8_t)APP_STAGE_VW, "VW stage");

  /* +π/2：ARM + RUN 至段长上限 */
  vw_beat_excite(); /* ARM→RUN */
  expect(s_enable_count == 1U, "VW pos enable once");
  expect(Board_Pwm_GetMoeHw() == 1U, "VW pos MOE on");
  for (i = 0; i < 10U; i++)
  {
    if (Board_Pwm_GetMoeHw() == 0U)
    {
      break;
    }
    if ((s_ccr_v != s_arr_host / 2U) || (s_ccr_w != s_arr_host / 2U))
    {
      ccr_v_pos = s_ccr_v;
      ccr_w_pos = s_ccr_w;
    }
    vw_beat_excite();
  }
  expect(Board_Pwm_GetMoeHw() == 0U, "VW pos cleared by max beats");
  expect(s_clear_moe_count >= 1U, "VW pos ClearMoe");

  /* 回零：连续齐套落零带；反向置 MOE 当拍仍须复核零流 */
  for (i = 0; i < 12U; i++)
  {
    vw_beat_zero();
    if (s_enable_count >= 2U)
    {
      break;
    }
  }
  expect(s_enable_count == 2U, "VW neg enable after zero");
  expect(Board_Pwm_GetMoeHw() == 1U, "VW neg MOE on");

  for (i = 0; i < 12U; i++)
  {
    if ((s_ccr_v != s_arr_host / 2U) || (s_ccr_w != s_arr_host / 2U))
    {
      ccr_v_neg = s_ccr_v;
      ccr_w_neg = s_ccr_w;
    }
    if ((App_VwProbe_IsActive() == 0U) && (App_VwProbe_HasResult() != 0U))
    {
      break;
    }
    vw_beat_excite();
  }
  expect(App_VwProbe_IsActive() == 0U, "VW done inactive");
  expect(App_VwProbe_HasResult() == 1U, "VW has result");
  expect(Board_Pwm_GetMoeHw() == 0U, "VW final MOE off");
  expect(s_enable_count == 2U, "VW only two enables");

  s0 = App_VwProbe_GetSeg(0U);
  s1 = App_VwProbe_GetSeg(1U);
  expect(s0 != 0 && s1 != 0, "VW segs present");
  expect(s0->direction == 1 && s1->direction == -1, "VW dirs +1/-1");
  expect(s0->end_reason == (uint8_t)APP_VW_END_MAX_BEATS, "VW seg0 MAX");
  expect(s1->end_reason == (uint8_t)APP_VW_END_MAX_BEATS, "VW seg1 MAX");
  expect(s0->n_samples > 0U && s1->n_samples > 0U, "VW latched samples");
  /* 分布锁存：样本拍跨平台而非挤在 settle 后连续前几拍 */
  expect(s0->n_samples >= 2U, "VW dist n>=2");
  expect(s0->samples[s0->n_samples - 1U].sample_beat >
             s0->samples[0].sample_beat + 1U,
         "VW dist span plateau");
  expect(ccr_v_pos != ccr_v_neg, "VW CCR V opposite dirs");
  expect(ccr_w_pos != ccr_w_neg, "VW CCR W opposite dirs");
  /* +π/2：V 高 W 低；−π/2：V 低 W 高 */
  expect(ccr_v_pos > ccr_w_pos, "VW +pi/2 V>W");
  expect(ccr_v_neg < ccr_w_neg, "VW -pi/2 V<W");

  trial = App_VwProbe_GetTrialId();
  Board_Console_HostResetWire();
  feed_str_limited("?");
  pump(80);
  w1 = Board_Console_HostWire();
  expect(strstr(w1, "APP: STATUS") != 0, "VW ? STATUS");
  expect(strstr(w1, "APP: I_OBS") != 0, "VW ? I_OBS");
  expect(strstr(w1, "APP: VW_SEG") != 0, "VW ? SEG");
  expect(strstr(w1, "APP: VW_SAMP") != 0, "VW ? SAMP");
  expect(strstr(w1, "maxBeats=400") != 0, "VW maxBeats host-case 400");
  expect(strstr(w1, "maxMs=20") != 0, "VW maxMs 20 @20kHz");
  expect(strstr(w1, "basis=20000Hz") != 0, "VW basis PWM");

  Board_Console_HostResetWire();
  feed_str_limited("?");
  pump(80);
  w2 = Board_Console_HostWire();
  expect(App_VwProbe_GetTrialId() == trial, "VW repeat ? same trial");
  expect(strstr(w2, "APP: VW_SEG") != 0, "VW repeat SEG");
  {
    char key[48];
    (void)snprintf(key, sizeof(key), "trial=%lu", (unsigned long)trial);
    expect(strstr(w2, key) != 0, "VW repeat trial id");
  }

  /* 回归普通 1/0/? */
  host_arm_healthy_default();
  host_reset_counters();
  feed_str_limited("1");
  pump(20);
  expect(s_enable_count == 1U, "VW regress start");
  feed_str_limited("0");
  pump(10);
  expect(Board_Pwm_IsOutputEnabled() == 0U, "VW regress stop");
  Board_Console_HostResetWire();
  feed_str_limited("?");
  pump(40);
  expect(strstr(Board_Console_HostWire(), "APP: STATUS") != 0, "VW regress ?");
}

static void test_vw_no_zero_no_reverse(void)
{
  unsigned i;
  printf("\n-- VWTEST no zero / no reverse --\n");
  vw_run_to_idle_ready();
  feed_str_limited("VWTEST\r");
  pump(5);
  vw_beat_excite();
  for (i = 0; i < 12U; i++)
  {
    if (Board_Pwm_GetMoeHw() == 0U)
    {
      break;
    }
    vw_beat_excite();
  }
  expect(s_enable_count == 1U, "VW nz enable=1 after pos");
  /* 持续非零且缺新齐套：不得进反向 */
  for (i = 0; i < 30U; i++)
  {
    host_miss_beat();
    App_OpenloopDrag_TestRunPwmIsr();
    host_set_tick(s_tick + 5U);
  }
  expect(s_enable_count == 1U, "VW nz no reverse on miss");
  expect(App_VwProbe_IsActive() == 0U, "VW nz ended");
  expect(App_VwProbe_GetSeg(1U)->end_reason == (uint8_t)APP_VW_END_ZERO_TIMEOUT ||
             App_VwProbe_GetSeg(1U)->end_reason == (uint8_t)APP_VW_END_SAMPLE_STALE,
         "VW nz abort reason");
}

static void test_vw_abort_no_reenable(void)
{
  unsigned i;
  uint32_t en_at_stop;
  printf("\n-- VWTEST abort mid / no re-enable --\n");
  vw_run_to_idle_ready();
  feed_str_limited("VWTEST\r");
  pump(5);
  vw_beat_excite();
  expect(s_enable_count == 1U, "VW ab enabled");
  vw_beat_excite();
  vw_beat_excite();
  en_at_stop = s_enable_count;
  feed_str_limited("0");
  pump(5);
  App_OpenloopDrag_TestRunPwmIsr();
  expect(Board_Pwm_GetMoeHw() == 0U, "VW ab MOE cleared");
  expect(App_VwProbe_IsActive() == 0U, "VW ab inactive");
  for (i = 0; i < 20U; i++)
  {
    vw_beat_zero();
  }
  expect(s_enable_count == en_at_stop, "VW ab no re-enable");
  expect(App_VwProbe_HasResult() == 1U, "VW ab result kept");
  Board_Console_HostResetWire();
  feed_str_limited("?");
  pump(60);
  expect(strstr(Board_Console_HostWire(), "APP: VW_SEG") != 0, "VW ab ? readable");
}

static void test_vw_cutoff_boundary_note(void)
{
  /* 主机用例边界：400 拍 @20 kHz = 20 ms（配置常量，非实测板值） */
  uint32_t max_ms =
      (APP_CFG_VW_SEG_MAX_BEATS * 1000U) / APP_CFG_PWM_HZ;
  expect(APP_CFG_VW_SEG_MAX_BEATS == 400U, "VW cfg maxBeats=400");
  expect(APP_CFG_PWM_HZ == 20000U, "VW cfg PWM=20kHz");
  expect(max_ms == 20U, "VW cfg 400beats=20ms");
  expect(App_VwProbe_HostGetSegMaxBeats() == APP_CFG_VW_SEG_NORMAL_BEATS ||
             App_VwProbe_HostGetSegMaxBeats() == 8U ||
             App_VwProbe_HostGetSegMaxBeats() == 400U,
         "VW host normal beats API");
}

/** 独立收口：停回调时 Poll 清 MOE；正段无通流；反向回零复核；OC id */
static void test_vw_closeout_directed(void)
{
  unsigned i;
  uint32_t en0;
  uint32_t old_id;
  App_OcSnapPreMoe_t pre;
  App_OcSnapshot_t snap;

  printf("\n-- VWTEST closeout directed --\n");

  /* 1) 停止已处理、无 PWM ISR：Poll 清 MOE，恢复不续跑 */
  vw_run_to_idle_ready();
  feed_str_limited("VWTEST\r");
  pump(5);
  vw_beat_excite();
  expect(Board_Pwm_GetMoeHw() == 1U, "VW cd MOE on");
  en0 = s_enable_count;
  feed_str_limited("0");
  pump(8); /* 仅主循环，不跑 PWM ISR */
  expect(Board_Pwm_GetMoeHw() == 0U, "VW cd Poll stop ClearMoe");
  expect(App_VwProbe_IsActive() == 0U, "VW cd stop consumed");
  for (i = 0; i < 16U; i++)
  {
    vw_beat_zero();
  }
  expect(s_enable_count == en0, "VW cd no resume enable");

  /* 2) 回调停顿：独立硬截止到点后 HostOnTick/TIM6 以 STALL_TO 清 MOE */
  vw_run_to_idle_ready();
  App_VwProbe_HostSetSegMaxBeats(8U);
  feed_str_limited("VWTEST\r");
  pump(5);
  vw_beat_excite();
  expect(Board_Pwm_GetMoeHw() == 1U, "VW cd deadline MOE on");
  en0 = s_enable_count;
  host_set_tick(s_tick + APP_CFG_VW_HARD_CUTOFF_MS);
  pump(8);
  expect(Board_Pwm_GetMoeHw() == 0U, "VW cd Poll deadline ClearMoe");
  expect(App_VwProbe_IsActive() == 0U, "VW cd deadline consumed");
  expect(App_VwProbe_GetSeg(0U)->end_reason == (uint8_t)APP_VW_END_STALL_TIMEOUT,
         "VW cd stall reason");
  for (i = 0; i < 10U; i++)
  {
    App_OpenloopDrag_TestRunPwmIsr();
  }
  expect(s_enable_count == en0, "VW cd deadline no resume");

  /* 3) 正段无有效通流 → 终止，不进反向 */
  vw_run_to_idle_ready();
  feed_str_limited("VWTEST\r");
  pump(5);
  vw_beat_zero(); /* ARM */
  for (i = 0; i < 12U; i++)
  {
    if (App_VwProbe_IsActive() == 0U)
    {
      break;
    }
    vw_beat_zero(); /* 通电但无通流 */
  }
  expect(App_VwProbe_IsActive() == 0U, "VW cd noflow ended");
  expect(s_enable_count == 1U, "VW cd noflow no reverse");
  expect(App_VwProbe_GetSeg(0U)->end_reason == (uint8_t)APP_VW_END_NO_FLOW,
         "VW cd noflow reason");

  /* 4) 反向置 MOE 当拍非零 → ZERO_RECHECK，不再使能 */
  vw_run_to_idle_ready();
  feed_str_limited("VWTEST\r");
  pump(5);
  vw_beat_excite();
  for (i = 0; i < 12U; i++)
  {
    if (Board_Pwm_GetMoeHw() == 0U)
    {
      break;
    }
    vw_beat_excite();
  }
  expect(s_enable_count == 1U, "VW cd recheck still pos-only");
  /* 恰 3 个齐套零流 → ARM_NEG；下一拍非零复核失败 */
  vw_beat_zero();
  vw_beat_zero();
  vw_beat_zero();
  en0 = s_enable_count;
  expect(en0 == 1U, "VW cd recheck not yet neg");
  vw_beat_excite();
  expect(s_enable_count == en0, "VW cd recheck no enable");
  expect(App_VwProbe_IsActive() == 0U, "VW cd recheck ended");
  expect(App_VwProbe_GetSeg(1U)->end_reason == (uint8_t)APP_VW_END_ZERO_RECHECK,
         "VW cd recheck reason");

  /* 5) 新试次提交后首个真实 OC 更新历史快照 id */
  vw_run_to_idle_ready();
  memset(&pre, 0, sizeof(pre));
  pre.moe_sw = 1U;
  pre.moe_hw = 1U;
  expect(App_OcSnap_PublishFirst(&pre,
                                 1U, 2U, 3U, 1000U,
                                 (uint8_t)APP_STOP_OC_V, 1U, 1U,
                                 (uint8_t)APP_STAGE_RUN, 0U, s_tick,
                                 0.1f, 0.0f, 0.0f, APP_CFG_I_TRIP_A) == 1U,
         "VW cd seed OC");
  expect(App_OcSnap_TryRead(&snap) == 1U, "VW cd seed readable");
  old_id = snap.record_id;
  feed_str_limited("VWTEST\r");
  pump(5);
  vw_beat_excite();
  /* 过流幅值：远超 trip */
  host_note_complete(4000U, 4000U, 4000U, s_tick);
  App_OpenloopDrag_TestRunPwmIsr();
  expect(App_OcSnap_TryRead(&snap) == 1U, "VW cd OC after");
  expect(snap.record_id > old_id, "VW cd OC new id");
  expect(App_VwProbe_IsActive() == 0U, "VW cd OC stopped VW");
}

/** 本轮使能许可回放：错行、毫秒起点、U 噪声拒反向、过期共识 */
static void test_vw_permit_playback(void)
{
  unsigned i;
  unsigned t;
  const uint32_t starts[] = {0U, 1U, 7U, 13U, 50U};
  uint32_t en0;

  printf("\n-- VWTEST permit playback --\n");

  /* 错行整行消费，en=0（含行内嵌 1） */
  vw_run_to_idle_ready();
  en0 = s_enable_count;
  feed_str_limited("VW\r");
  pump(5);
  feed_str_limited("VWTESTX\r");
  pump(5);
  feed_str_limited("VWBAD1\r");
  pump(5);
  feed_str_limited("vwtest\r");
  pump(5);
  expect(s_enable_count == en0, "VW pb wrong-line en=0");
  expect(App_VwProbe_IsActive() == 0U, "VW pb wrong-line inactive");
  expect(Board_Pwm_GetMoeHw() == 0U, "VW pb wrong-line MOE=0");

  /* 健康试次：不同毫秒起点均可完成双向；同 ms 多拍 + Poll 不得误杀 */
  for (t = 0U; t < (unsigned)(sizeof(starts) / sizeof(starts[0])); t++)
  {
    char tag[48];
    vw_run_to_idle_ready();
    host_set_tick(starts[t]);
    host_arm_healthy_default();
    App_VwProbe_HostSetSegMaxBeats(8U);
    host_reset_counters();
    feed_str_limited("VWTEST\r");
    pump(5);
    vw_beat_same_ms(2100U, 2200U, 1900U);
    for (i = 0; i < 12U; i++)
    {
      if (Board_Pwm_GetMoeHw() == 0U)
      {
        break;
      }
      vw_beat_same_ms(2100U, 2200U, 1900U);
      App_OpenloopDrag_Poll();
    }
    for (i = 0; i < 12U; i++)
    {
      vw_beat_same_ms(2048U, 2048U, 2048U);
      App_OpenloopDrag_Poll();
      if (s_enable_count >= 2U)
      {
        break;
      }
    }
    for (i = 0; i < 12U; i++)
    {
      if ((App_VwProbe_IsActive() == 0U) && (App_VwProbe_HasResult() != 0U))
      {
        break;
      }
      vw_beat_same_ms(2100U, 2200U, 1900U);
      App_OpenloopDrag_Poll();
    }
    (void)snprintf(tag, sizeof(tag), "VW pb bi@%lu en=2", (unsigned long)starts[t]);
    expect(s_enable_count == 2U, tag);
    (void)snprintf(tag, sizeof(tag), "VW pb bi@%lu MAX", (unsigned long)starts[t]);
    expect(App_VwProbe_GetSeg(0U)->end_reason == (uint8_t)APP_VW_END_MAX_BEATS &&
               App_VwProbe_GetSeg(1U)->end_reason == (uint8_t)APP_VW_END_MAX_BEATS,
           tag);
  }

  /* 原样 XVWTEST\\r：行首非命令，en=0；随后独立 VWTEST\\r 可启动 */
  {
    uint32_t en_before;
    vw_run_to_idle_ready();
    en_before = s_enable_count;
    feed_str_limited("XVWTEST\r");
    pump(5);
    expect(s_enable_count == en_before, "VW pb XVWTEST en=0");
    expect(App_VwProbe_IsActive() == 0U, "VW pb XVWTEST inactive");
    feed_str_limited("VWTEST\r");
    pump(5);
    expect(App_VwProbe_IsActive() == 1U, "VW pb after XVWTEST ok");
    expect(g_app_stage == (uint8_t)APP_STAGE_VW, "VW pb after XVWTEST stage");
    feed_str_limited("0");
    pump(8);
    expect(g_app_stage == (uint8_t)APP_STAGE_STOPPED, "VW pb stop STOPPED");
    expect(Board_Pwm_GetMoeHw() == 0U, "VW pb STOPPED MOE=0");
  }

  /* 间歇缺拍：偶发 ISR 仍执行，硬截止到且拍未满 → STALL_TO */
  {
    uint32_t en_miss;
    vw_run_to_idle_ready();
    App_VwProbe_HostSetSegMaxBeats(8U);
    feed_str_limited("VWTEST\r");
    pump(5);
    vw_beat_same_ms(2100U, 2200U, 1900U); /* ARM+少许 RUN，拍未满 */
    vw_beat_same_ms(2100U, 2200U, 1900U);
    en_miss = s_enable_count;
    expect(Board_Pwm_GetMoeHw() == 1U, "VW pb miss MOE on");
    host_set_tick(s_tick + APP_CFG_VW_HARD_CUTOFF_MS);
    vw_beat_same_ms(2100U, 2200U, 1900U); /* 间歇一拍后仍由硬截止关断 */
    pump(8);
    expect(Board_Pwm_GetMoeHw() == 0U, "VW pb miss ClearMoe");
    expect(App_VwProbe_IsActive() == 0U, "VW pb miss ended");
    expect(App_VwProbe_GetSeg(0U)->end_reason == (uint8_t)APP_VW_END_STALL_TIMEOUT,
           "VW pb miss STALL_TO");
    expect(g_app_stage == (uint8_t)APP_STAGE_STOPPED, "VW pb miss STOPPED");
    expect(Board_Pwm_GetMoeHw() == 0U, "VW pb miss MOE=0");
    for (i = 0; i < 8U; i++)
    {
      App_OpenloopDrag_TestRunPwmIsr();
    }
    expect(s_enable_count == en_miss, "VW pb miss no resume");
  }

  /* 仅 U 相超噪声带：拒反向 */
  vw_run_to_idle_ready();
  feed_str_limited("VWTEST\r");
  pump(5);
  vw_beat(2200U, 2048U, 2048U);
  for (i = 0; i < 12U; i++)
  {
    if (App_VwProbe_IsActive() == 0U)
    {
      break;
    }
    vw_beat(2200U, 2048U, 2048U);
  }
  expect(s_enable_count == 1U, "VW pb U-only no reverse");
  expect(App_VwProbe_GetSeg(0U)->end_reason == (uint8_t)APP_VW_END_NO_FLOW,
         "VW pb U-only NO_FLOW");

  /* Poll 见过期：终止；恢复 ISR 不续跑；须新命令 */
  vw_run_to_idle_ready();
  feed_str_limited("VWTEST\r");
  pump(5);
  vw_beat_excite();
  en0 = s_enable_count;
  host_set_tick(s_tick + APP_CFG_SAMPLE_START_MAX_AGE_MS + 1U);
  Board_Current_PollExpiry(s_tick);
  pump(8);
  expect(App_VwProbe_IsActive() == 0U, "VW pb stale Poll end");
  expect(App_VwProbe_GetSeg(0U)->end_reason == (uint8_t)APP_VW_END_SAMPLE_STALE ||
             App_VwProbe_GetSeg(0U)->end_reason == (uint8_t)APP_VW_END_STALL_TIMEOUT ||
             App_VwProbe_GetSeg(0U)->end_reason == (uint8_t)APP_VW_END_GATE,
         "VW pb stale/stall recorded");
  for (i = 0; i < 8U; i++)
  {
    App_OpenloopDrag_TestRunPwmIsr();
  }
  expect(s_enable_count == en0, "VW pb stale no resume");
  host_arm_healthy_default();
  feed_str_limited("VWTEST\r");
  pump(5);
  expect(App_VwProbe_IsActive() == 1U, "VW pb need new cmd");
  feed_str_limited("0");
  pump(8);
}

int main(void)
{
  setvbuf(stdout, NULL, _IONBF, 0);
  printf("UART RX chain host test (hw cap=1)\n");
  printf("Note: host != proof of zero board loss; verifies interleave path.\n\n");

  Board_UartRx_HostSetCap(1);
  test_parse_and_fixed_print();
  test_f25_crlf_variants();
  test_run_stop_under_tx();
  test_f101_stop_no_restart();
  test_overflow_and_long();
  test_stop_reason_keep();
  test_incomplete_f_then_0();
  test_query_copy_retry();
  test_query_tx_retry();
  test_query_stop_during_print();
  test_start_sample_gate();
  test_vw_cutoff_boundary_note();
  test_vw_happy_path_and_query();
  test_vw_no_zero_no_reverse();
  test_vw_abort_no_reenable();
  test_vw_closeout_directed();
  test_vw_permit_playback();

  printf("\nRESULT: %d passed, %d failed\n", g_pass, g_fail);
  printf("Float printf: avoided (fixed-point). Target newlib-nano has no -u _printf_float.\n");
  printf("Sample start max age: %u ms @ %u Hz PWM\n",
         (unsigned)APP_CFG_SAMPLE_START_MAX_AGE_MS,
         (unsigned)APP_CFG_PWM_HZ);
  printf("VWTEST trigger bytes: 56 57 54 45 53 54 0D  (\"VWTEST\\r\")\n");
  printf("VW cutoff (host case): %u beats @ %u Hz = %u ms\n",
         (unsigned)APP_CFG_VW_SEG_MAX_BEATS,
         (unsigned)APP_CFG_PWM_HZ,
         (unsigned)((APP_CFG_VW_SEG_MAX_BEATS * 1000U) / APP_CFG_PWM_HZ));
  printf("VW worst-case ClearMoe (TIM6 hard cutoff): "
         "ArmMs(%u) before EnableOutput; 10 kHz OPM count; IRQ prio 0 above TIM1_UP; "
         "executor HAL_TIM_PeriodElapsedCallback(TIM6)->RevokePermitAndClearMoe; "
         "budget %u ms + ISR entry (independent of TIM1/Poll); "
         "healthy MAX ends at normalBeats early.\n",
         (unsigned)APP_CFG_VW_HARD_CUTOFF_MS,
         (unsigned)APP_CFG_VW_HARD_CUTOFF_MS);
  return (g_fail == 0) ? 0 : 1;
}
