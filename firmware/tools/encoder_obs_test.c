/**
 * @file encoder_obs_test.c
 * @brief 停机编码器查询：静止/双向/跨零/超 65535/轮询/启动失败/TX 忙
 */
#define main vbus_test_main
#include "vbus_obs_test.c"
#undef main

#include "board_encoder.h"

static int parse_enc(const char *wire, unsigned long *id, unsigned *cnt,
                     long long *total, unsigned *valid)
{
  const char *enc = strstr(wire, "APP: ENC id=");
  if (enc == 0)
  {
    return 0;
  }
  return sscanf(enc, "APP: ENC id=%lu cnt=%u total=%lld valid=%u",
                id, cnt, total, valid) == 4;
}

static int wire_has_quad_same_id(const char *wire)
{
  unsigned long sid = 0, iid = 0, vid = 0, eid = 0;
  unsigned cnt = 0, valid = 0;
  long long total = 0;
  const char *status = strstr(wire, "APP: STATUS ");
  const char *iobs = strstr(wire, "APP: I_OBS id=");
  const char *vbus = strstr(wire, "APP: VBUS id=");
  const char *id_tok;
  if (status == 0 || iobs == 0 || vbus == 0)
  {
    return 0;
  }
  id_tok = strstr(status, " id=");
  if (id_tok == 0 || sscanf(id_tok, " id=%lu", &sid) != 1)
  {
    return 0;
  }
  if (sscanf(iobs, "APP: I_OBS id=%lu", &iid) != 1)
  {
    return 0;
  }
  if (sscanf(vbus, "APP: VBUS id=%lu", &vid) != 1)
  {
    return 0;
  }
  if (!parse_enc(wire, &eid, &cnt, &total, &valid))
  {
    return 0;
  }
  (void)cnt;
  (void)total;
  (void)valid;
  return (sid == iid && iid == vid && vid == eid) ? 1 : 0;
}

static void query_once(void)
{
  Board_UartRx_HostSetCap(1);
  Board_Console_HostResetWire();
  Board_Console_HostSetTxBudget(0xFFFF);
  feed_str_limited("?");
  pump(80);
}

static void test_stationary_zero(void)
{
  unsigned long eid = 0;
  unsigned cnt = 0, valid = 0;
  long long total = -1;

  Board_Encoder_HostForceStartFail(0);
  Board_Encoder_HostSetCnt(100U);
  host_set_tick(100U);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2048U, 2048U, 2048U);
  vbus_sample_now(2482U);
  query_once();
  expect(wire_has_quad_same_id(Board_Console_HostWire()),
         "stationary STATUS/I_OBS/VBUS/ENC share one id");
  expect(parse_enc(Board_Console_HostWire(), &eid, &cnt, &total, &valid) &&
             cnt == 100U && total == 0 && valid == 1U,
         "stationary ENC count starts at zero and shares the frozen query id");
  expect(!s_enable_count && !Board_Pwm_GetMoeHw(),
         "startup and query never enable power");
}

static void test_forward_reverse(void)
{
  unsigned long eid = 0;
  unsigned cnt = 0, valid = 0;
  long long total = 0;

  Board_Encoder_HostSetCnt(0U);
  host_set_tick(200U);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2048U, 2048U, 2048U);
  vbus_sample_now(2482U);

  Board_Encoder_HostSetCnt(25U);
  Board_Encoder_Poll();
  query_once();
  expect(parse_enc(Board_Console_HostWire(), &eid, &cnt, &total, &valid) &&
             cnt == 25U && total == 25 && valid == 1U,
         "forward total +25");

  Board_Encoder_HostSetCnt(10U);
  Board_Encoder_Poll();
  query_once();
  expect(parse_enc(Board_Console_HostWire(), &eid, &cnt, &total, &valid) &&
             cnt == 10U && total == 10 && valid == 1U,
         "reverse total back to +10");
  expect(!s_enable_count, "direction tests never enable power");
}

static void test_bidirectional_wrap(void)
{
  unsigned long eid = 0;
  unsigned cnt = 0, valid = 0;
  long long total = 0;

  Board_Encoder_HostSetCnt(65534U);
  host_set_tick(300U);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2048U, 2048U, 2048U);
  vbus_sample_now(2482U);

  Board_Encoder_HostSetCnt(2U);
  Board_Encoder_Poll();
  query_once();
  expect(parse_enc(Board_Console_HostWire(), &eid, &cnt, &total, &valid) &&
             cnt == 2U && total == 4 && valid == 1U,
         "forward wrap 65534->2 yields +4");

  Board_Encoder_HostSetCnt(65534U);
  Board_Encoder_Poll();
  query_once();
  expect(parse_enc(Board_Console_HostWire(), &eid, &cnt, &total, &valid) &&
             cnt == 65534U && total == 0 && valid == 1U,
         "reverse wrap 2->65534 yields net zero");
}

