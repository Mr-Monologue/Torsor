/* Host-only substitute for the board adapter's generated tim.h dependency. */
#ifndef VWTEST_TIM6_TEST_TIM_H
#define VWTEST_TIM6_TEST_TIM_H

#include <stdint.h>

typedef struct {
    uint32_t CNT, ARR, PSC, SR;
} TIM_TypeDef;
typedef struct {
    TIM_TypeDef *Instance;
} TIM_HandleTypeDef;

extern TIM_TypeDef test_tim6;
extern TIM_HandleTypeDef htim6;
#define TIM6 (&test_tim6)
#define TIM_FLAG_UPDATE 1U
#define __HAL_TIM_CLEAR_FLAG(h, flag) ((h)->Instance->SR &= ~(flag))
#define __HAL_TIM_SET_COUNTER(h, value) ((h)->Instance->CNT = (value))

typedef enum { HAL_OK, HAL_ERROR } HAL_StatusTypeDef;
HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *timer);
HAL_StatusTypeDef HAL_TIM_Base_Stop_IT(TIM_HandleTypeDef *timer);
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *timer);

#endif
