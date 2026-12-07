/**
 * @file board_deadline.c
 * @brief VW 硬截止：CubeMX TIM6（板）/ 软件模型（主机）/ 强制未配置
 *
 * 板级复用 MX_TIM6_Init 的 PSC/ARR/OPM/NVIC，不改写 ARR，不手写时钟/NVIC/IRQ 入口。
 * 装载：清 UIF → CNT=0 → Start_IT；取消与更新回调忽略旧中断。
 */

#include "board_deadline.h"

#if defined(BOARD_DEADLINE_UNCONFIGURED)

void Board_Deadline_Init(void)
{
}

uint8_t Board_Deadline_IsConfigured(void)
{
  return 0U;
}

void Board_Deadline_Cancel(void)
{
}

void Board_Deadline_ArmMs(uint32_t delay_ms, Board_DeadlineFn cb)
{
  (void)delay_ms;
  (void)cb;
}

uint8_t Board_Deadline_IsArmed(void)
{
  return 0U;
}

#elif defined(APP_OPENLOOP_TEST)

#include "app_config.h"

static Board_DeadlineFn s_cb;
static uint8_t s_armed;
static uint32_t s_arm_ms;
static uint32_t s_need_periods;
static uint32_t s_pwm_periods;

static void deadline_fire(void)
{
  Board_DeadlineFn cb;
  if (s_armed == 0U)
  {
    return;
  }
  s_armed = 0U;
  cb = s_cb;
  s_cb = 0;
  if (cb != 0)
  {
    cb();
  }
}

static void deadline_eval(uint32_t now_ms)
{
  uint32_t wall_periods;
  uint32_t quant;

  if (s_armed == 0U)
  {
    return;
  }
  if (s_pwm_periods > s_need_periods)
  {
    deadline_fire();
    return;
  }
  wall_periods = (now_ms - s_arm_ms) * (APP_CFG_PWM_HZ / 1000U);
  if (wall_periods < s_need_periods)
  {
    return;
  }
  quant = APP_CFG_PWM_HZ / 1000U;
  if ((wall_periods - s_pwm_periods) >= quant)
  {
    deadline_fire();
  }
}

void Board_Deadline_Init(void)
{
  s_cb = 0;
  s_armed = 0U;
  s_arm_ms = 0U;
  s_need_periods = 0U;
  s_pwm_periods = 0U;
}

uint8_t Board_Deadline_IsConfigured(void)
{
  return 1U;
}

void Board_Deadline_Cancel(void)
{
  s_armed = 0U;
  s_cb = 0;
  s_need_periods = 0U;
  s_pwm_periods = 0U;
}

void Board_Deadline_ArmMs(uint32_t delay_ms, Board_DeadlineFn cb)
{
  extern uint32_t HAL_GetTick(void);
  Board_Deadline_Cancel();
  if ((delay_ms == 0U) || (cb == 0))
  {
    return;
  }
  s_cb = cb;
  s_armed = 1U;
  s_arm_ms = HAL_GetTick();
  s_need_periods = delay_ms * (APP_CFG_PWM_HZ / 1000U);
  if (s_need_periods == 0U)
  {
    s_need_periods = 1U;
  }
  s_pwm_periods = 0U;
}

uint8_t Board_Deadline_IsArmed(void)
{
  return s_armed;
}

void Board_Deadline_HostOnPwmPeriod(void)
{
  extern uint32_t HAL_GetTick(void);
  extern uint8_t Board_Pwm_GetMoeHw(void);
  if (s_armed == 0U)
  {
    return;
  }
  if ((Board_Pwm_GetMoeHw() != 0U) && (s_pwm_periods < 0xFFFFFFFFu))
  {
    s_pwm_periods++;
  }
  deadline_eval(HAL_GetTick());
}

void Board_Deadline_HostOnTick(uint32_t now_ms)
{
  deadline_eval(now_ms);
}

#else /* 板级：CubeMX htim6 */

#include "tim.h"

static Board_DeadlineFn s_cb;
static uint8_t s_armed;

static void deadline_hw_stop(void)
{
  (void)HAL_TIM_Base_Stop_IT(&htim6);
  __HAL_TIM_CLEAR_FLAG(&htim6, TIM_FLAG_UPDATE);
}

void Board_Deadline_Init(void)
{
  s_cb = 0;
  s_armed = 0U;
  deadline_hw_stop();
}

uint8_t Board_Deadline_IsConfigured(void)
{
  return (htim6.Instance == TIM6) ? 1U : 0U;
}

void Board_Deadline_Cancel(void)
{
  s_armed = 0U;
  s_cb = 0;
  deadline_hw_stop();
}

void Board_Deadline_ArmMs(uint32_t delay_ms, Board_DeadlineFn cb)
{
  /* delay_ms 表达应用通电上限（APP_CFG_VW_HARD_CUTOFF_MS）；ARR 保持 CubeMX 生成值 */
  Board_Deadline_Cancel();
  if ((delay_ms == 0U) || (cb == 0))
  {
    return;
  }

  s_cb = cb;
  s_armed = 1U;

  __HAL_TIM_CLEAR_FLAG(&htim6, TIM_FLAG_UPDATE);
  __HAL_TIM_SET_COUNTER(&htim6, 0U);

  if (HAL_TIM_Base_Start_IT(&htim6) != HAL_OK)
  {
    s_armed = 0U;
    s_cb = 0;
    deadline_hw_stop();
  }
}

uint8_t Board_Deadline_IsArmed(void)
{
  return s_armed;
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  Board_DeadlineFn cb;

  if ((htim == 0) || (htim->Instance != TIM6))
  {
    return;
  }

  /* 取消后残留更新：只保底停表，不改应用原因、不回调 */
  if (s_armed == 0U)
  {
    deadline_hw_stop();
    return;
  }

  s_armed = 0U;
  cb = s_cb;
  s_cb = 0;
  deadline_hw_stop();
  if (cb != 0)
  {
    cb();
  }
}

#endif
