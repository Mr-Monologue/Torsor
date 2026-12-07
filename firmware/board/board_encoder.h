/**
 * @file board_encoder.h
 * @brief MT6835 A/B：TIM3 TI12 四倍频，后台扩展为有符号累计 counts
 *
 * 调用时机：
 * - Board_Encoder_Init：应用初始化末尾，CubeMX 已完成 MX_TIM3_Init 之后；
 *   启动 CH1|CH2，失败则 valid=0，后续 Poll 不增计。
 * - Board_Encoder_Poll：主循环后台读取 16 位 CNT，按有符号差分累加 total；
 *   相邻两次实际位移须 < 32768 counts（半量程时方向不可判）。
 * - Board_Encoder_Copy：`?` 抓快照时只读拷贝；不清零 total。
 *
 * 单位：cnt = TIM3->CNT（0..65535）；total = 相对首次有效 CNT 的有符号累计 counts。
 * 首次成功读数建立零点（total=0）。valid=1 表示计数链已启动可用，不能证明线束在位。
 */
#ifndef BOARD_ENCODER_H
#define BOARD_ENCODER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct
{
  uint16_t cnt;   /* 当前 16 位硬件计数 */
  int64_t total;  /* 相对零点的有符号累计 counts */
  uint8_t valid;  /* 1=编码器通道已启动且可读 */
} Board_EncoderSample_t;

void Board_Encoder_Init(void);

/** 后台推进：读 CNT 并扩展累计；启动失败后为空操作 */
void Board_Encoder_Poll(void);

/** 拷贝查询快照；不清累计 */
void Board_Encoder_Copy(Board_EncoderSample_t *out);

#if defined(BOARD_ENCODER_HOST_TEST)
void Board_Encoder_HostSetCnt(uint16_t cnt);
void Board_Encoder_HostForceStartFail(uint8_t enable);
uint32_t Board_Encoder_HostStartCount(void);
uint32_t Board_Encoder_HostPollCount(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* BOARD_ENCODER_H */
