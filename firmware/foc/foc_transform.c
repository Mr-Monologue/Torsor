/**
 * @file foc_transform.c
 * @brief Clarke / Park / 逆 Park 实现（独立于 STM32 HAL）
 */

#include "foc_transform.h"

#include <math.h>

#ifndef M_SQRT1_3
#define M_SQRT1_3 0.57735026919f /* 1/√3 */
#endif

void Foc_Clarke(float i_u, float i_v, float i_w, float *i_alpha, float *i_beta)
{
  if ((i_alpha == 0) || (i_beta == 0))
  {
    return;
  }

  *i_alpha = ((2.0f * i_u) - i_v - i_w) * (1.0f / 3.0f);
  *i_beta = (i_v - i_w) * M_SQRT1_3;
}

void Foc_Park(float i_alpha, float i_beta, float theta_rad,
              float *i_d, float *i_q)
{
  float c;
  float s;

  if ((i_d == 0) || (i_q == 0))
  {
    return;
  }

  c = cosf(theta_rad);
  s = sinf(theta_rad);
  *i_d = (i_alpha * c) + (i_beta * s);
  *i_q = (-i_alpha * s) + (i_beta * c);
}

void Foc_InvPark(float v_d, float v_q, float theta_rad,
                 float *v_alpha, float *v_beta)
{
  float c;
  float s;

  if ((v_alpha == 0) || (v_beta == 0))
  {
    return;
  }

  c = cosf(theta_rad);
  s = sinf(theta_rad);
  *v_alpha = (v_d * c) - (v_q * s);
  *v_beta = (v_d * s) + (v_q * c);
}
