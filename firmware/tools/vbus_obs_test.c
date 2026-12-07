/**
 * @file vbus_obs_test.c
 * @brief 停机母线观测共用主机入口
 *
 * 仓库根目录：
 *   gcc -std=c11 -Wall -Wextra -O0 ^
 *     -DAPP_OPENLOOP_TEST -DAPP_OC_SNAP_TEST -DBOARD_CONSOLE_TEST ^
 *     -DBOARD_UART_RX_HOST_TEST -DBOARD_CURRENT_HOST_TEST -DBOARD_VBUS_HOST_TEST ^
 *     -Ifirmware/app -Ifirmware/board -Ifirmware/foc -Ifirmware/tools ^
 *     -o firmware/tools/vbus_obs_test.exe ^
 *     firmware/tools/vbus_obs_test.c ^
 *     firmware/app/app_openloop_drag.c firmware/app/app_oc_snapshot.c ^
 *     firmware/app/app_vw_probe.c ^
 *     firmware/board/board_current.c firmware/board/board_console.c ^
 *     firmware/board/board_uart_rx.c firmware/board/board_deadline.c ^
 *     firmware/board/board_vbus.c ^
 *     firmware/foc/foc_openloop.c firmware/foc/foc_svpwm.c -lm
 */
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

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
static uint32_t s_ccr_u, s_ccr_v, s_ccr_w;
static const uint32_t s_arr_host = 1000U;
static int g_pass, g_fail;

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
void Board_Pwm_ClearMoe(void) { s_moe = 0; s_moe_hw = 0; }
uint8_t Board_Pwm_IsOutputEnabled(void) { return s_moe; }
uint8_t Board_Pwm_GetMoeHw(void) { return s_moe_hw; }
void Board_Pwm_SetDutyUVW(float u, float v, float w)
{
  if (u < 0.f) { u = 0.f; } if (u > 1.f) { u = 1.f; }
  if (v < 0.f) { v = 0.f; } if (v > 1.f) { v = 1.f; }
  if (w < 0.f) { w = 0.f; } if (w > 1.f) { w = 1.f; }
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

static void pump(unsigned n)
{
  unsigned i;
  for (i = 0; i < n; i++)
  {
    App_OpenloopDrag_Poll();
  }
}

static void feed_str_limited(const char *s)
{
  while (*s)
  {
    while (Board_UartRx_HostPushHw((uint8_t)*s) == 0U)
    {
      App_OpenloopDrag_Poll();
    }
    s++;
    App_OpenloopDrag_Poll();
  }
}

static void host_arm_healthy_now(uint16_t ru, uint16_t rv, uint16_t rw)
{
  Board_Current_HostSetLive(ru, rv, rw,
                            2048.0f, 2048.0f, 2048.0f,
                            (float)((int)ru - 2048) * 0.008f,
                            (float)((int)rv - 2048) * 0.008f,
                            (float)((int)rw - 2048) * 0.008f,
                            1U, 0x07U);
  Board_Current_HostPublish(1U);
}

static void vbus_sample_now(uint16_t raw)
{
  Board_Vbus_HostArmResult(raw, 1U);
  App_OpenloopDrag_Poll();
}

static int wire_has_triple_same_id(const char *wire)
{
  const char *st = strstr(wire, "APP: STATUS ");
  const char *obs = strstr(wire, "APP: I_OBS id=");
  const char *vb = strstr(wire, "APP: VBUS id=");
  unsigned long id_st = 0, id_obs = 0, id_vb = 0;
  if ((st == 0) || (obs == 0) || (vb == 0))
  {
    return 0;
  }
  if (sscanf(strstr(st, "id="), "id=%lu", &id_st) != 1)
  {
    return 0;
  }
  if (sscanf(obs, "APP: I_OBS id=%lu", &id_obs) != 1)
  {
    return 0;
  }
  if (sscanf(vb, "APP: VBUS id=%lu", &id_vb) != 1)
  {
    return 0;
  }
  return (id_st == id_obs) && (id_obs == id_vb) && (id_st != 0UL);
}

static void test_raw_to_mv(void)
{
  expect(Board_Vbus_RawToMilliVolts(1U) == 9U, "raw1 -> 9 mV");
  expect(Board_Vbus_RawToMilliVolts(2048U) == 18154U, "raw2048 -> 18154 mV");
  expect(Board_Vbus_RawToMilliVolts(2482U) == 22002U, "raw2482 -> 22002 mV");
}

static void test_no_sample_vs_zero(void)
{
  Board_VbusSample_t s;
  host_set_tick(100U);
  App_OpenloopDrag_Init();
  Board_Vbus_Copy(&s, 100U);
  expect(s.have_sample == 0U, "before sample have=0");
  expect(s.valid == 0U, "before sample valid=0");
  expect(s.reason == (uint8_t)BOARD_VBUS_REASON_NO_SAMPLE, "before sample NO_SAMPLE");

  Board_Console_HostResetWire();
  Board_Console_HostSetTxBudget(0xFFFF);
  Board_UartRx_HostSetCap(1);
  feed_str_limited("?");
  pump(40);
  expect(strstr(Board_Console_HostWire(), "reason=NO_SAMPLE") != 0, "query NO_SAMPLE");

  Board_Vbus_HostResetCounters();
  vbus_sample_now(0U);
  Board_Vbus_Copy(&s, s_tick);
  expect(s.have_sample == 1U, "zero raw have=1");
  expect(s.valid == 1U, "zero raw valid=1");
  expect(s.raw == 0U, "zero raw cached");
  expect(s.reason == (uint8_t)BOARD_VBUS_REASON_OK, "zero raw OK");
  expect(Board_Vbus_HostAdcStopCount() == 0U, "zero path no HAL_ADC_Stop");
  expect(Board_Vbus_HostInjectedStopCount() == 0U, "zero path no InjectedStop");
}

static void test_fail_then_recover(void)
{
  Board_VbusSample_t s;
  uint32_t starts;

  host_set_tick(200U);
  App_OpenloopDrag_Init();
  Board_Vbus_HostResetCounters();
  Board_Vbus_HostForceStartFail(1U);
  App_OpenloopDrag_Poll();
  Board_Vbus_Copy(&s, s_tick);
  expect(s.reason == (uint8_t)BOARD_VBUS_REASON_START_FAIL, "start fail reason");
  expect(s.valid == 0U, "start fail invalid");
  expect(Board_Vbus_HostRegularStartCount() == 0U, "forced fail no start");

  Board_Vbus_HostForceStartFail(0U);
  host_set_tick(s_tick + APP_CFG_VBUS_PERIOD_MS);
  vbus_sample_now(2048U);
  Board_Vbus_Copy(&s, s_tick);
  expect(s.valid == 1U && s.raw == 2048U && s.mV == 18154U, "recover 2048");

  /* 超时：发起后不给结果 */
  starts = Board_Vbus_HostRegularStartCount();
  host_set_tick(s_tick + APP_CFG_VBUS_PERIOD_MS);
  Board_Vbus_HostArmResult(100U, 0U); /* pending but not complete */
  App_OpenloopDrag_Poll(); /* start, wait */
  expect(Board_Vbus_HostRegularStartCount() == starts + 1U, "timeout path started");
  host_set_tick(s_tick + APP_CFG_VBUS_CONV_TIMEOUT_MS + 1U);
  App_OpenloopDrag_Poll();
  Board_Vbus_Copy(&s, s_tick);
  expect(s.reason == (uint8_t)BOARD_VBUS_REASON_TIMEOUT, "timeout reason");
  expect(Board_Vbus_HostRegularStopCount() >= 1U, "timeout RegularStop");
  expect(Board_Vbus_HostAdcStopCount() == 0U, "timeout no HAL_ADC_Stop");
  expect(Board_Vbus_HostInjectedStopCount() == 0U, "timeout no InjectedStop");

  host_set_tick(s_tick + APP_CFG_VBUS_PERIOD_MS);
  vbus_sample_now(2482U);
  Board_Vbus_Copy(&s, s_tick);
  expect(s.valid == 1U && s.mV == 22002U, "recover after timeout");
}

static void test_full_scale_and_stale(void)
{
  Board_VbusSample_t s;
  host_set_tick(300U);
  App_OpenloopDrag_Init();
  vbus_sample_now(4095U);
  Board_Vbus_Copy(&s, s_tick);
  expect(s.have_sample == 1U, "full have");
  expect(s.valid == 0U, "full invalid");
  expect(s.reason == (uint8_t)BOARD_VBUS_REASON_FULL_SCALE, "full reason");

  host_set_tick(400U);
  App_OpenloopDrag_Init();
  Board_Vbus_HostSetMaxAgeMs(50U);
  vbus_sample_now(1U);
  host_set_tick(s_tick + 51U);
  Board_Vbus_Copy(&s, s_tick);
  expect(s.reason == (uint8_t)BOARD_VBUS_REASON_STALE, "stale reason");
  expect(s.valid == 0U, "stale invalid");
  expect(s.raw == 1U && s.mV == 9U, "stale keeps raw/mV");
}

static void test_late_read_cannot_refresh_old_sample(void)
{
  const char *vbus;
  Board_VbusSample_t sample;

  host_set_tick(1000U);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2048U, 2048U, 2048U);
  Board_UartRx_HostSetCap(1U);
  Board_Console_HostSetTxBudget(0xFFFFU);
  App_OpenloopDrag_Poll(); /* Start the regular conversion. */
  host_set_tick(1001U);
  Board_Vbus_HostArmResult(2482U, 1U); /* EOC remains set while Poll is delayed. */
  host_set_tick(1601U);
  Board_Console_HostResetWire();
  feed_str_limited("?");
  pump(40);
  vbus = strstr(Board_Console_HostWire(), "APP: VBUS ");
  expect(vbus != NULL && strstr(vbus, "valid=0") != NULL &&
         (strstr(vbus, "reason=TIMEOUT") != NULL || strstr(vbus, "reason=STALE") != NULL),
         "late EOC: a 600 ms old conversion is invalid in the query");

  host_set_tick(1601U + APP_CFG_VBUS_PERIOD_MS);
  vbus_sample_now(2048U);
  Board_Vbus_Copy(&sample, s_tick);
  expect(sample.valid != 0U && sample.raw == 2048U && sample.mV == 18154U,
         "late EOC: next fresh conversion recovers with the new raw value");
}

