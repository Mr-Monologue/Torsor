################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (14.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
G:/Torsor/firmware/app/app_oc_snapshot.c \
G:/Torsor/firmware/app/app_openloop_drag.c \
G:/Torsor/firmware/app/app_vw_probe.c 

OBJS += \
./app/app_oc_snapshot.o \
./app/app_openloop_drag.o \
./app/app_vw_probe.o 

C_DEPS += \
./app/app_oc_snapshot.d \
./app/app_openloop_drag.d \
./app/app_vw_probe.d 


# Each subdirectory must supply rules for building sources it contributes
app/app_oc_snapshot.o: G:/Torsor/firmware/app/app_oc_snapshot.c app/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -DUSE_HAL_DRIVER -DSTM32G473xx -c -I../Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I../../../board -I../../../foc -I../../../app -Os -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"
app/app_openloop_drag.o: G:/Torsor/firmware/app/app_openloop_drag.c app/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -DUSE_HAL_DRIVER -DSTM32G473xx -c -I../Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I../../../board -I../../../foc -I../../../app -Os -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"
app/app_vw_probe.o: G:/Torsor/firmware/app/app_vw_probe.c app/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -DUSE_HAL_DRIVER -DSTM32G473xx -c -I../Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc -I../Drivers/STM32G4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32G4xx/Include -I../Drivers/CMSIS/Include -I../../../board -I../../../foc -I../../../app -Os -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-app

clean-app:
	-$(RM) ./app/app_oc_snapshot.cyclo ./app/app_oc_snapshot.d ./app/app_oc_snapshot.o ./app/app_oc_snapshot.su ./app/app_openloop_drag.cyclo ./app/app_openloop_drag.d ./app/app_openloop_drag.o ./app/app_openloop_drag.su ./app/app_vw_probe.cyclo ./app/app_vw_probe.d ./app/app_vw_probe.o ./app/app_vw_probe.su

.PHONY: clean-app

