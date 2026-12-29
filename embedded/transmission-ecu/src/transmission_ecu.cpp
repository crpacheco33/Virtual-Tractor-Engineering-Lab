#include "vtel/transmission_ecu.hpp"

#include "vtel/can_publish.hpp"
#include "vtel/j1939.hpp"

#include <algorithm>
#include <cmath>

namespace vtel {
namespace {

std::uint16_t rpm_to_u16(double rpm) {
    return static_cast<std::uint16_t>(std::lround(std::min(8000.0, std::max(0.0, rpm))));
}

std::uint16_t speed_to_centi(double speed_kph) {
    return static_cast<std::uint16_t>(std::lround(std::min(80.0, std::max(0.0, speed_kph)) * 100.0));
}

}  // namespace

TransmissionEcu::TransmissionEcu(HalContext& hal) : hal_(hal) {}

void TransmissionEcu::reset() {
    state_ = EngineStateId::Initializing;
    gear_ = 0;
    sequence_ = 0;
    control_steps_ = 0;
    last_rpm_.reset();
    last_speed_kph_.reset();
    write_gear(0);
}

std::uint8_t TransmissionEcu::select_gear(double speed_kph) const {
    if (speed_kph < 4.0) {
        return 1;
    }
    if (speed_kph < 8.0) {
        return 2;
    }
    if (speed_kph < 14.0) {
        return 3;
    }
    return 4;
}

void TransmissionEcu::write_gear(std::uint8_t gear) {
    gear_ = gear;
    for (std::uint8_t pin = 0; pin < 3; ++pin) {
        const std::uint8_t level = static_cast<std::uint8_t>((static_cast<unsigned>(gear) >> pin) & 0x01u);
        vtel_hal_gpio_write(as_c_context(&hal_), pin, level);
    }
}

void TransmissionEcu::run_control() {
    ++control_steps_;
    std::uint16_t rpm_raw = 0;
    std::uint16_t speed_raw = 0;
    const VtelHalStatus rpm_status = vtel_hal_adc_read(as_c_context(&hal_), VTEL_HAL_ADC_ENGINE_RPM, &rpm_raw);
    const VtelHalStatus speed_status =
        vtel_hal_adc_read(as_c_context(&hal_), VTEL_HAL_ADC_VEHICLE_SPEED, &speed_raw);
    if (rpm_status != VTEL_HAL_OK || speed_status != VTEL_HAL_OK) {
        state_ = EngineStateId::Fault;
        last_rpm_.reset();
        last_speed_kph_.reset();
        write_gear(0);
        return;
    }

    last_rpm_ = adc_raw_to_rpm(rpm_raw);
    last_speed_kph_ = adc_raw_to_speed(speed_raw);

    if (state_ == EngineStateId::Initializing) {
        state_ = EngineStateId::Standby;
    }

    if (last_rpm_.value() < 100.0) {
        state_ = EngineStateId::Standby;
        write_gear(0);
        return;
    }

    state_ = EngineStateId::Running;
    write_gear(select_gear(last_speed_kph_.value()));
}

void TransmissionEcu::publish_can() {
    TransmissionEcuSignals signals;
    signals.state = state_;
    signals.gear = gear_;
    signals.rpm = rpm_to_u16(last_rpm_.value_or(0.0));
    signals.speed_centi_kph = speed_to_centi(last_speed_kph_.value_or(0.0));
    signals.sequence = sequence_;
    publish_hal_frame(hal_, encode_transmission_ecu_frame(signals));
    publish_hal_frame(hal_, encode_j1939_transmission_status(signals));
    sequence_ = next_sequence(sequence_);
}

}  // namespace vtel
