/* Host-only PR60 closeout cross-check. Reuses the board-current and UART test entry points. */
#define main original_test_main
#include "app_openloop_cmd_test.c"
#undef main

static unsigned failures;
static void verdict(const char *label, int ok)
{
  printf("%s %s\n", ok ? "PASS" : "FAIL", label);
  if (!ok) failures++;
}

static void start_request(void)
{
  vw_run_to_idle_ready();
  App_VwProbe_HostSetSegMaxBeats(400U);
  feed_str_limited("VWTEST\r");
}

static void sample_isr(unsigned ms, unsigned u, unsigned v, unsigned w)
{
  host_note_complete(u, v, w, ms);
  App_OpenloopDrag_TestRunPwmIsr();
}

static void run_interleaved(unsigned tick_phase)
{
  start_request();
  sample_isr(9000,2048,2048,2048);
  for (unsigned beat=1; beat <= 820; beat++) {
    unsigned ms=9000+(tick_phase+beat)/20;
    if (s_moe_hw && s_ccr_v > s_ccr_w) sample_isr(ms,2048,1950,2146);
    else if (s_moe_hw && s_ccr_v < s_ccr_w) sample_isr(ms,2048,2146,1950);
    else sample_isr(ms,2048,2048,2048);
    App_OpenloopDrag_Poll();
  }
  const App_VwSegRec_t *p=App_VwProbe_GetSeg(0), *n=App_VwProbe_GetSeg(1);
  printf("healthy ISR + Poll start phase=%uus en=%u MOE=%u posBeats=%u negBeats=%u samples=%u/%u\n",
    tick_phase*50,(unsigned)s_enable_count,s_moe_hw,(unsigned)(p->seg_end_beat-p->seg_start_beat),
    (unsigned)(n->seg_end_beat-n->seg_start_beat),p->n_samples,n->n_samples);
  verdict("healthy timed pair completes with both directions",s_enable_count==2 && !s_moe_hw && p->n_samples>=2 && n->n_samples>=2);
}

static void pause_then_resume(int already_ran_positive)
{
  start_request();
  unsigned base=9000;
  unsigned expected_en=0;
  if (already_ran_positive) {
    sample_isr(base,2048,2048,2048);
    for (unsigned i=1; i<=400; i++) sample_isr(base+i/20,2048,1950,2146);
    expected_en=1;
    base+=20;
  }
  for (unsigned elapsed=1; elapsed<=60; elapsed++) {
    host_set_tick(base+elapsed);
    App_OpenloopDrag_Poll();
  }
  uint8_t deny=0;
  const unsigned gate=Board_Current_CheckStartSample(s_tick,50U,&deny);
  for (unsigned i=0;i<4;i++) sample_isr(base+60,2048,2048,2048);
  printf("60ms Poll only in %s, before recovery gate=%u deny=%u (STALE=%u), after fresh en=%u MOE=%u\n",
    already_ran_positive?"WAIT_ZERO":"ARM_POS",gate,deny,(unsigned)BOARD_CURRENT_START_DENY_STALE,(unsigned)s_enable_count,s_moe_hw);
  verdict("expiry during trial consumes the request",s_enable_count==expected_en && !s_moe_hw && !App_VwProbe_IsActive());
}

/* Source: powered idle 16237694, reported raw 2043/2045/2051 with these individual offsets. */
static void replay_idle_noise(void)
{
  const float offsets[]={2055.649f,2047.050f,2051.215f};
  start_request();
  sample_isr(9000,2048,2048,2048);
  for (unsigned beat=1; beat<=400; beat++) {
    const int flagged=beat==201;
    const unsigned u=flagged?2043:2056, v=flagged?2045:2047, w=2051;
    host_set_tick(9000+beat/20);
    Board_Current_HostSetLive(u,v,w,offsets[0],offsets[1],offsets[2],
      (u-offsets[0])*0.008f,(v-offsets[1])*0.008f,(w-offsets[2])*0.008f,1U,7U);
    Board_Current_HostPublish(1U);
    App_OpenloopDrag_TestRunPwmIsr();
  }
  for(unsigned i=0; i<4; i++) sample_isr(9020,2048,2048,2048);
  const App_VwSegRec_t *p=App_VwProbe_GetSeg(0);
  const App_VwSampleRec_t *s=&p->samples[1];
  printf("idle replay at slot 2: I_mA=%d/%d/%d; posEnd=%u NO_FLOW=%u enables=%u MOE=%u\n",
    (int)s->i_u_mA,(int)s->i_v_mA,(int)s->i_w_mA,p->end_reason,(unsigned)APP_VW_END_NO_FLOW,(unsigned)s_enable_count,s_moe_hw);
  verdict("idle noise cannot authorize reverse",s_enable_count==1 && !s_moe_hw);
}

int main(void)
{
  run_interleaved(0);
  run_interleaved(10);
  run_interleaved(19);
  pause_then_resume(0);
  pause_then_resume(1);
  replay_idle_noise();
  return failures ? 1 : 0;
}
