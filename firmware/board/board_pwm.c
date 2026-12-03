/**
 * @file board_pwm.c
 * @brief TIM1 板级 PWM 运行时适配（静态参数由 CubeMX 生成）
 *
 * 本文件只做：通道启动、清/置 MOE、写 CCR、挂接更新中断回调。
 * 死区 / OSSI / OSSR / AOE / RCR 等静态项不在此覆盖。
 */

#include "board_pwm.h"

#include "tim.h"

static Board_PwmIsrFn s_isr_cb;
static uint8_t s_moe_on;

static uint32_t Board_Pwm_DutyToCcr(float duty, uint32_t arr)
{
  float d = duty;
  uint32_t ccr;

  if (d < 0.0f)
  {
    d = 0.0f;
  }
  else if (d > 1.0f)
  {
    d = 1.0f;
  }

  ccr = (uint32_t)(d * (float)arr + 0.5f);
  if (ccr > arr)
  {
    ccr = arr;
  }
  return ccr;
}

static void Board_Pwm_ApplySafetyCompare(void)
{
  uint32_t arr = __HAL_TIM_GET_AUTORELOAD(&htim1);
  uint32_t mid = arr / 2U;

  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, mid);
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_2, mid);
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_3, mid);
}

void Board_Pwm_Init(Board_PwmIsrFn isr_cb)
{
  s_isr_cb = isr_cb;
  s_moe_on = 0U;

  Board_Pwm_ApplySafetyCompare();
  __HAL_TIM_MOE_DISABLE_UNCONDITIONALLY(&htim1);

  /*
   * 直接置 CCER 使能主/互补比较输出，避免 HAL_TIM_PWM_Start /
   * HAL_TIMEx_PWMN_Start 内部的 __HAL_TIM_MOE_ENABLE。
   */
  TIM_CCxChannelCmd(htim1.Instance, TIM_CHANNEL_1, TIM_CCx_ENABLE);
  TIM_CCxChannelCmd(htim1.Instance, TIM_CHANNEL_2, TIM_CCx_ENABLE);
  TIM_CCxChannelCmd(htim1.Instance, TIM_CHANNEL_3, TIM_CCx_ENABLE);
  htim1.Instance->CCER |= (TIM_CCER_CC1NE | TIM_CCER_CC2NE | TIM_CCER_CC3NE);

  __HAL_TIM_MOE_DISABLE_UNCONDITIONALLY(&htim1);
  s_moe_on = 0U;
  Board_Pwm_ApplySafetyCompare();

  HAL_NVIC_SetPriority(TIM1_UP_TIM16_IRQn, 1, 0);
  HAL_NVIC_EnableIRQ(TIM1_UP_TIM16_IRQn);
  __HAL_TIM_ENABLE_IT(&htim1, TIM_IT_UPDATE);

  if (HAL_TIM_Base_Start(&htim1) != HAL_OK)
  {
    Error_Handler();
  }

  __HAL_TIM_MOE_DISABLE_UNCONDITIONALLY(&htim1);
  s_moe_on = 0U;
}

void Board_Pwm_EnableOutput(void)
{
  __HAL_TIM_MOE_ENABLE(&htim1);
  s_moe_on = 1U;
}

void Board_Pwm_ClearMoe(void)
{
  __HAL_TIM_MOE_DISABLE_UNCONDITIONALLY(&htim1);
  s_moe_on = 0U;
}

void Board_Pwm_DisableOutput(void)
{
  Board_Pwm_ClearMoe();
  Board_Pwm_ApplySafetyCompare();
}

uint8_t Board_Pwm_IsOutputEnabled(void)
{
  return s_moe_on;
}

void Board_Pwm_SetDutyUVW(float duty_u, float duty_v, float duty_w)
{
  uint32_t arr = __HAL_TIM_GET_AUTORELOAD(&htim1);

  /* 板级映射：U→CH3，V→CH2，W→CH1 */
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_3, Board_Pwm_DutyToCcr(duty_u, arr));
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_2, Board_Pwm_DutyToCcr(duty_v, arr));
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, Board_Pwm_DutyToCcr(duty_w, arr));
}

uint32_t Board_Pwm_GetArr(void)
{
  return __HAL_TIM_GET_AUTORELOAD(&htim1);
}

void Board_Pwm_GetCcrUVW(uint32_t *ccr_u, uint32_t *ccr_v, uint32_t *ccr_w)
{
  if (ccr_u != 0)
  {
    *ccr_u = __HAL_TIM_GET_COMPARE(&htim1, TIM_CHANNEL_3);
  }
  if (ccr_v != 0)
  {
    *ccr_v = __HAL_TIM_GET_COMPARE(&htim1, TIM_CHANNEL_2);
  }
  if (ccr_w != 0)
  {
    *ccr_w = __HAL_TIM_GET_COMPARE(&htim1, TIM_CHANNEL_1);
  }
}

uint8_t Board_Pwm_GetMoeHw(void)
{
  return ((htim1.Instance->BDTR & TIM_BDTR_MOE) != 0U) ? 1U : 0U;
}

void Board_Pwm_OnTim1UpdateIrq(void)
{
  if (__HAL_TIM_GET_FLAG(&htim1, TIM_FLAG_UPDATE) != 0U)
  {
    if (__HAL_TIM_GET_IT_SOURCE(&htim1, TIM_IT_UPDATE) != 0U)
    {
      __HAL_TIM_CLEAR_FLAG(&htim1, TIM_FLAG_UPDATE);
      if (s_isr_cb != 0)
      {
        s_isr_cb();
      }
    }
  }
}
