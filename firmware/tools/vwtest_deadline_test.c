/* Deliver the independent timer while TIM1 and Poll make no progress.
 * Linker wrappers pause the last positive callback at observable board calls. */
#define main existing_command_suite_main
#include "app_openloop_cmd_test.c"
#undef main
#include "board_deadline.h"

enum { start_ms = 9000, deadline_ms = 20, default_beats = 320 };
enum pause_point { NO_PAUSE, AT_VECTOR_WRITE, BEFORE_MOE_CLEAR };
static enum pause_point pause_at;
static unsigned timer_deliveries;
static unsigned moe_at_deadline;

static void deliver_deadline(void)
{
    pause_at = NO_PAUSE;  /* The cutoff itself can call the wrapped board functions. */
    host_set_tick(start_ms + deadline_ms);
    Board_Deadline_HostOnTick(s_tick);
    timer_deliveries++;
    moe_at_deadline = Board_Pwm_GetMoeHw();
}

void __real_Board_Pwm_SetDutyUVW(float u, float v, float w);
void __wrap_Board_Pwm_SetDutyUVW(float u, float v, float w)
{
    __real_Board_Pwm_SetDutyUVW(u, v, w);
    if (pause_at == AT_VECTOR_WRITE && v > w && Board_Pwm_GetMoeHw()) {
        deliver_deadline();
    }
}

void __real_Board_Pwm_ClearMoe(void);
void __wrap_Board_Pwm_ClearMoe(void)
{
    if (pause_at == BEFORE_MOE_CLEAR && Board_Pwm_GetMoeHw()) {
        deliver_deadline();
    }
    __real_Board_Pwm_ClearMoe();
}

static void begin_positive(unsigned override_beats)
{
    pause_at = NO_PAUSE;
    timer_deliveries = 0U;
    moe_at_deadline = 0U;
    host_set_tick(start_ms);
    App_OpenloopDrag_Init();
    host_arm_healthy_default();
    host_reset_counters();
    Board_UartRx_HostSetCap(1);
    Board_Console_HostSetTxBudget(0xFFFF);
    if (override_beats) {
        App_VwProbe_HostSetSegMaxBeats(override_beats);
    }
    feed_str_limited("VWTEST\r");
    host_note_complete(2048, 2048, 2048, start_ms);
    App_OpenloopDrag_TestRunPwmIsr();
}

static int cutoff_without_callbacks(unsigned override_beats)
{
    begin_positive(override_beats);
    unsigned started = s_enable_count == 1U && Board_Pwm_GetMoeHw();
    deliver_deadline();
    printf("no TIM1/Poll, segment=%u beats: started=%u MOE@20ms=%u active=%u\n",
           override_beats ? override_beats : default_beats, started, moe_at_deadline,
           App_VwProbe_IsActive());
    return started && !moe_at_deadline && !App_VwProbe_IsActive();
}

static int cutoff_during_last_beat(enum pause_point point)
{
    begin_positive(0U);
    for (unsigned beat = 1; beat <= default_beats; beat++) {
        if (beat == default_beats) pause_at = point;
        host_note_complete(2048, 1950, 2146, start_ms + beat / 20U);
        App_OpenloopDrag_TestRunPwmIsr();
    }
    /* Resume TIM1 with fresh zero current and no new command. */
    for (unsigned beat = 0; beat < 8U; beat++) {
        host_note_complete(2048, 2048, 2048, start_ms + deadline_ms + 1U);
        App_OpenloopDrag_TestRunPwmIsr();
        App_OpenloopDrag_Poll();
    }
    unsigned reason = App_VwProbe_GetSeg(0)->end_reason;
    printf("pause %s: deliveries=%u MOE@20ms=%u, after recovery en=%u MOE=%u "
           "positive_reason=%u (MAX=%u STALL_TO=%u)\n",
           point == AT_VECTOR_WRITE ? "at final vector" : "before normal clear",
           timer_deliveries, moe_at_deadline, (unsigned)s_enable_count,
           Board_Pwm_GetMoeHw(), reason, APP_VW_END_MAX_BEATS, APP_VW_END_STALL_TIMEOUT);
    return timer_deliveries == 1U && !moe_at_deadline && s_enable_count == 1U
           && !Board_Pwm_GetMoeHw() && !App_VwProbe_IsActive()
           && reason == APP_VW_END_STALL_TIMEOUT;
}

int main(void)
{
    int normal = cutoff_without_callbacks(0U);
    int boundary = cutoff_without_callbacks(400U);
    int vector = cutoff_during_last_beat(AT_VECTOR_WRITE);
    int clear = cutoff_during_last_beat(BEFORE_MOE_CLEAR);
    return normal && boundary && vector && clear ? 0 : 1;
}
