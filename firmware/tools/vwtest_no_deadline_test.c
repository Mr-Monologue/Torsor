/* Real command path with deadline resource absent (matches current .ioc). */
#define BOARD_DEADLINE_UNCONFIGURED 1
#define main existing_command_suite_main
#include "app_openloop_cmd_test.c"
#undef main

#include <string.h>

static int reject_before_enable(void)
{
  host_set_tick(9000U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  Board_UartRx_HostSetCap(1);
  Board_Console_HostSetTxBudget(0xFFFF);
  Board_Console_HostResetWire();
  host_reset_counters();

  feed_str_limited("VWTEST\r");

  for (unsigned i = 0; i < 80U; i++) {
    host_note_complete(2048, 2048, 2048, 9000U + i / 20U);
    App_OpenloopDrag_TestRunPwmIsr();
    App_OpenloopDrag_Poll();
  }

  {
    const char *wire = Board_Console_HostWire();
    unsigned reports = 0U;
    const char *p = wire;
    while (p && (p = strstr(p, "截止资源未配置")) != 0) {
      reports++;
      p += 1;
    }
    printf("no-deadline: en=%u MOE=%u active=%u stage=%u report=%u\n",
           (unsigned)s_enable_count, (unsigned)Board_Pwm_GetMoeHw(),
           (unsigned)App_VwProbe_IsActive(), (unsigned)g_app_stage, reports);
    return (s_enable_count == 0U) && (Board_Pwm_GetMoeHw() == 0U)
           && (App_VwProbe_IsActive() == 0U)
           && (g_app_stage == (uint8_t)APP_STAGE_STOPPED) && (reports == 1U);
  }
}

static int reject_after_oc(void)
{
  uint32_t old_id = 0U;
  App_OcSnapshot_t snap = {0};
  host_set_tick(9100U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  Board_UartRx_HostSetCap(1);
  Board_Console_HostSetTxBudget(0xFFFF);
  host_latch_oc_v(&old_id);
  host_reset_counters();
  Board_Console_HostResetWire();
  feed_str_limited("VWTEST\r");
  feed_str_limited("?");
  pump(24);
  const char *wire = Board_Console_HostWire();
  int readable = App_OcSnap_TryRead(&snap);
  const char *status = wire ? strstr(wire, "APP: STATUS ") : NULL;
  size_t length = status ? strcspn(status, "\r\n") : 0U;
  const char *oc_field = status ? strstr(status, " stop=OC_V ") : NULL;
  int status_kept = oc_field && (size_t)(oc_field - status) < length;
  if (status) printf("%.*s\n", (int)length, status);
  printf("no-deadline after OC_V: en=%u MOE=%u stop=%u (OC_V=%u CMD=%u) "
         "snapshot=%lu->%lu status_kept=%d\n", (unsigned)s_enable_count,
         (unsigned)Board_Pwm_GetMoeHw(), (unsigned)g_app_stop_reason,
         (unsigned)APP_STOP_OC_V, (unsigned)APP_STOP_CMD,
         (unsigned long)old_id, (unsigned long)snap.record_id, status_kept);
  return s_enable_count == 0U && !Board_Pwm_GetMoeHw() &&
         g_app_stage == APP_STAGE_STOPPED && g_app_stop_reason == APP_STOP_OC_V &&
         status_kept && readable && old_id && snap.record_id == old_id &&
         snap.latched && snap.stop_reason == APP_STOP_OC_V;
}

int main(void)
{
  int healthy_reject = reject_before_enable();
  int oc_reject = reject_after_oc();
  return healthy_reject && oc_reject ? 0 : 1;
}
