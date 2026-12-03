/* PR60 host acceptance. Link with -Wl,--wrap=Board_Pwm_SetDutyUVW.
 * Only the host board model is instrumented. The application and current code
 * are compiled from the workspace without editing them. */
#define main existing_tests_main
#include "app_openloop_cmd_test.c"
#undef main

static unsigned recover_on_neutral_write;
static unsigned recovery_callbacks;

void __real_Board_Pwm_SetDutyUVW(float u, float v, float w);
void __wrap_Board_Pwm_SetDutyUVW(float u, float v, float w)
{
  __real_Board_Pwm_SetDutyUVW(u, v, w);
  if (recover_on_neutral_write && u == 0.5f && v == 0.5f && w == 0.5f) {
    recover_on_neutral_write = 0;
    recovery_callbacks++;
    printf("at Poll neutral write: before recovery en=%u MOE=%u active=%u\n",
           (unsigned)s_enable_count, Board_Pwm_GetMoeHw(), App_VwProbe_IsActive());
    host_note_complete(2048,2048,2048,s_tick);
    App_OpenloopDrag_TestRunPwmIsr();
  }
}

static void request(void)
{
  vw_run_to_idle_ready();
  App_VwProbe_HostSetSegMaxBeats(400);
  feed_str_limited("VWTEST\r");
}

static int foreground_shutdown(void)
{
  request();
  host_set_tick(9060);
  recover_on_neutral_write = 1;
  App_OpenloopDrag_Poll();
  printf("after Poll: recovered callbacks=%u en=%u MOE=%u active=%u STOPPED=%u\n",
         recovery_callbacks,(unsigned)s_enable_count,Board_Pwm_GetMoeHw(),
         App_VwProbe_IsActive(),g_app_stage==APP_STAGE_STOPPED);
  for (unsigned i=0;i<500;i++) {
    host_note_complete(2048,2048,2048,9060+i/20);
    App_OpenloopDrag_TestRunPwmIsr();
    App_OpenloopDrag_Poll();
  }
  printf("500 more healthy callbacks and polls: en=%u MOE=%u active=%u STOPPED=%u\n",
         (unsigned)s_enable_count,Board_Pwm_GetMoeHw(),
         App_VwProbe_IsActive(),g_app_stage==APP_STAGE_STOPPED);
  return s_enable_count==0 && !Board_Pwm_GetMoeHw() && !App_VwProbe_IsActive();
}

/* TIM1 may keep counting even if every second update callback is missed.
 * Input and Poll still run every 100 us; the configured PWM remains 20 kHz. */
static int elapsed_segment(void)
{
  int off_at_25=0;
  request();
  host_note_complete(2048,2048,2048,9000);
  App_OpenloopDrag_TestRunPwmIsr();
  for (unsigned i=1;i<=400;i++) {
    host_note_complete(2048,1950,2146,9000+i/10);
    App_OpenloopDrag_TestRunPwmIsr();
    App_OpenloopDrag_Poll();
    if (i==200 || i==250 || i==400)
      printf("100us between callbacks: elapsed_ms=%u callbacks=%u en=%u MOE=%u\n",
             i/10,i,(unsigned)s_enable_count,Board_Pwm_GetMoeHw());
    if (i==250) off_at_25=!Board_Pwm_GetMoeHw();
  }
  printf("positive segment reported ms=%u\n",(unsigned)(App_VwProbe_GetSeg(0)->moe_off_ms-
                                                        App_VwProbe_GetSeg(0)->moe_on_ms));
  return off_at_25;
}

int main(void)
{
  int closed = foreground_shutdown();
  int bounded = elapsed_segment();
  printf("stale shutdown remains off: %s; elapsed budget with skipped callbacks: %s\n",
         closed ? "PASS":"FAIL",bounded ? "PASS":"FAIL");
  return (closed && bounded) ? 0 : 1;
}