static void test_accumulate_past_65535(void)
{
  unsigned long eid = 0;
  unsigned cnt = 0, valid = 0;
  long long total = 0;
  unsigned i;

  Board_Encoder_HostSetCnt(0U);
  host_set_tick(400U);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2048U, 2048U, 2048U);
  vbus_sample_now(2482U);

  /* 70000 counts via several wraps, never jumping >32767 per poll */
  for (i = 0; i < 70000U; i += 1000U)
  {
    Board_Encoder_HostSetCnt((uint16_t)((i + 1000U) & 0xFFFFU));
    Board_Encoder_Poll();
  }
  query_once();
  expect(parse_enc(Board_Console_HostWire(), &eid, &cnt, &total, &valid) &&
             total == 70000 && valid == 1U && cnt == (70000U & 0xFFFFU),
         "accumulated total exceeds 65535");
}

static void test_polls_between_queries(void)
{
  unsigned long eid = 0;
  unsigned cnt = 0, valid = 0;
  long long total = 0;
  uint32_t polls_before;

  Board_Encoder_HostSetCnt(50U);
  host_set_tick(500U);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2048U, 2048U, 2048U);
  vbus_sample_now(2482U);
  query_once();
  expect(parse_enc(Board_Console_HostWire(), &eid, &cnt, &total, &valid) &&
             total == 0,
         "baseline query total 0");

  polls_before = Board_Encoder_HostPollCount();
  Board_Encoder_HostSetCnt(60U);
  pump(5); /* 无请求期间多次 Poll */
  Board_Encoder_HostSetCnt(80U);
  pump(5);
  Board_Encoder_HostSetCnt(90U);
  pump(5);
  expect(Board_Encoder_HostPollCount() > polls_before + 2U,
         "multiple background polls without query");
  query_once();
  expect(parse_enc(Board_Console_HostWire(), &eid, &cnt, &total, &valid) &&
             total == 40 && cnt == 90U && valid == 1U,
         "query sees cumulative motion between requests");
  /* 第二次查询不清累计 */
  query_once();
  expect(parse_enc(Board_Console_HostWire(), &eid, &cnt, &total, &valid) &&
             total == 40,
         "second query keeps accumulated total");
}

static void test_start_fail(void)
{
  unsigned long eid = 0;
  unsigned cnt = 0, valid = 1;
  long long total = 0;

  Board_Encoder_HostForceStartFail(1);
  host_set_tick(600U);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(2048U, 2048U, 2048U);
  vbus_sample_now(2482U);
  Board_Encoder_HostSetCnt(123U);
  pump(10);
  query_once();
  expect(wire_has_quad_same_id(Board_Console_HostWire()),
         "start-fail still has four lines same id");
  expect(parse_enc(Board_Console_HostWire(), &eid, &cnt, &total, &valid) &&
             valid == 0U,
         "start-fail ENC valid=0");
  expect(!s_enable_count, "start-fail never enables power");
  Board_Encoder_HostForceStartFail(0);
}

static void test_tx_busy_quad(void)
{
  host_set_tick(700U);
  Board_Encoder_HostForceStartFail(0);
  Board_Encoder_HostSetCnt(7U);
  App_OpenloopDrag_Init();
  host_arm_healthy_now(1999U, 2000U, 2001U);
  vbus_sample_now(2482U);
  Board_UartRx_HostSetCap(1);
  Board_Console_HostResetWire();
  Board_Console_HostSetTxBudget(12);
  feed_str_limited("?");
  pump(500);
  expect(wire_has_quad_same_id(Board_Console_HostWire()),
         "TX busy four lines share frozen id");
  expect(strstr(Board_Console_HostWire(), "APP: ENC id=") != 0 &&
             strstr(Board_Console_HostWire(), "total=0") != 0,
         "TX busy ENC present");
  expect(!s_enable_count && !Board_Pwm_GetMoeHw(),
         "TX busy query never enables power");
}

int main(void)
{
  setvbuf(stdout, NULL, _IONBF, 0);
  printf("Encoder observation shared host entry\n");
  Board_UartRx_HostSetCap(1);

  test_stationary_zero();
  test_forward_reverse();
  test_bidirectional_wrap();
  test_accumulate_past_65535();
  test_polls_between_queries();
  test_start_fail();
  test_tx_busy_quad();

  printf("\nRESULT: %d passed, %d failed\n", g_pass, g_fail);
  return (g_fail != 0) ? 1 : 0;
}
