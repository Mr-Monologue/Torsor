/**
 * @file foc_svpwm.c
 * @brief 基于 min-max 注入的 SVPWM（与七段式 SVPWM 等效，便于 FOC 复用）
 */

#include "foc_svpwm.h"

static float Foc_Clampf(float x, float lo, float hi)
{
  if (x < lo)
  {
    return lo;
  }
  if (x > hi)
  {
    return hi;
  }
  return x;
}

void Foc_Svpwm_Run(float v_alpha, float v_beta, float v_dc,
                   float *duty_u, float *duty_v, float *duty_w)
{
  float va;
  float vb;
  float vc;
  float vmax;
  float vmin;
  float voff;
  float inv_vdc;

  if ((duty_u == 0) || (duty_v == 0) || (duty_w == 0))
  {
    return;
  }

  if (v_dc < 1.0e-3f)
  {
    *duty_u = 0.5f;
    *duty_v = 0.5f;
    *duty_w = 0.5f;
    return;
  }

  /* 逆 Clarke：αβ → 三相相电压 */
  va = v_alpha;
  vb = (-0.5f * v_alpha) + (0.86602540378f * v_beta);
  vc = (-0.5f * v_alpha) - (0.86602540378f * v_beta);

  vmax = va;
  vmin = va;
  if (vb > vmax)
  {
    vmax = vb;
  }
  if (vc > vmax)
  {
    vmax = vc;
  }
  if (vb < vmin)
  {
    vmin = vb;
  }
  if (vc < vmin)
  {
    vmin = vc;
  }

  voff = 0.5f * (vmax + vmin);
  inv_vdc = 1.0f / v_dc;

  *duty_u = Foc_Clampf(((va - voff) * inv_vdc) + 0.5f, 0.0f, 1.0f);
  *duty_v = Foc_Clampf(((vb - voff) * inv_vdc) + 0.5f, 0.0f, 1.0f);
  *duty_w = Foc_Clampf(((vc - voff) * inv_vdc) + 0.5f, 0.0f, 1.0f);
}
