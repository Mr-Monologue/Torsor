/**
 * @file app_oc_snapshot.h
 * @brief 首次过流快照：seqlock 发布 + Live Watch
 *
 * 所有权交接（单核，不长关 TIM1，不延后 MOE）：
 * - 奇数 seq：清除方拥有 live；ISR Publish 只写 shadow
 * - 偶数 seq：ISR Publish 写 live（正常 seqlock）
 * - PollClear：擦 live → CommitShadow（可重试）→ SeqEnd；若 SeqEnd 后 shadow
 *   仍 valid（Commit 已空返回后、SeqEnd 前被 ISR 写入），再 SeqBegin 提交，直至
 *   shadow 空且 seq 为偶数。故障不得永久留在 shadow。
 * - clear_pending 结束 ≠ 可启动：IsReady/IsPrintPending/shadow 任一则拒绝
 * - 无 clear 且已 READY：PublishFirst 拒绝覆盖
 *
 * data_fresh：本 ISR 齐套读出（≠ same_trigger_proven）
 * same_trigger_proven：恒 0
 */
#ifndef APP_OC_SNAPSHOT_H
#define APP_OC_SNAPSHOT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct
{
  uint8_t latched;
  uint8_t stop_reason;
  uint8_t stage_before;
  uint8_t moe_sw_before;
  uint8_t moe_hw_before;
  uint8_t data_fresh;
  uint8_t update_ok;
  uint8_t jeoc_mask;
  uint8_t same_trigger_proven;
  uint8_t trip_phase;
  uint8_t offset_valid;
  uint32_t record_id; /* 每次成功发布递增；清除只针对 <= clear_upto */
  uint32_t tick_ms;
  uint32_t stage_elapsed_ms;
  int32_t v_cmd_mV;
  int32_t f_cmd_mHz;
  int32_t theta_mrad;
  uint16_t raw_u;
  uint16_t raw_v;
  uint16_t raw_w;
  int32_t offset_u_mCnt;
  int32_t offset_v_mCnt;
  int32_t offset_w_mCnt;
  int32_t i_u_mA;
  int32_t i_v_mA;
  int32_t i_w_mA;
  int32_t i_trip_mA;
  int32_t a_per_count_uA;
  uint32_t ccr_u_before;
  uint32_t ccr_v_before;
  uint32_t ccr_w_before;
  uint32_t arr;
} App_OcSnapshot_t;

/** 关断前最小集合：仅 ClearMoe 会立即改变的量 */
typedef struct
{
  uint8_t moe_sw;
  uint8_t moe_hw;
} App_OcSnapPreMoe_t;

extern volatile App_OcSnapshot_t g_app_oc_snap;
extern volatile uint32_t g_app_oc_snap_seq;
extern volatile uint8_t g_app_oc_snap_clear;

/**
 * 擦除前门控：返回 0 则中止本次清除（不擦 live，仍 CommitShadow 以保留并发新故障，
 * 然后 SeqEnd 并清 clear_pending）。用于最终启动许可与快照清除一致。
 */
typedef uint8_t (*App_OcSnap_ClearEraseGate_t)(void);
extern volatile App_OcSnap_ClearEraseGate_t App_OcSnap_ClearEraseGate;

#if defined(APP_OC_SNAP_TEST)
typedef void (*App_OcSnap_TestHook_t)(void);
/** 取得写锁后、做擦除判定前 */
extern volatile App_OcSnap_TestHook_t App_OcSnap_Hook_AfterClearSeqBegin;
/** 已判定需要擦除之后、实际擦除动作之前 */
extern volatile App_OcSnap_TestHook_t App_OcSnap_Hook_AfterClearDecide;
/** 实际擦除动作进行中（memset 之后、commit shadow 之前） */
extern volatile App_OcSnap_TestHook_t App_OcSnap_Hook_DuringClearErase;
/** CommitShadow 返回后、SeqEndWrite 之前（本窗口 ISR 可再填 shadow） */
extern volatile App_OcSnap_TestHook_t App_OcSnap_Hook_BeforeClearSeqEnd;
/** SeqEnd 闭环结束后、清除 clear_pending 之前 */
extern volatile App_OcSnap_TestHook_t App_OcSnap_Hook_DuringClearStatusUpdate;
extern volatile App_OcSnap_TestHook_t App_OcSnap_Hook_AfterPublishSeqBegin;
extern volatile App_OcSnap_TestHook_t App_OcSnap_Hook_BeforePublishSeqEnd;
/** 成功入队 OC_SNAP 一行并推进行号之后（可注入新故障） */
extern volatile App_OcSnap_TestHook_t App_OcSnap_Hook_AfterPrintLine;
#endif

void App_OcSnap_Init(void);
void App_OcSnap_RequestClear(void);
void App_OcSnap_PollClear(void);
uint8_t App_OcSnap_IsClearPending(void);
uint8_t App_OcSnap_IsReady(void);

/**
 * @brief 显式清除是否空闲（启动已与历史解耦，不再用本函数挡启动）
 * @return 0=清除未完成；1=清除空闲（可读历史不挡启动）
 */
uint8_t App_OcSnap_IsStartAllowed(void);

/**
 * @brief 成功启动提交后调用：保留现有历史可读，允许下一轮首个真实 OC 以新 id 覆盖
 */
void App_OcSnap_AllowNextFaultReplace(void);

/**
 * @brief 首次/清旧后的故障发布（ISR，MOE 已清之后）
 * @return 1=写入成功；0=已有未清除的首次记录（拒绝覆盖）
 */
uint8_t App_OcSnap_PublishFirst(const App_OcSnapPreMoe_t *pre_moe,
                                uint32_t ccr_u,
                                uint32_t ccr_v,
                                uint32_t ccr_w,
                                uint32_t arr,
                                uint8_t stop_reason,
                                uint8_t trip_phase,
                                uint8_t data_fresh,
                                uint8_t stage_before,
                                uint32_t stage_elapsed_ms,
                                uint32_t tick_ms,
                                float v_cmd,
                                float f_cmd,
                                float theta_rad,
                                float i_trip_a);

uint8_t App_OcSnap_TryRead(App_OcSnapshot_t *out);
uint8_t App_OcSnap_IsPrintPending(void);
void App_OcSnap_MarkPrintDone(void);

/** 复位三行入队进度（显式调试/测试；普通启动不再调用） */
void App_OcSnap_ResetPrintProgress(void);
/** 当前入队行进度 0..2（主机测试用） */
uint8_t App_OcSnap_GetPrintLine(void);
/** 应用主循环：实际 OC_SNAP 三行输出状态机 */
void App_OcSnap_PollPrint(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_OC_SNAPSHOT_H */
