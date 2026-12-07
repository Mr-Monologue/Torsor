################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (14.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
G:/Torsor/firmware/foc/foc_openloop.c \
G:/Torsor/firmware/foc/foc_svpwm.c 

OBJS += \
./foc/foc_openloop.o \
./foc/foc_svpwm.o 

C_DEPS += \
./foc/foc_openloop.d \
./foc/foc_svpwm.d 


# Each subdirectory must supply rules for building sources it contributes
foc/foc_openloop.o: G:/Torsor/firmware/foc/foc_openloop.c foc/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -DUSE_HAL_DRIVER -DSTM32G473xx -c -I../Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I../../../board -I../../../foc -I../../../app -Os -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"
foc/foc_svpwm.o: G:/Torsor/firmware/foc/foc_svpwm.c foc/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -DUSE_HAL_DRIVER -DSTM32G473xx -c -I../Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I../../../board -I../../../foc -I../../../app -Os -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-foc

clean-foc:
	-$(RM) ./foc/foc_openloop.cyclo ./foc/foc_openloop.d ./foc/foc_openloop.o ./foc/foc_openloop.su ./foc/foc_svpwm.cyclo ./foc/foc_svpwm.d ./foc/foc_svpwm.o ./foc/foc_svpwm.su

.PHONY: clean-foc

