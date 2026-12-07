/**
 * @file board_current.h
 * @brief 三相电流注入采样：U=ADC3_IN12，V=ADC2_IN13，W=ADC1_IN11
 */
#ifndef BOARD_CURRENT_H
#define BOARD_CURRENT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct
{
  float i_u_a;
  float i_v_a;
  float i_w_a;
  uint16_t raw_u;
  uint16_t raw_v;
  uint16_t raw_w;
} Board_CurrentSample_t;

typedef struct
{
  float i_u_peak_a;
  float i_v_peak_a;
  float i_w_peak_a;
} Board_CurrentPeaks_t;

/**
 * @brief 主循环可读的电流观测软件快照（定点字段，便于串口）
 * @note record_id 仅为软件一致性编号，不证明 ADC 同拍；same_trigger_proven 恒为 0
 */
typedef struct
{
  uint32_t record_id;
  uint16_t raw_u;
  uint16_t raw_v;
  uint16_t raw_w;
  int32_t offset_u_mCnt;   /* offset * 1000 */
  int32_t offset_v_mCnt;
  int32_t offset_w_mCnt;
  int32_t a_per_count_uA;  /* A/count * 1e6 */
  int32_t i_u_mA;
  int32_t i_v_mA;
  int32_t i_w_mA;
  uint8_t offset_valid;
  uint8_t update_ok;
  uint8_t jeoc_mask;
  uint8_t same_trigger_proven; /* 恒 0：未证明 */
} Board_CurrentObs_t;

/**
 * @brief 校准 ADC、启动注入组等待 TIM1_TRGO2
 * @note 不负责启动 TIM1；由 Board_Pwm_Init 启动计数
 */
void Board_Current_Init(float amp_per_count);

/**
 * @brief 开始（或重启）零偏采集；不会阻塞
 * @param sample_count 需采满的合格三相样本数
 * @param mid_counts   本板零电流中点（典型 2048）
 * @param mid_tol      允许偏离中点的最大码值；过低零码会被拒绝
 */
void Board_Current_OffsetCal_Start(uint32_t sample_count,
                                   uint16_t mid_counts,
                                   uint16_t mid_tol);

/**
 * @brief 唯一注入采样入口（校零与运行共用）
 * @param pwm_output_on 1=MOE 已开（不累积零偏）；0=可在条件满足时累积
 * @return 1=本拍读入口时三相 JEOC 均置位并已读出；0=未齐套（保留上次 s_sample）
 *
 * @note 新鲜度：仅证明“读时三路 JEOC 均置位”；不能硬件证明同属同一 TRGO2 触发拍，
 *       也不能证明对应“本拍 UPDATE 刚触发的转换”（见诊断说明）。
 */
uint8_t Board_Current_UpdateFromInjected(uint8_t pwm_output_on);

/** 零偏是否已成功标定（USB 零码 / 不足 / 失败均返回 0） */
uint8_t Board_Current_IsOffsetValid(void);

/** 最近一次 Update 的 JEOC 掩码（读前）：bit0=ADC1/W, bit1=ADC2/V, bit2=ADC3/U */
uint8_t Board_Current_GetLastJeocMask(void);

/** 最近一次 Update 是否齐套读出（1=本拍新样本，0=未更新保留值） */
uint8_t Board_Current_GetLastUpdateOk(void);

void Board_Current_GetOffsets(float *offset_u, float *offset_v, float *offset_w);
float Board_Current_GetAmpPerCount(void);

const Board_CurrentSample_t *Board_Current_Get(void);

/** 任一相 |I| 超过阈值返回 1，trip_phase: 0=U 1=V 2=W */
uint8_t Board_Current_CheckTrip(float limit_a, uint8_t *trip_phase);

void Board_Current_ResetPeaks(void);
const Board_CurrentPeaks_t *Board_Current_GetPeaks(void);