static void test_period_across_tick_wrap(void)
{
  const uint32_t first = UINT32_MAX - 40U;
  uint32_t starts;
  host_set_tick(first);
  App_OpenloopDrag_Init();
  vbus_sample_now(2048U);
  starts = Board_Vbus_HostRegularStartCount();

  host_set_tick(first + 1U);
  App_OpenloopDrag_Poll();
  expect(Board_Vbus_HostRegularStartCount() == starts,
         "period wrap: do not restart after only 1 ms");
  host_set_tick(first + APP_CFG_VBUS_PERIOD_MS);
  vbus_sample_now(2482U);
  expect(Board_Vbus_HostRegularStartCount() == starts + 1U,
         "period wrap: one new conversion by the scheduled start");
}

static void test_moe_blocks_start(void)
{
  uint32_t starts;
  host_set_tick(500U);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2050U, 2040U, 2030U);
  Board_UartRx_HostSetCap(1);
  Board_Console_HostSetTxBudget(0xFFFF);
  Board_Vbus_HostResetCounters();
  feed_str_limited("1");
  pump(30);
  expect(Board_Pwm_GetMoeHw() == 1U, "MOE on for block test");
  starts = Board_Vbus_HostRegularStartCount();
  host_set_tick(s_tick + APP_CFG_VBUS_PERIOD_MS);
  Board_Vbus_HostArmResult(2482U, 1U);
  pump(5);
  expect(Board_Vbus_HostRegularStartCount() == starts, "MOE high no regular start");
  feed_str_limited("0");
  pump(20);
}

