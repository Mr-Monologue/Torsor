/**
 * @file foc_openloop.c
 * @brief 开环电角度积分与 αβ 电压生成
 */

#include "foc_openloop.h"

#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define FOC_TWO_PI (2.0f * (float)M_PI)

void Foc_Openloop_Init(Foc_Openloop_t *ol, float ts_s)
{
  if (ol == 0)
  {
    return;
  }

  ol->theta_rad = 0.0f;
  ol->freq_hz = 0.0f;
  ol->v_mag = 0.0f;
  ol->ts_s = (ts_s > 0.0f) ? ts_s : (1.0f / 20000.0f);
  ol->v_alpha = 0.0f;
  ol->v_beta = 0.0f;
}

void Foc_Openloop_SetFixed(Foc_Openloop_t *ol, float theta_rad, float v_mag)
{
  if (ol == 0)
  {
    return;
  }

  ol->theta_rad = theta_rad;
  ol->freq_hz = 0.0f;
  ol->v_mag = v_mag;
  ol->v_alpha = v_mag * cosf(theta_rad);
  ol->v_beta = v_mag * sinf(theta_rad);
}

void Foc_Openloop_SetCommand(Foc_Openloop_t *ol, float freq_hz, float v_mag)
{
  if (ol == 0)
  {
    return;
  }

  ol->freq_hz = freq_hz;
  ol->v_mag = v_mag;
}

void Foc_Openloop_Step(Foc_Openloop_t *ol)
{
  if (ol == 0)
  {
    return;
  }

  ol->theta_rad += FOC_TWO_PI * ol->freq_hz * ol->ts_s;
  if (ol->theta_rad >= FOC_TWO_PI)
  {
    ol->theta_rad -= FOC_TWO_PI;
  }
  else if (ol->theta_rad < 0.0f)
  {
    ol->theta_rad += FOC_TWO_PI;
  }

  ol->v_alpha = ol->v_mag * cosf(ol->theta_rad);
  ol->v_beta = ol->v_mag * sinf(ol->theta_rad);
}
