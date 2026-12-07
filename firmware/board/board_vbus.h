/**
 * @file board_vbus.h
 * @brief 停机母线电压：复用 ADC1 规则组 IN4（PA3），不停止注入组
 *
 * 换算（12 位满码 4095，分压 1/11，VREF 标称 3300 mV）：
 *   bus_mV = (raw * 36300U + 2047U) / 4095U
 * 仅在最后一步整数除法取整。
 *
 * `?` 只读缓存；后台 Poll 在允许时发起单次规则转换。
 * 禁止调用 HAL_ADC_Stop()（会同时停规则组与注入组）。
 */
#ifndef BOARD_VBUS_H
#define BOARD_VBUS_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/** 无效/状态原因（串口 reason= 字段） */
typedef enum
{
  BOARD_VBUS_REASON_NO_SAMPLE = 0, /* 尚无成功读到 DR */
  BOARD_VBUS_REASON_OK,            /* 有效样本 */
  BOARD_VBUS_REASON_START_FAIL,    /* 启动规则转换失败 */
  BOARD_VBUS_REASON_TIMEOUT,       /* 等待 EOC 超时 */
  BOARD_VBUS_REASON_FULL_SCALE,    /* 满量程 raw>=4095 */
  BOARD_VBUS_REASON_STALE          /* 样本超龄 */
} Board_VbusReason_t;

typedef struct
{
  uint16_t raw;           /* 最近一次成功读出的规则组原始码 */
  uint32_t mV;            /* 由 raw 换算的母线 [mV] */
  uint32_t age_ms;        /* 相对 now 的样本年龄 [ms] */
  uint8_t valid;          /* 1=当前可作为有效电压 */
  uint8_t reason;         /* Board_VbusReason_t */
  uint8_t have_sample;    /* 1=至少成功读过一次 DR（含 raw=0） */
} Board_VbusSample_t;

void Board_Vbus_Init(void);

/** 设置采样周期 / 最大年龄 / 转换超时 [ms]（Init 后由应用写入配置） */
void Board_Vbus_SetTiming(uint32_t period_ms, uint32_t max_age_ms, uint32_t conv_timeout_ms);

/**
 * @brief 后台推进：允许时按周期发起单次规则转换；等待期间不阻塞
 * @param now_ms  当前毫秒时钟
 * @param allow   1=允许采样（IDLE/STOPPED 且硬件 MOE=0）；0=不新发起，
 *                若正在等待则仅停规则组并记超时类原因
 */
void Board_Vbus_Poll(uint32_t now_ms, uint8_t allow);

/**
 * @brief 拷贝查询用缓存视图（按 now 计算 age / 过期）
 */
void Board_Vbus_Copy(Board_VbusSample_t *out, uint32_t now_ms);

/** 原始码 → 母线 mV（公开便于主机单测） */
uint32_t Board_Vbus_RawToMilliVolts(uint16_t raw);

const char *Board_Vbus_ReasonName(uint8_t reason);

#if defined(BOARD_VBUS_HOST_TEST)
void Board_Vbus_HostSetPeriodMs(uint32_t period_ms);
void Board_Vbus_HostSetMaxAgeMs(uint32_t max_age_ms);
void Board_Vbus_HostSetConvTimeoutMs(uint32_t timeout_ms);
/** 下一拍 Poll 完成等待中的转换时写入的 raw；pending=1 表示本拍立即完成 */
void Board_Vbus_HostArmResult(uint16_t raw, uint8_t complete_now);
void Board_Vbus_HostForceStartFail(uint8_t enable);
void Board_Vbus_HostResetCounters(void);
uint32_t Board_Vbus_HostRegularStartCount(void);
uint32_t Board_Vbus_HostRegularStopCount(void);
uint32_t Board_Vbus_HostAdcStopCount(void);
uint32_t Board_Vbus_HostInjectedStopCount(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* BOARD_VBUS_H */
