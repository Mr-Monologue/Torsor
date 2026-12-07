/* Host-only acceptance. 20 kHz PWM, millisecond tick, one Poll per callback.
   Exactly one trigger. A normal result needs two MAX segments of 400 beats. */
#define main existing_host_suite_main
#include "app_openloop_cmd_test.c"
#undef main

static int verify_alignment(unsigned offset_beats)
{
  const unsigned ticks_per_ms = APP_CFG_PWM_HZ / 1000U;
  const unsigned max_beats = APP_CFG_VW_SEG_MAX_BEATS;
  vw_run_to_idle_ready();
  App_VwProbe_HostSetSegMaxBeats(max_beats);
  feed_str_limited("VWTEST\r");

  for (unsigned beat=0; beat<=2U*max_beats+20U; ++beat) {
    const unsigned ms=9000U+(beat+offset_beats)/ticks_per_ms;
    unsigned v=2048, w=2048;
    if (s_moe_hw && s_ccr_v>s_ccr_w) { v=1950; w=2146; }
    if (s_moe_hw && s_ccr_v<s_ccr_w) { v=2146; w=1950; }
    host_note_complete(2048,v,w,ms);
    App_OpenloopDrag_TestRunPwmIsr();
    App_OpenloopDrag_Poll();
  }
  const App_VwSegRec_t *pos=App_VwProbe_GetSeg(0), *neg=App_VwProbe_GetSeg(1);
  const unsigned pos_beats=pos->seg_end_beat-pos->seg_start_beat;
  const unsigned neg_beats=neg->seg_end_beat-neg->seg_start_beat;
  int ok=s_enable_count==2 && !s_moe_hw && !App_VwProbe_IsActive()
    && pos->end_reason==APP_VW_END_MAX_BEATS && neg->end_reason==APP_VW_END_MAX_BEATS
    && pos_beats==max_beats && neg_beats==max_beats;
  printf("%4u us: en=%u MOE=%u pos=%u/%u neg=%u/%u %s\n",
    offset_beats*1000000U/APP_CFG_PWM_HZ,(unsigned)s_enable_count,s_moe_hw,
    pos_beats,pos->end_reason,neg_beats,neg->end_reason,ok?"PASS":"FAIL");
  return ok;
}

int main(void)
{
  unsigned passed=0, cases=APP_CFG_PWM_HZ/1000U;
  printf("segment columns: callback count/end reason. NONE=%u MAX=%u STALL_TO=%u\n",
    (unsigned)APP_VW_END_NONE,(unsigned)APP_VW_END_MAX_BEATS,(unsigned)APP_VW_END_STALL_TIMEOUT);
  for (unsigned i=0;i<cases;++i) passed+=verify_alignment(i);
  printf("healthy full-length pairs %u/%u\n",passed,cases);
  return passed==cases ? 0:1;
}
