/* Exercise a complete UART command with the production segment settings. */
#define main original_command_suite_main
#include "app_openloop_cmd_test.c"
#undef main

enum { normal_beats = 320, cutoff_beats = 400, samples_per_direction = 4 };

static int segment_samples_ok(const App_VwSegRec_t *seg, int direction)
{
  if (seg->direction != direction || seg->n_samples != samples_per_direction)
    return 0;

  uint32_t previous_beat = seg->seg_start_beat;
  for (unsigned i = 0; i < seg->n_samples; i++) {
    const App_VwSampleRec_t *sample = &seg->samples[i];
    if (!sample->upd || !sample->cal || sample->jeoc != 7U ||
        sample->sample_beat <= previous_beat || sample->sample_beat > seg->seg_end_beat ||
        sample->raw_u != 2048U || sample->raw_v != (direction > 0 ? 1950U : 2146U) ||
        sample->raw_w != (direction > 0 ? 2146U : 1950U))
      return 0;
    previous_beat = sample->sample_beat;
  }
  return 1;
}

int main(void)
{
  unsigned on_beats[2] = {0, 0};
  host_set_tick(9000U);
  App_OpenloopDrag_Init();
  host_arm_healthy_default();
  Board_UartRx_HostSetCap(1);
  Board_Console_HostSetTxBudget(0xFFFF);
  host_reset_counters();
  feed_str_limited("VWTEST\r");

  for (unsigned beat = 0; beat < 2U * cutoff_beats + 40U; beat++) {
    unsigned v = 2048U, w = 2048U;
    if (s_moe_hw && s_ccr_v > s_ccr_w) { v = 1950U; w = 2146U; }
    if (s_moe_hw && s_ccr_v < s_ccr_w) { v = 2146U; w = 1950U; }
    host_note_complete(2048U, v, w, 9000U + beat / 20U);
    App_OpenloopDrag_TestRunPwmIsr();
    App_OpenloopDrag_Poll();
    if (s_moe_hw) {
      if (s_enable_count < 1U || s_enable_count > 2U) return 1;
      on_beats[s_enable_count - 1U]++;
    }
  }

  const App_VwSegRec_t *pos = App_VwProbe_GetSeg(0);
  const App_VwSegRec_t *neg = App_VwProbe_GetSeg(1);
  printf("20 kHz default: MOE high on %u/%u beats (want 320/320), samples %u/%u, enables %u, final MOE %u\n",
         on_beats[0], on_beats[1], pos->n_samples, neg->n_samples,
         (unsigned)s_enable_count, (unsigned)s_moe_hw);
  int ok = APP_CFG_PWM_HZ == 20000U && APP_CFG_VW_SEG_MAX_BEATS == cutoff_beats &&
           s_enable_count == 2U && !s_moe_hw && !App_VwProbe_IsActive() &&
           on_beats[0] == normal_beats && on_beats[1] == normal_beats &&
           pos->trial_id == neg->trial_id && App_VwProbe_HasResult() &&
           segment_samples_ok(pos, 1) && segment_samples_ok(neg, -1);
  return ok ? 0 : 1;
}
