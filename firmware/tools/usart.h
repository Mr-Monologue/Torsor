/**
 * @file usart.h
 * @brief 主机测试桩：对齐 HAL UART 发送计数语义（TxXferCount = 剩余未写入）
 */
#ifndef USART_H_HOST_STUB
#define USART_H_HOST_STUB

#include <stdint.h>

typedef enum
{
  HAL_OK = 0,
  HAL_ERROR = 1,
  HAL_BUSY = 2,
  HAL_TIMEOUT = 3
} HAL_StatusTypeDef;

typedef enum
{
  HAL_UART_STATE_READY = 0x00U,
  HAL_UART_STATE_BUSY_TX = 0x21U
} HAL_UART_StateTypeDef;

typedef struct
{
  HAL_UART_StateTypeDef gState;
  uint16_t TxXferSize;
  uint16_t TxXferCount;
} UART_HandleTypeDef;

extern UART_HandleTypeDef huart1;

HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *huart,
                                    uint8_t *pData,
                                    uint16_t Size,
                                    uint32_t Timeout);

HAL_StatusTypeDef HAL_UART_Receive(UART_HandleTypeDef *huart,
                                   uint8_t *pData,
                                   uint16_t Size,
                                   uint32_t Timeout);

uint32_t HAL_GetTick(void);

#endif /* USART_H_HOST_STUB */
