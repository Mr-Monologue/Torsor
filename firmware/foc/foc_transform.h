/**
 * @file foc_transform.h
 * @brief Clarke / Park / 逆 Park（硬件无关，标准 C + 数学库）
 *
 * 相序与轴约定（与主机 `foc_transform_test` 一致）：
 * - 三相相序为 U → V → W。
 * - α 与 U 同向；正电角度 θ 从 α 转向 β（右手系，逆时针为正）。
 * - d 轴在电角度 θ 处；q 轴沿正方向超前 d 轴 90°。
 *
 * 单位：
 * - 电流路径：输入 U/V/W、α/β、d/q 均为 [A]。
 * - 电压路径：输入 d/q、输出 α/β 均为 [V]。
 * - 电角度 θ 统一为 [rad]。
 *
 * 幅值不变 Clarke：
 *   α = (2U − V − W) / 3
 *   β = (V − W) / √3
 *
 * Park（c = cos θ，s = sin θ）：
 *   d =  α c + β s
 *   q = −α s + β c
 *
 * 逆 Park：
 *   α = d c − q s
 *   β = d s + q c
 *
 * 输出参数均为指针写出；任一输出指针为空时该次调用不写回。
 */
#ifndef FOC_TRANSFORM_H
#define FOC_TRANSFORM_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 三相电流 → αβ（幅值不变 Clarke）
 * @param i_u     U 相电流 [A]
 * @param i_v     V 相电流 [A]
 * @param i_w     W 相电流 [A]
 * @param i_alpha 输出 α 轴电流 [A]
 * @param i_beta  输出 β 轴电流 [A]
 */
void Foc_Clarke(float i_u, float i_v, float i_w, float *i_alpha, float *i_beta);

/**
 * @brief αβ 电流 → dq（Park）
 * @param i_alpha α 轴电流 [A]
 * @param i_beta  β 轴电流 [A]
 * @param theta_rad 电角度 θ [rad]
 * @param i_d     输出 d 轴电流 [A]
 * @param i_q     输出 q 轴电流 [A]
 */
void Foc_Park(float i_alpha, float i_beta, float theta_rad,
              float *i_d, float *i_q);

/**
 * @brief dq 电压 → αβ（逆 Park）
 * @param v_d     d 轴电压 [V]
 * @param v_q     q 轴电压 [V]
 * @param theta_rad 电角度 θ [rad]
 * @param v_alpha 输出 α 轴电压 [V]
 * @param v_beta  输出 β 轴电压 [V]
 */
void Foc_InvPark(float v_d, float v_q, float theta_rad,
                 float *v_alpha, float *v_beta);

#ifdef __cplusplus
}
#endif

#endif /* FOC_TRANSFORM_H */
