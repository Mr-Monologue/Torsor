/**
 * @file board_encoder.c
 * @brief TIM3 编码器接口：16 位 CNT → 有符号累计 counts
 */

#include "board_encoder.h"

#include <string.h>

#if !defined(BOARD_ENCODER_HOST_TEST)
#include "tim.h"
#endif

static uint8_t s_running;     /* 1=Encoder_Start 成功 */
static uint8_t s_have_zero;   /* 1=已建立零点 */
static uint16_t s_last_cnt;
static int64_t s_total;
static uint16_t s_cnt;

#if defined(BOARD_ENCODER_HOST_TEST)
static uint8_t s_host_force_start_fail;
static uint16_t s_host_cnt;
static uint32_t s_host_start_count;
static uint32_t s_host_poll_count;

static uint16_t Board_Encoder_ReadCnt(void)
{
  return s_host_cnt;
}

static uint8_t Board_Encoder_StartHw(void)
{
  s_host_start_count++;
  if (s_host_force_start_fail != 0U)
  {
    return 0U;
  }
  return 1U;
}
#else
static uint16_t Board_Encoder_ReadCnt(void)
{
  return (uint16_t)(__HAL_TIM_GET_COUNTER(&htim3) & 0xFFFFU);
}

static uint8_t Board_Encoder_StartHw(void)
{
  if (HAL_TIM_Encoder_Start(&htim3, TIM_CHANNEL_ALL) != HAL_OK)
  {
    return 0U;
  }
  return 1U;
}
#endif

void Board_Encoder_Init(void)
{
  s_running = 0U;
  s_have_zero = 0U;
  s_last_cnt = 0U;
  s_total = 0;
  s_cnt = 0U;

  if (Board_Encoder_StartHw() != 0U)
  {
    s_running = 1U;
    /* 立即读一次建立零点，避免首拍 Poll 前查询无有效值 */
    s_cnt = Board_Encoder_ReadCnt();
    s_last_cnt = s_cnt;
    s_total = 0;
    s_have_zero = 1U;
  }
}

void Board_Encoder_Poll(void)
{
  uint16_t cnt;
  int16_t delta;

#if defined(BOARD_ENCODER_HOST_TEST)
  s_host_poll_count++;
#endif

  if (s_running == 0U)
  {
    return;
  }

  cnt = Board_Encoder_ReadCnt();
  if (s_have_zero == 0U)
  {
    s_cnt = cnt;
    s_last_cnt = cnt;
    s_total = 0;
    s_have_zero = 1U;
    return;
  }

  /* 有符号 16 位差分：跨 0/65535 自然回绕；半量程时方向歧义 */
  delta = (int16_t)(cnt - s_last_cnt);
  s_total += (int64_t)delta;
  s_last_cnt = cnt;
  s_cnt = cnt;
}

void Board_Encoder_Copy(Board_EncoderSample_t *out)
{
  if (out == 0)
  {
    return;
  }
  out->cnt = s_cnt;
  out->total = s_total;
  out->valid = (s_running != 0U && s_have_zero != 0U) ? 1U : 0U;
}

#if defined(BOARD_ENCODER_HOST_TEST)
void Board_Encoder_HostSetCnt(uint16_t cnt)
{
  s_host_cnt = cnt;
}

void Board_Encoder_HostForceStartFail(uint8_t enable)
{
  s_host_force_start_fail = (enable != 0U) ? 1U : 0U;
}

uint32_t Board_Encoder_HostStartCount(void)
{
  return s_host_start_count;
}

uint32_t Board_Encoder_HostPollCount(void)
{
  return s_host_poll_count;
}
#endif
