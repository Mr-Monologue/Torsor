/**
 * @file foc_openloop.h
 * @brief 开环电角度生成：电频率 [Hz] + 电压幅值 [V]
 */
#ifndef FOC_OPENLOOP_H
#define FOC_OPENLOOP_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
  float theta_rad;   /* 电角度 [rad] */
  float freq_hz;     /* 当前电频率指令 [Hz] */
  float v_mag;       /* 电压矢量幅值 [V] */
  float ts_s;        /* 控制周期 [s] */
  float v_alpha;     /* 最近一次 α 电压 [V] */
  float v_beta;      /* 最近一次 β 电压 [V] */
} Foc_Openloop_t;

void Foc_Openloop_Init(Foc_Openloop_t *ol, float ts_s);

/** 固定电角度（对齐），仅更新电压幅值 */
void Foc_Openloop_SetFixed(Foc_Openloop_t *ol, float theta_rad, float v_mag);

/** 设置电频率与电压幅值（运行中由 Step 推进角度） */
void Foc_Openloop_SetCommand(Foc_Openloop_t *ol, float freq_hz, float v_mag);

/**
 * @brief 每个 PWM 周期调用一次：按 freq_hz 推进电角度并生成 αβ 电压
 */
void Foc_Openloop_Step(Foc_Openloop_t *ol);

#ifdef __cplusplus
}
#endif

#endif /* FOC_OPENLOOP_H */
