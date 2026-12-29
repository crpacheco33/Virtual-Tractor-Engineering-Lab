#include "vtel/hydraulic_ecu.hpp"

#include "vtel/can_publish.hpp"
#include "vtel/j1939.hpp"

#include <algorithm>
#include <cmath>

namespace vtel {
namespace {

std::uint16_t pressure_to_centi(double pressure_bar) {
    return static_cast<std::uint16_t>(std::lround(std::min(250.0, std::max(0.0, pressure_bar)) * 100.0));
}

}  // namespace

HydraulicEcu::HydraulicEcu(HalContext& hal) : hal_(hal) {}

void HydraulicEcu::reset() {
    state_ = EngineStateId::Initializing;
    fault_ = EngineFaultCode::None;
    valve_permille_ = 0;
    sequence_ = 0;
    control_steps_ = 0;
    last_pressure_bar_.reset();
    vtel_hal_pwm_set(as_c_context(&hal_), VTEL_HAL_PWM_HYDRAULIC_VALVE, 0);
}

void HydraulicEcu::run_control() {
    ++control_steps_;
    std::uint16_t raw = 0;
    std::uint8_t engine_running = 0;
    const VtelHalStatus status = vtel_hal_adc_read(as_c_context(&hal_), VTEL_HAL_ADC_HYDRAULIC_PRESSURE, &raw);
    const VtelHalStatus gpio_status =
        vtel_hal_gpio_read(as_c_context(&hal_), VTEL_HAL_GPIO_ENGINE_RUNNING, &engine_running);
    if (status != VTEL_HAL_OK || gpio_status != VTEL_HAL_OK) {
        state_ = EngineStateId::Fault;
        fault_ = EngineFaultCode::SensorInvalid;
        last_pressure_bar_.reset();
        valve_permille_ = 0;
        vtel_hal_pwm_set(as_c_context(&hal_), VTEL_HAL_PWM_HYDRAULIC_VALVE, 0);
        return;
    }

    last_pressure_bar_ = adc_raw_to_pressure(raw);
    fault_ = EngineFaultCode::None;
    if (state_ == EngineStateId::Initializing) {
        state_ = EngineStateId::Standby;
    }

    if (engine_running == 0) {
        state_ = EngineStateId::Standby;
        valve_permille_ = 0;
        vtel_hal_pwm_set(as_c_context(&hal_), VTEL_HAL_PWM_HYDRAULIC_VALVE, 0);
        return;
    }

    const double error = kTargetPressureBar - last_pressure_bar_.value();
    int next = static_cast<int>(valve_permille_) + static_cast<int>(std::lround(error * 25.0));
    if (valve_permille_ == 0) {
        next = std::max(next, 400);
    }
    valve_permille_ = static_cast<std::uint16_t>(std::min(1000, std::max(0, next)));
    state_ = EngineStateId::Running;
    vtel_hal_pwm_set(as_c_context(&hal_), VTEL_HAL_PWM_HYDRAULIC_VALVE, valve_permille_);
}

void HydraulicEcu::publish_can() {
    HydraulicEcuSignals signals;
    signals.state = state_;
    signals.fault = fault_;
    signals.pressure_centi_bar = pressure_to_centi(last_pressure_bar_.value_or(0.0));
    signals.valve_permille = valve_permille_;
    signals.sequence = sequence_;
    publish_hal_frame(hal_, encode_hydraulic_ecu_frame(signals));
    publish_hal_frame(hal_, encode_j1939_hydraulic_status(signals));
    sequence_ = next_sequence(sequence_);
}

}  // namespace vtel
