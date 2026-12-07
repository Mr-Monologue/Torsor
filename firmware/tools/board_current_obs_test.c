/**
 * @file board_current_obs_test.c
 * @brief 电流观测 seqlock：读写交错、有限次 TryCopy、sameTrig=0
 *
 *   gcc -std=c11 -Wall -Wextra -O0 -DBOARD_CURRENT_HOST_TEST \
 *       -I../board -o board_current_obs_test.exe \
 *       board_current_obs_test.c ../board/board_current.c -lm
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "board_current.h"

static int g_pass, g_fail;

static void expect(int c, const char *n)
{
  if (c)
  {
    printf("PASS  %s\n", n);
    g_pass++;
  }
  else
  {
    printf("FAIL  %s\n", n);
    g_fail++;
  }
}

static void test_coherent_publish(void)
{
  Board_CurrentObs_t a;
  Board_CurrentObs_t b;

  Board_Current_Init(0.008f);
  Board_Current_HostSetLive(2050U, 2040U, 2030U,
                            2048.f, 2048.f, 2048.f,
                            0.125f, -0.250f, 0.500f,
                            1U, 7U);
  Board_Current_HostPublish(1U);

  expect(Board_Current_TryCopyObs(&a) == 1U, "C1 copy ok");
  expect(a.record_id >= 1U, "C1 id");
  expect(a.raw_u == 2050U && a.raw_v == 2040U && a.raw_w == 2030U, "C1 raw");
  expect(a.offset_u_mCnt == 2048000 && a.offset_v_mCnt == 2048000, "C1 off");
  expect(a.a_per_count_uA == 8000, "C1 scale");
  expect(a.i_u_mA == 125 && a.i_v_mA == -250 && a.i_w_mA == 500, "C1 I");
  expect(a.offset_valid == 1U && a.update_ok == 1U, "C1 cal/upd");
  expect(a.same_trigger_proven == 0U, "C1 sameTrig=0");
  expect(a.jeoc_mask == 7U, "C1 jeoc");

  Board_Current_HostSetLive(100U, 200U, 300U,
                            1000.f, 1100.f, 1200.f,
                            1.0f, 2.0f, 3.0f,
                            0U, 3U);
  Board_Current_HostPublish(0U);
  expect(Board_Current_TryCopyObs(&b) == 1U, "C2 copy ok");
  expect(b.record_id == a.record_id + 1U, "C2 id bump");
  expect(b.raw_u == 100U && b.update_ok == 0U && b.offset_valid == 0U, "C2 fields");
  expect(b.same_trigger_proven == 0U, "C2 sameTrig still 0");
}

static void test_hold_write_no_spin(void)
{
  Board_CurrentObs_t out;
  uint32_t i;
  uint32_t fails = 0U;

  Board_Current_Init(0.008f);
  Board_Current_HostSetLive(1U, 2U, 3U, 1.f, 1.f, 1.f, 0.f, 0.f, 0.f, 1U, 7U);
  Board_Current_HostPublish(1U);

  Board_Current_HostHoldWrite();
  for (i = 0U; i < 100U; i++)
  {
    if (Board_Current_TryCopyObs(&out) == 0U)
    {
      fails++;
    }
  }
  expect(fails == 100U, "H1 all fail while held (no hang)");
  Board_Current_HostReleaseWrite();
  expect(Board_Current_TryCopyObs(&out) == 1U, "H1 copy after release");
}

static uint32_t s_old_id;
static uint8_t s_hook_fired;

/** 拷贝已读 raw_u 后注入一次完整新发布（同一次 TryCopy 内不重复发） */
static void hook_publish_mid_copy(void)
{
  if (s_hook_fired != 0U)
  {
    return;
  }
  s_hook_fired = 1U;
  Board_Current_HostSetLive(10U, 20U, 30U,
                            1111.f, 2222.f, 3333.f,
                            1.0f, 2.0f, 3.0f,
                            1U, 5U);
  Board_Current_HostPublish(1U);
}

static int obs_is_old(const Board_CurrentObs_t *o)
{
  return (o->record_id == s_old_id) &&
         (o->raw_u == 1U) && (o->raw_v == 2U) && (o->raw_w == 3U) &&
         (o->offset_u_mCnt == 1000) && (o->i_u_mA == 0) &&
         (o->offset_v_mCnt == 1000) && (o->jeoc_mask == 7U);
}