static void test_injected_survives_vbus(void)
{
  uint8_t ok;
  host_set_tick(600U);
  App_OpenloopDrag_Init();
  Board_Vbus_HostResetCounters();
  vbus_sample_now(2048U);
  expect(Board_Vbus_HostAdcStopCount() == 0U, "success no ADC_Stop");
  expect(Board_Vbus_HostInjectedStopCount() == 0U, "success no InjectedStop");

  host_set_tick(s_tick + APP_CFG_VBUS_PERIOD_MS);
  Board_Vbus_HostArmResult(10U, 0U);
  App_OpenloopDrag_Poll();
  host_set_tick(s_tick + APP_CFG_VBUS_CONV_TIMEOUT_MS + 1U);
  App_OpenloopDrag_Poll();
  expect(Board_Vbus_HostRegularStopCount() >= 1U, "timeout stopped regular");
  expect(Board_Vbus_HostAdcStopCount() == 0U, "still no ADC_Stop");
  expect(Board_Vbus_HostInjectedStopCount() == 0U, "still no InjectedStop");

  host_arm_healthy_now(2100U, 2101U, 2102U);
  ok = Board_Current_UpdateFromInjected(0U);
  expect(ok == 1U, "injected update still ok after vbus");
  Board_Current_PublishObs(ok);
}

