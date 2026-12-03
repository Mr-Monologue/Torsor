/**
 * @file foc_transform_test.c
 * @brief Host checks for the U/V/W and d/q conventions and the SVPWM interface.
 */
#include "foc_svpwm.h"
#include "foc_transform.h"

#include <math.h>
#include <stdio.h>

static unsigned checks;
static unsigned failures;

static void expect_value(const char *test, const char *component, float actual, float expected)
{
  ++checks;
  if (!isfinite(actual) || fabsf(actual - expected) > 1.0e-5f)
  {
    ++failures;
    printf("FAIL %s %s: got %.9g, expected %.9g\n", test, component, actual, expected);
  }
}

static void check_phase_currents(const char *test, float u, float v, float w,
                                 float alpha_expected, float beta_expected)
{
  float alpha = NAN, beta = NAN, d = NAN, q = NAN;
  Foc_Clarke(u, v, w, &alpha, &beta);
  expect_value(test, "alpha [A]", alpha, alpha_expected);
  expect_value(test, "beta [A]", beta, beta_expected);
  Foc_Park(alpha, beta, 0.0f, &d, &q);
  expect_value(test, "d at 0 rad [A]", d, alpha_expected);
  expect_value(test, "q at 0 rad [A]", q, beta_expected);
}

static void check_rotation(void)
{
  const float half_pi = 1.57079632679f;
  const float theta = 0.927295218f; /* cos(theta) = 3/5, sin(theta) = 4/5 */
  float d = NAN, q = NAN, alpha = NAN, beta = NAN;
  Foc_Park(1.0f, 0.0f, half_pi, &d, &q);
  expect_value("positive quarter turn", "d [A]", d, 0.0f);
  expect_value("positive quarter turn", "q [A]", q, -1.0f);
  Foc_Park(1.0f, 2.0f, theta, &d, &q);
  expect_value("oblique axes", "d [A]", d, 2.2f);
  expect_value("oblique axes", "q [A]", q, 0.4f);
  Foc_InvPark(1.0f, 2.0f, theta, &alpha, &beta);
  expect_value("oblique voltage", "alpha [V]", alpha, -1.0f);
  expect_value("oblique voltage", "beta [V]", beta, 2.0f);
  Foc_InvPark(1.0f, 0.0f, -half_pi, &alpha, &beta);
  expect_value("negative quarter turn", "alpha [V]", alpha, 0.0f);
  expect_value("negative quarter turn", "beta [V]", beta, -1.0f);
}

static void check_modulation(const char *test, float vd, float vq, float theta,
                             float alpha_expected, float beta_expected,
                             float u_expected, float v_expected, float w_expected)
{
  float alpha = NAN, beta = NAN, u = NAN, v = NAN, w = NAN;
  Foc_InvPark(vd, vq, theta, &alpha, &beta);
  expect_value(test, "alpha [V]", alpha, alpha_expected);
  expect_value(test, "beta [V]", beta, beta_expected);
  Foc_Svpwm_Run(alpha, beta, 24.0f, &u, &v, &w);
  expect_value(test, "U duty", u, u_expected);
  expect_value(test, "V duty", v, v_expected);
  expect_value(test, "W duty", w, w_expected);
}

int main(void)
{
  const float sqrt3_over_2 = 0.86602540378f;
  check_phase_currents("+U", 1.0f, -0.5f, -0.5f, 1.0f, 0.0f);
  check_phase_currents("+V -W", 0.0f, sqrt3_over_2, -sqrt3_over_2, 0.0f, 1.0f);
  check_phase_currents("-V +W", 0.0f, -sqrt3_over_2, sqrt3_over_2, 0.0f, -1.0f);
  check_phase_currents("common mode", 1.0f, 1.0f, 1.0f, 0.0f, 0.0f);
  check_rotation();
  check_modulation("ALIGN example", 0.25f, 0.0f, 0.0f, 0.25f, 0.0f,
                   0.5078125f, 0.4921875f, 0.4921875f);
  check_modulation("+q voltage", 0.0f, 0.25f, 0.0f, 0.0f, 0.25f,
                   0.5f, 0.509021098f, 0.490978902f);
  printf("FOC transform: %u/%u checks passed\n", checks - failures, checks);
  return failures != 0U;
}
