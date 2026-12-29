#include "vtel/vehicle_control_unit.hpp"

#include "vtel/can_publish.hpp"
#include "vtel/j1939.hpp"

#include <algorithm>
#include <cmath>

namespace vtel {
namespace {

std::uint16_t speed_from_rpm_and_gear(double rpm, std::uint8_t gear) {
    double ratio = 0.0;
    if (gear == 1) {
        ratio = 0.004;
    } else if (gear == 2) {
        ratio = 0.007;
    } else if (gear == 3) {
        ratio = 0.010;
    } else if (gear == 4) {
        ratio = 0.013;
    }
    const double speed = rpm * ratio;
    return static_cast<std::uint16_t>(std::lround(std::min(80.0, std::max(0.0, speed)) * 100.0));
}

}  // namespace

VehicleControlUnit::VehicleControlUnit(HalContext& hal) : hal_(hal) {}

void VehicleControlUnit::reset() {
    state_ = EngineStateId::Initializing;
    engine_state_ = EngineStateId::Initializing;
    engine_fault_ = EngineFaultCode::None;
    gear_ = 0;
    flags_ = 0;
    sequence_ = 0;
    control_steps_ = 0;
    last_rpm_.reset();
    engine_running_ = false;
}

void VehicleControlUnit::observe_bus() {
    for (;;) {
        CanFrame frame;
        if (hal_.can_receive(&frame) != VTEL_HAL_OK) {
            break;
        }
        if (frame.id == kEngineEcuFrameId) {
            const DecodeResult decoded = decode_engine_ecu_frame(frame);
            if (decoded.quality == DecodeQuality::Good) {
                engine_state_ = decoded.signals.state;
                engine_fault_ = decoded.signals.fault;
            }
        } else if (frame.id == kTransmissionEcuFrameId) {
            const TransmissionDecodeResult decoded = decode_transmission_ecu_frame(frame);
            if (decoded.quality == DecodeQuality::Good) {
                gear_ = decoded.signals.gear;
            }
        }
    }
}

void VehicleControlUnit::run_control() {
    ++control_steps_;
    observe_bus();

    std::uint16_t rpm_raw = 0;
    std::uint8_t running_level = 0;
    const VtelHalStatus rpm_status = vtel_hal_adc_read(as_c_context(&hal_), VTEL_HAL_ADC_ENGINE_RPM, &rpm_raw);
    const VtelHalStatus gpio_status =
        vtel_hal_gpio_read(as_c_context(&hal_), VTEL_HAL_GPIO_ENGINE_RUNNING, &running_level);
    if (rpm_status != VTEL_HAL_OK || gpio_status != VTEL_HAL_OK) {
        state_ = EngineStateId::Fault;
        last_rpm_.reset();
        engine_running_ = false;
        return;
    }

    last_rpm_ = adc_raw_to_rpm(rpm_raw);
    engine_running_ = running_level == 1;
    flags_ = 0;
    if (engine_running_) {
        flags_ = static_cast<std::uint8_t>(flags_ | 0x01u);
    }
    if (engine_state_ == EngineStateId::Fault) {
        flags_ = static_cast<std::uint8_t>(flags_ | 0x02u);
        state_ = EngineStateId::Fault;
        return;
    }

    if (state_ == EngineStateId::Initializing) {
        state_ = EngineStateId::Standby;
    }
    state_ = engine_running_ ? EngineStateId::Running : EngineStateId::Standby;
}

void VehicleControlUnit::publish_can() {
    VehicleControlSignals signals;
    signals.state = state_;
    signals.engine_state = engine_state_;
    signals.gear = gear_;
    signals.flags = flags_;
    signals.speed_centi_kph = speed_from_rpm_and_gear(last_rpm_.value_or(0.0), gear_);
    signals.sequence = sequence_;
    publish_hal_frame(hal_, encode_vehicle_control_frame(signals));
    publish_hal_frame(hal_, encode_j1939_vehicle_control_status(signals));
    sequence_ = next_sequence(sequence_);
}

}  // namespace vtel