static int obs_is_new(const Board_CurrentObs_t *o)
{
  return (o->raw_u == 10U) && (o->raw_v == 20U) && (o->raw_w == 30U) &&
         (o->offset_u_mCnt == 1111000) && (o->offset_v_mCnt == 2222000) &&
         (o->i_u_mA == 1000) && (o->i_v_mA == 2000) && (o->i_w_mA == 3000) &&
         (o->jeoc_mask == 5U) && (o->record_id == (s_old_id + 1U));
}

static int obs_is_mixed(const Board_CurrentObs_t *o)
{
  /* 旧/新字段交叉即为混合 */
  int old_head = (o->raw_u == 1U);
  int new_tail = (o->raw_v == 20U) || (o->raw_w == 30U) ||
                 (o->offset_u_mCnt == 1111000) || (o->jeoc_mask == 5U);
  int new_head = (o->raw_u == 10U);
  int old_tail = (o->raw_v == 2U) || (o->offset_u_mCnt == 1000) ||
                 (o->jeoc_mask == 7U);
  return (old_head && new_tail && !obs_is_old(o) && !obs_is_new(o)) ||
         (new_head && old_tail && !obs_is_old(o) && !obs_is_new(o));
}

static void test_mid_copy_publish_inject(void)
{
  Board_CurrentObs_t out;
  Board_CurrentObs_t retry;
  uint8_t rc;
  uint32_t i;
  uint32_t mixed = 0U;
  uint32_t ok_old = 0U;
  uint32_t ok_new = 0U;
  uint32_t fail = 0U;
  uint32_t retry_bad = 0U;
  uint32_t setup_bad = 0U;

  Board_Current_Init(0.008f);

  for (i = 0U; i < 64U; i++)
  {
    /* 每次前先回到旧快照，再在中途注入新发布 */
    Board_Current_Hook_DuringCopy = 0;
    Board_Current_HostSetLive(1U, 2U, 3U, 1.f, 1.f, 1.f, 0.f, 0.f, 0.f, 1U, 7U);
    Board_Current_HostPublish(1U);
    if (Board_Current_TryCopyObs(&out) == 0U)
    {
      setup_bad++;
      continue;
    }
    s_old_id = out.record_id;
    s_hook_fired = 0U;

    Board_Current_Hook_DuringCopy = hook_publish_mid_copy;
    rc = Board_Current_TryCopyObs(&out);
    Board_Current_Hook_DuringCopy = 0;

    if (rc == 0U)
    {
      fail++;
      /* 失败后无 hook 重试，应得到完整新记录 */
      if ((Board_Current_TryCopyObs(&retry) == 0U) ||
          !obs_is_new(&retry) || obs_is_mixed(&retry))
      {
        retry_bad++;
      }
    }
    else if (obs_is_mixed(&out))
    {
      mixed++;
    }
    else if (obs_is_old(&out))
    {
      ok_old++;
    }
    else if (obs_is_new(&out))
    {
      ok_new++;
    }
    else
    {
      mixed++; /* 非完整旧/新也算坏 */
    }
  }

  expect(setup_bad == 0U, "M setup always ok");
  expect(mixed == 0U, "M never mixed");
  expect(retry_bad == 0U, "M external retry full new when failed");
  expect((fail + ok_old + ok_new) == 64U, "M only fail/old/new");
  /* 中途 Publish 使首次 seq 失配；TryCopy 内重试常得到完整新记录 */
  expect((ok_new + fail) > 0U, "M mid-publish yields new or fail");
  printf("  (mid-copy stats: fail=%lu old=%lu new=%lu mixed=%lu; "
         "DMB bracketing copy; never mixed)\n",
         (unsigned long)fail, (unsigned long)ok_old,
         (unsigned long)ok_new, (unsigned long)mixed);
}

int main(void)
{
  setvbuf(stdout, NULL, _IONBF, 0);
  printf("board_current obs seqlock host test\n\n");
  test_coherent_publish();
  test_hold_write_no_spin();
  test_mid_copy_publish_inject();
  printf("\nRESULT: %d passed, %d failed\n", g_pass, g_fail);
  return (g_fail == 0) ? 0 : 1;
}