/**
 * @brief ISR 发布观测快照（seqlock 单写者；主循环不得调用）
 * @param update_ok 本拍 UpdateFromInjected 返回值（采样更新标识）
 * @note 须在采样与过流判断之后调用；故障路径须先 ClearMoe 再发布
 */
void Board_Current_PublishObs(uint8_t update_ok);

/**
 * @brief 尝试拷贝一份完整观测快照（有限次尝试，不自旋等待）
 * @return 1=得到一致快照；0=写端忙碌或校验失败（可稍后重试）
 */
uint8_t Board_Current_TryCopyObs(Board_CurrentObs_t *out);

/** 启动采样门控拒绝码（仅在 CheckStartSample 返回 0 时有效） */
typedef enum
{
  BOARD_CURRENT_START_DENY_NONE = 0,
  BOARD_CURRENT_START_DENY_NO_SAMPLE, /* 尚无完整好样本 */
  BOARD_CURRENT_START_DENY_CLIPPED,   /* 最近完整样本任一路削顶 */
  BOARD_CURRENT_START_DENY_STALE      /* 最近完整好样本已超龄 */
} Board_Current_StartDeny_t;

/**
 * @brief 判定停机启动是否拥有可信的最近完整样本
 * @param now_ms       观察时刻 [ms]（通常 HAL_GetTick）
 * @param max_age_ms   允许的最大年龄 [ms]
 * @param deny_out     可选；拒绝时写入原因码
 * @return 1=允许启动；0=拒绝（不改动输出）
 *
 * @note 时标来自最近一次 UpdateFromInjected 齐套成功时刻，不是 Publish id / 串口时间。
 *       upd=0 的缺拍不刷新时标，但会按 now 刷新过期锁存（停机缺样不依赖启动请求）。
 *       样本时标略超前于 now（跨毫秒）时视为年龄 0。
 *       一旦超龄即锁存，直至新的完整样本；tick 整圈回绕不得复活许可。
 */
uint8_t Board_Current_CheckStartSample(uint32_t now_ms,
                                       uint32_t max_age_ms,
                                       uint8_t *deny_out);

/** 设置启动样本最大年龄（缺样/主循环 PollExpiry 使用；默认 50 ms） */
void Board_Current_SetStartMaxAgeMs(uint32_t max_age_ms);

/**
 * @brief 停机时效推进：主循环按 HAL 毫秒时钟调用
 * @note 即使 TIM1/ADC 回调完全停止，超过 max_age 也会锁存 STALE。
 */
void Board_Current_PollExpiry(uint32_t now_ms);

/** 最近完整样本代数（每次齐套更新递增；用于使能前复检防 ISR 抢占） */
uint32_t Board_Current_GetCompleteGen(void);

/** raw 是否落在 ADC 轨（0 或满幅） */
uint8_t Board_Current_IsRawClipped(uint16_t raw);

#if defined(BOARD_CURRENT_HOST_TEST)
typedef void (*Board_Current_TestHook_t)(void);
/** TryCopy 已读偶 seq 并拷贝部分字段后、完成前调用（可注入 Publish） */
extern volatile Board_Current_TestHook_t Board_Current_Hook_DuringCopy;
/** RefreshExpiry 已固定本代 gen/tick 后、写入锁存前（可注入新齐套样本） */
extern volatile Board_Current_TestHook_t Board_Current_Hook_DuringRefreshExpiry;

void Board_Current_HostSetLive(uint16_t raw_u, uint16_t raw_v, uint16_t raw_w,
                               float off_u, float off_v, float off_w,
                               float i_u, float i_v, float i_w,
                               uint8_t offset_valid, uint8_t jeoc_mask);
void Board_Current_HostPublish(uint8_t update_ok);
void Board_Current_HostHoldWrite(void);
void Board_Current_HostReleaseWrite(void);
void Board_Current_HostSetTick(uint32_t ms);
#endif

#ifdef __cplusplus
}
#endif

#endif /* BOARD_CURRENT_H */
