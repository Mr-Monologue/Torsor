/**
 * @file app_vw_probe.h
 * @brief 一次触发的 V/W 双向固定矢量试验（VWTEST）
 */
#ifndef APP_VW_PROBE_H
#define APP_VW_PROBE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#include "app_config.h"
#include "foc_openloop.h"

#ifndef APP_CFG_VW_SAMPLES_PER_SEG
#define APP_CFG_VW_SAMPLES_PER_SEG 4U
#endif

typedef enum
{
  APP_VW_END_NONE = 0,
  APP_VW_END_MAX_BEATS,     /* 段长上限到，正常清 MOE */
  APP_VW_END_STOP,          /* 停止请求 */
  APP_VW_END_OC,            /* 过流 */
  APP_VW_END_CLIP,          /* 削顶 */
  APP_VW_END_SAMPLE_STALE,  /* 采样超龄 */
  APP_VW_END_ZERO_TIMEOUT,  /* 回零等待超时 */
  APP_VW_END_GATE,          /* 置 MOE 前启动许可/停止复核失败 */
  APP_VW_END_NO_FLOW,       /* 正段无 V/W 超噪声带证据，拒反向 */
  APP_VW_END_ZERO_RECHECK,  /* 反向置 MOE 当拍回零复核失败 */
  APP_VW_END_STALL_TIMEOUT, /* PWM 回调停顿后的墙钟通电超时关断 */
  APP_VW_END_DONE           /* 两段完成 */
} App_VwEndReason_t;

typedef struct
{
  uint32_t sample_beat;
  uint32_t record_id;
  uint32_t arr;
  uint32_t ccr_u;
  uint32_t ccr_v;
  uint32_t ccr_w;
  uint16_t raw_u;
  uint16_t raw_v;
  uint16_t raw_w;
  int32_t offset_u_mCnt;
  int32_t offset_v_mCnt;
  int32_t offset_w_mCnt;
  int32_t i_u_mA;
  int32_t i_v_mA;
  int32_t i_w_mA;
  int32_t scale_uA;
  uint8_t cal;
  uint8_t upd;
  uint8_t jeoc;
} App_VwSampleRec_t;

typedef struct
{
  uint32_t trial_id;
  int8_t direction; /* +1=+π/2，-1=−π/2 */
  uint32_t seg_start_beat;
  uint32_t seg_end_beat;
  uint32_t moe_on_ms;
  uint32_t moe_off_ms;
  uint8_t end_reason;
  uint8_t n_samples;
  App_VwSampleRec_t samples[APP_CFG_VW_SAMPLES_PER_SEG];
} App_VwSegRec_t;

void App_VwProbe_Init(void);

/** 停机态接受一次 VWTEST；返回 1=已接纳 */
uint8_t App_VwProbe_Request(void);

uint8_t App_VwProbe_IsActive(void);
uint8_t App_VwProbe_HasResult(void);
uint32_t App_VwProbe_GetTrialId(void);
const App_VwSegRec_t *App_VwProbe_GetSeg(uint8_t idx);

/**
 * @brief PWM ISR 调用：在普通 ALIGN/RAMP/RUN 之外执行 VW 状态机
 * @return 1=本拍已由 VW 处理（调用方勿再跑强拖阶段）
 */
uint8_t App_VwProbe_OnPwmIsr(Foc_Openloop_t *ol,
                             float *v_cmd,
                             float *f_cmd,
                             uint8_t data_fresh);

/** 过流时：若 VW 活动则记录并取消余段（MOE 已由调用方清除） */
void App_VwProbe_OnOvercurrent(void);

/**
 * @brief 主循环看门：PWM 回调停顿时仍可按已处理停止 / 通电时限清 MOE
 * @note 清后消费本次请求；回调恢复不得续跑
 */
void App_VwProbe_Poll(void);

/** '?' 后台续打 VW 两段（在 STATUS/I_OBS 之后）；返回 1=仍有待打行 */
uint8_t App_VwProbe_PollQueryPrint(void);
void App_VwProbe_BeginQueryPrint(void);
uint8_t App_VwProbe_QueryPrintBusy(void);

/** 段最长通电拍数（主机可覆盖以加速） */
#if defined(APP_OPENLOOP_TEST)
void App_VwProbe_HostSetSegMaxBeats(uint32_t beats);
uint32_t App_VwProbe_HostGetSegMaxBeats(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* APP_VW_PROBE_H */