static void test_query_triple_and_busy_tx(void)
{
  const char *w;
  char buf[64];
  host_set_tick(700U);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(1999U, 2000U, 2001U);
  vbus_sample_now(2482U);
  Board_UartRx_HostSetCap(1);
  Board_Console_HostResetWire();
  Board_Console_HostSetTxBudget(12);
  feed_str_limited("?");
  pump(400);
  w = Board_Console_HostWire();
  expect(strstr(w, "APP: STATUS") != 0, "busy STATUS");
  expect(strstr(w, "APP: I_OBS id=") != 0, "busy I_OBS");
  expect(strstr(w, "APP: VBUS id=") != 0, "busy VBUS");
  expect(wire_has_triple_same_id(w) != 0, "busy same id triple");
  expect(strstr(w, "raw=2482") != 0 && strstr(w, "mV=22002") != 0, "busy VBUS 2482");
  expect(strstr(w, "valid=1") != 0, "busy valid");

  /* 连续两次查询：年龄推进，id 可不同，均含三行 */
  Board_Console_HostResetWire();
  Board_Console_HostSetTxBudget(0xFFFF);
  feed_str_limited("?");
  pump(40);
  expect(wire_has_triple_same_id(Board_Console_HostWire()) != 0, "Q1 triple");
  host_set_tick(s_tick + 35U);
  Board_Console_HostResetWire();
  feed_str_limited("?");
  pump(40);
  w = Board_Console_HostWire();
  expect(wire_has_triple_same_id(w) != 0, "Q2 triple");
  (void)snprintf(buf, sizeof(buf), "age_ms=%lu", (unsigned long)35U);
  expect(strstr(w, buf) != 0, "Q2 age advanced");
}

static void test_status_v_is_command(void)
{
  host_set_tick(800U);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2048U, 2048U, 2048U);
  vbus_sample_now(2482U);
  Board_Console_HostResetWire();
  Board_Console_HostSetTxBudget(0xFFFF);
  Board_UartRx_HostSetCap(1);
  feed_str_limited("?");
  pump(40);
  expect(strstr(Board_Console_HostWire(), "V=0.000V") != 0, "STATUS.V command 0");
  expect(strstr(Board_Console_HostWire(), "mV=22002") != 0, "VBUS separate 22002");
}

int main(void)
{
  setvbuf(stdout, NULL, _IONBF, 0);
  printf("VBUS observation shared host entry\n");
  Board_UartRx_HostSetCap(1);

  test_raw_to_mv();
  test_no_sample_vs_zero();
  test_fail_then_recover();
  test_full_scale_and_stale();
  test_late_read_cannot_refresh_old_sample();
  test_period_across_tick_wrap();
  test_moe_blocks_start();
  test_injected_survives_vbus();
  test_query_triple_and_busy_tx();
  test_status_v_is_command();

  printf("\nRESULT: %d passed, %d failed\n", g_pass, g_fail);
  return (g_fail != 0) ? 1 : 0;
}
