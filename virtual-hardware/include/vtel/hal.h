#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct VtelHalContext VtelHalContext;

typedef enum VtelHalStatus {
    VTEL_HAL_OK = 0,
    VTEL_HAL_INVALID_ARGUMENT = 1,
    VTEL_HAL_UNSUPPORTED_CHANNEL = 2,
    VTEL_HAL_QUEUE_FULL = 3,
    VTEL_HAL_EMPTY = 4
} VtelHalStatus;

typedef struct VtelCanFrameC {
    uint32_t id;
    uint8_t format;
    uint8_t dlc;
    uint8_t data[8];
} VtelCanFrameC;

enum {
    VTEL_HAL_ADC_COOLANT_TEMPERATURE = 0,
    VTEL_HAL_ADC_ENGINE_RPM = 1,
    VTEL_HAL_ADC_VEHICLE_SPEED = 1,
    VTEL_HAL_ADC_HYDRAULIC_PRESSURE = 0,
    VTEL_HAL_PWM_COOLING = 0,
    VTEL_HAL_PWM_THROTTLE = 1,
    VTEL_HAL_PWM_HYDRAULIC_VALVE = 0,
    VTEL_HAL_GPIO_GEAR_BIT0 = 0,
    VTEL_HAL_GPIO_GEAR_BIT1 = 1,
    VTEL_HAL_GPIO_GEAR_BIT2 = 2,
    VTEL_HAL_GPIO_ENGINE_RUNNING = 0
};

VtelHalStatus vtel_hal_adc_read(VtelHalContext* ctx, uint8_t channel, uint16_t* out_raw);
VtelHalStatus vtel_hal_gpio_read(VtelHalContext* ctx, uint8_t pin, uint8_t* out_level);
VtelHalStatus vtel_hal_gpio_write(VtelHalContext* ctx, uint8_t pin, uint8_t level);
VtelHalStatus vtel_hal_pwm_set(VtelHalContext* ctx, uint8_t channel, uint16_t duty_permille);
VtelHalStatus vtel_hal_can_send(VtelHalContext* ctx, const VtelCanFrameC* frame);
VtelHalStatus vtel_hal_can_receive(VtelHalContext* ctx, VtelCanFrameC* out_frame);

#ifdef __cplusplus
}
#endif
