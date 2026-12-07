################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (14.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
G:/Torsor/firmware/board/board_console.c \
G:/Torsor/firmware/board/board_current.c \
G:/Torsor/firmware/board/board_deadline.c \
G:/Torsor/firmware/board/board_pwm.c \
G:/Torsor/firmware/board/board_sample_verify.c \
G:/Torsor/firmware/board/board_uart_rx.c \
G:/Torsor/firmware/board/board_vbus.c \
G:/Torsor/firmware/board/board_encoder.c 

OBJS += \
./board/board_console.o \
./board/board_current.o \
./board/board_deadline.o \
./board/board_pwm.o \
./board/board_sample_verify.o \
./board/board_uart_rx.o \
./board/board_vbus.o \
./board/board_encoder.o 

C_DEPS += \
./board/board_console.d \
./board/board_current.d \
./board/board_deadline.d \
./board/board_pwm.d \
./board/board_sample_verify.d \
./board/board_uart_rx.d \
./board/board_vbus.d \
./board/board_encoder.d 


# Each subdirectory must supply rules for building sources it contributes
board/board_console.o: G:/Torsor/firmware/board/board_console.c board/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -DUSE_HAL_DRIVER -DSTM32G473xx -c -I../Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I../../../board -I../../../foc -I../../../app -Os -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"
board/board_current.o: G:/Torsor/firmware/board/board_current.c board/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -DUSE_HAL_DRIVER -DSTM32G473xx -c -I../Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I../../../board -I../../../foc -I../../../app -Os -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"
board/board_deadline.o: G:/Torsor/firmware/board/board_deadline.c board/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -DUSE_HAL_DRIVER -DSTM32G473xx -c -I../Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I../../../board -I../../../foc -I../../../app -Os -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"
board/board_pwm.o: G:/Torsor/firmware/board/board_pwm.c board/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -DUSE_HAL_DRIVER -DSTM32G473xx -c -I../Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I../../../board -I../../../foc -I../../../app -Os -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"
board/board_sample_verify.o: G:/Torsor/firmware/board/board_sample_verify.c board/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -DUSE_HAL_DRIVER -DSTM32G473xx -c -I../Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I../../../board -I../../../foc -I../../../app -Os -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"
board/board_uart_rx.o: G:/Torsor/firmware/board/board_uart_rx.c board/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -DUSE_HAL_DRIVER -DSTM32G473xx -c -I../Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I../../../board -I../../../foc -I../../../app -Os -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"
board/board_vbus.o: G:/Torsor/firmware/board/board_vbus.c board/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -DUSE_HAL_DRIVER -DSTM32G473xx -c -I../Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I../../../board -I../../../foc -I../../../app -Os -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"
board/board_encoder.o: G:/Torsor/firmware/board/board_encoder.c board/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -DUSE_HAL_DRIVER -DSTM32G473xx -c -I../Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I../../../board -I../../../foc -I../../../app -Os -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-board

clean-board:
	-$(RM) ./board/board_console.cyclo ./board/board_console.d ./board/board_console.o ./board/board_console.su ./board/board_current.cyclo ./board/board_current.d ./board/board_current.o ./board/board_current.su ./board/board_deadline.cyclo ./board/board_deadline.d ./board/board_deadline.o ./board/board_deadline.su ./board/board_pwm.cyclo ./board/board_pwm.d ./board/board_pwm.o ./board/board_pwm.su ./board/board_sample_verify.cyclo ./board/board_sample_verify.d ./board/board_sample_verify.o ./board/board_sample_verify.su ./board/board_uart_rx.cyclo ./board/board_uart_rx.d ./board/board_uart_rx.o ./board/board_uart_rx.su ./board/board_vbus.cyclo ./board/board_vbus.d ./board/board_vbus.o ./board/board_vbus.su ./board/board_encoder.cyclo ./board/board_encoder.d ./board/board_encoder.o ./board/board_encoder.su

.PHONY: clean-board

