/**
 * @file foc_svpwm.h
 * @brief 可复用 SVPWM（开环/闭环共用）
 */
#ifndef FOC_SVPWM_H
#define FOC_SVPWM_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 由 αβ 电压与母线电压计算三相占空比
 * @param v_alpha  α 轴电压 [V]
 * @param v_beta   β 轴电压 [V]
 * @param v_dc     母线电压 [V]，须 > 0
 * @param duty_u   输出 U 相占空比 [0, 1]
 * @param duty_v   输出 V 相占空比 [0, 1]
 * @param duty_w   输出 W 相占空比 [0, 1]
 */
void Foc_Svpwm_Run(float v_alpha, float v_beta, float v_dc,
                   float *duty_u, float *duty_v, float *duty_w);

#ifdef __cplusplus
}
#endif

#endif /* FOC_SVPWM_H */
