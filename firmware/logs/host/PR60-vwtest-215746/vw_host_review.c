#define main regression_main
#include "app_openloop_cmd_test.c"
#undef main

static unsigned beat;
static unsigned checks, failures;
static void check(int observed, const char *rule) {
  checks++;
  if (!observed) failures++;
  printf("AUDIT %s  %s\n", observed ? "PASS" : "FAIL", rule);
}
static void step(int u, int v, int w) {
  uint32_t now = 9000U + beat++ / 20U;
  host_set_tick(now);
  if (u < 0) host_miss_beat();
  else host_note_complete((uint16_t)u, (uint16_t)v, (uint16_t)w, now);
  App_OpenloopDrag_TestRunPwmIsr();
}
static void ready400(void) {
  vw_run_to_idle_ready();
  App_VwProbe_HostSetSegMaxBeats(400U);
  beat = 0;
}
static void arm(const char *line) {
  ready400();
  feed_str_limited(line);
  step(2048,2048,2048);
}
static void endpos(int fresh) {
  for(unsigned i=0;i<400;i++) {
    if (fresh) step(2048,1950,2146);
    else step(-1,0,0);
  }
}
static void zeros(unsigned n) {
  while(n--) step(2048,2048,2048);
}
static void output(const char *tag) {
  const App_VwSegRec_t *p=App_VwProbe_GetSeg(0), *n=App_VwProbe_GetSeg(1);
  printf("%s: en=%u MOE=%u active=%u POS(n=%u,beats=%u..%u) NEG(n=%u,beats=%u..%u)\n",
    tag,(unsigned)s_enable_count,Board_Pwm_GetMoeHw(),App_VwProbe_IsActive(),
    p->n_samples,(unsigned)p->seg_start_beat,(unsigned)p->seg_end_beat,
    n->n_samples,(unsigned)n->seg_start_beat,(unsigned)n->seg_end_beat);
}
int main(void) {
  int rc=regression_main();
  if(rc) return rc;
  arm("VWTEST\r");
  for(unsigned i=0;i<399;i++) step(2048,1950,2146);
  output("healthy +399");
  check(s_enable_count == 1U && Board_Pwm_GetMoeHw(), "healthy at 399 callbacks");
  step(2048,1950,2146);
  output("healthy +400");
  check(s_enable_count == 1U && !Board_Pwm_GetMoeHw(), "off at 400 callbacks");
  zeros(4);
  for(unsigned i=0;i<400;i++) step(2048,2146,1950);
  output("healthy both done");
  check(s_enable_count == 2U && !Board_Pwm_GetMoeHw() && !App_VwProbe_IsActive(), "two healthy segments finish off");
  for(int s=0;s<2;s++) {
    const App_VwSegRec_t *r=App_VwProbe_GetSeg(s);
    printf("sample deltas dir=%d:",(int)r->direction);
    for(unsigned j=0;j<r->n_samples;j++) printf(" %u",(unsigned)(r->samples[j].sample_beat-r->seg_start_beat));
    puts("");
  }
  arm("VWTEST\r");
  host_set_tick(9080U);
  pump(20);
  output("no PWM ISR for 80ms with foreground polling");
  check(!Board_Pwm_GetMoeHw(), "foreground deadline works without PWM callback");
  feed_str_limited("0");
  pump(20);
  output("same condition after UART STOP");
  check(!Board_Pwm_GetMoeHw(), "foreground stop works without PWM callback");
  arm("VWTEST\r");
  endpos(0);
  zeros(4);
  output("no on-phase samples in POS then four valid zeros");
  check(s_enable_count == 1U && !Board_Pwm_GetMoeHw(), "no reverse without on-phase evidence");
  arm("VWTEST\r");
  endpos(1);
  step(2048,0,2048);
  zeros(4);
  output("clip in WAIT then four valid zeros");
  check(s_enable_count == 1U && !Board_Pwm_GetMoeHw(), "clip cancels remainder");
  arm("VWTEST\r");
  endpos(1);
  for(unsigned i=0;i<1100;i++) step(-1,0,0);
  zeros(4);
  output("55ms stale in WAIT then four valid zeros");
  check(s_enable_count == 1U && !Board_Pwm_GetMoeHw(), "stale cancels remainder");
  arm("VWTEST\r");
  endpos(1);
  zeros(3);
  step(2048,2200,1896);
  output("three zeros then rearm beat Iv=+1216mA Iw=-1216mA");
  check(s_enable_count == 1U && !Board_Pwm_GetMoeHw(), "reverse requires zero at commit");
  arm("XVWTEST\r");
  output("unrecognized leading X before test token");
  check(s_enable_count == 0U && !Board_Pwm_GetMoeHw(), "unknown prefix invalidates test line");
  arm("VWTEST\r");
  zeros(20);
  for (unsigned i = 20; i < 400; i++) step(2048,1950,2146);
  const App_VwSegRec_t *positive = App_VwProbe_GetSeg(0);
  unsigned in_plateau = 0;
  for (unsigned i = 0; i < positive->n_samples; i++) {
    if (positive->samples[i].raw_v == 1950 && positive->samples[i].raw_w == 2146) in_plateau++;
  }
  printf("late plateau: fresh for 380 beats, retained=%u/%u\n", in_plateau, positive->n_samples);
  check(in_plateau > 0, "retain evidence in stable excited window");
  ready400();
  uint32_t old_id=0;
  host_latch_oc_v(&old_id);
  host_arm_healthy_default();
  feed_str_limited("VWTEST\r");
  step(2048,2048,2048);
  step(2048,2048,2648);
  App_OcSnapshot_t snap;
  int got_snap = App_OcSnap_TryRead(&snap);
  if(got_snap) {
    printf("OC_V history then VW OC_W: old_id=%u new_id=%u current_stop=%u snap_stop=%u OC_V=%u OC_W=%u MOE=%u\n",
     (unsigned)old_id,(unsigned)snap.record_id,(unsigned)g_app_stop_reason,(unsigned)snap.stop_reason,
     (unsigned)APP_STOP_OC_V,(unsigned)APP_STOP_OC_W,Board_Pwm_GetMoeHw());
  }
  check(got_snap && snap.record_id != old_id && snap.stop_reason == APP_STOP_OC_W, "new trial first OC replaces prior history");
  printf("DIRECTIONAL AUDIT: %u passed, %u failed; existing suite above\n", checks-failures, failures);
  return failures ? 1 : 0;
}
