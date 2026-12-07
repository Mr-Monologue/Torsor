/* Runs board_deadline.c's target branch against a HAL/register test double.
 * The model delivers an update only when UIF and update IRQ enable are set.
 * Nothing here models CPU cycles, preemption latency, or a physical PWM edge. */
#include "board_deadline.h"
#include "tim.h"
#include <assert.h>
#include <stdio.h>

TIM_TypeDef test_tim6 = { .ARR = 189, .PSC = 16999 };
TIM_HandleTypeDef htim6 = { .Instance = TIM6 };
static unsigned running, update_enabled, reject_start;
static unsigned pos_calls, neg_calls;

HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *timer)
{
    assert(timer == &htim6 && !running);
    assert(TIM6->CNT == 0 && !(TIM6->SR & TIM_FLAG_UPDATE));
    assert(TIM6->PSC == 16999 && TIM6->ARR == 189);
    if (reject_start) return HAL_ERROR;
    running = update_enabled = 1;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_TIM_Base_Stop_IT(TIM_HandleTypeDef *timer)
{
    assert(timer == &htim6);
    running = update_enabled = 0;
    return HAL_OK;
}

static void update_irq(void)
{
    if (update_enabled && (TIM6->SR & TIM_FLAG_UPDATE)) {
        __HAL_TIM_CLEAR_FLAG(&htim6, TIM_FLAG_UPDATE);
        HAL_TIM_PeriodElapsedCallback(&htim6);
    }
}

static void positive(void) { ++pos_calls; }
static void negative(void) { ++neg_calls; }

int main(void)
{
    Board_Deadline_Init();
    assert(Board_Deadline_IsConfigured() && !Board_Deadline_IsArmed() && !running);
    TIM6->SR = TIM_FLAG_UPDATE;
    TIM6->CNT = 173;
    Board_Deadline_ArmMs(20, positive);
    assert(Board_Deadline_IsArmed() && running && update_enabled);
    update_irq();
    assert(!pos_calls);

    /* Healthy first segment cancels, even if an update is pending. */
    TIM6->SR = TIM_FLAG_UPDATE;
    Board_Deadline_Cancel();
    assert(!running && !Board_Deadline_IsArmed() && !(TIM6->SR & TIM_FLAG_UPDATE));
    TIM6->CNT = 159;
    Board_Deadline_ArmMs(20, negative);
    update_irq(); /* stale NVIC entry with no current update flag */
    TIM_TypeDef other = {0};
    TIM_HandleTypeDef other_handle = { .Instance = &other };
    HAL_TIM_PeriodElapsedCallback(&other_handle);
    assert(Board_Deadline_IsArmed() && running && !pos_calls && !neg_calls);

    running = 0; /* OPM expires even if TIM1 and the foreground are silent */
    TIM6->SR = TIM_FLAG_UPDATE;
    update_irq();
    update_irq();
    assert(!pos_calls && neg_calls == 1 && !update_enabled && !Board_Deadline_IsArmed());

    reject_start = 1;
    Board_Deadline_ArmMs(20, positive);
    update_irq();
    assert(!Board_Deadline_IsArmed() && !running && !update_enabled && !pos_calls);

    puts("TIM6 target adapter / HAL double: arm, cancel, rearm, stale IRQ, "
         "wrong timer, one-shot delivery, and start error passed; PSC=16999 ARR=189");
    return 0;
}
