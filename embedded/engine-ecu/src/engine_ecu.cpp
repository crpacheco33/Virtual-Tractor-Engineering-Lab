#include "vtel/engine_ecu.hpp"

#include "vtel/can_publish.hpp"
#include "vtel/j1939.hpp"

#include <algorithm>
#include <cmath>

namespace vtel {
namespace {

constexpr double kWarningTempC = 105.0;
constexpr double kCriticalTempC = 115.0;
constexpr double kRecoveryTempC = 100.0;
constexpr double kMinValidTempC = -40.0;
constexpr double kMaxValidTempC = 150.0;

std::uint16_t rpm_to_u16(double rpm) {
    const double clamped = std::min(8000.0, std::max(0.0, rpm));
    return static_cast<std::uint16_t>(std::lround(clamped));
}

std::int16_t temperature_to_centi(double temperature_c) {
    const double clamped = std::min(150.0, std::max(-40.0, temperature_c));
    return static_cast<std::int16_t>(std::lround(clamped * 100.0));
}

}  // namespace

EngineEcu::EngineEcu(HalContext& hal) : hal_(hal) {}

void EngineEcu::reset() {
    state_ = EngineStateId::Initializing;
    fault_ = EngineFaultCode::None;
    fault_latched_ = false;
    latched_fault_ = EngineFaultCode::None;
    throttle_percent_ = 0.0;
    has_sample_ = false;
    sample_valid_ = false;
    last_temperature_c_.reset();
    last_rpm_.reset();
    sequence_ = 0;
    control_steps_ = 0;
    publish_attempts_ = 0;
    diagnostic_cycles_ = 0;
    commands_.clear();
    uds_session_ = UdsSession{};
    last_diagnostic_summary_.clear();
}

void EngineEcu::queue_command(EcuCommand command) {
    commands_.push_back(command);
}

void EngineEcu::set_throttle_percent(double throttle_percent) {
    throttle_percent_ = std::min(100.0, std::max(0.0, throttle_percent));
}

void EngineEcu::acquire_sensors() {
    std::uint16_t raw = 0;
    const VtelHalStatus status =
        vtel_hal_adc_read(as_c_context(&hal_), VTEL_HAL_ADC_COOLANT_TEMPERATURE, &raw);
    has_sample_ = true;
    if (status != VTEL_HAL_OK) {
        sample_valid_ = false;
        last_temperature_c_.reset();
        return;
    }
    const double temperature_c = adc_raw_to_temperature(raw);
    last_temperature_c_ = temperature_c;
    sample_valid_ = temperature_c >= kMinValidTempC && temperature_c <= kMaxValidTempC;

    std::uint16_t rpm_raw = 0;
    const VtelHalStatus rpm_status =
        vtel_hal_adc_read(as_c_context(&hal_), VTEL_HAL_ADC_ENGINE_RPM, &rpm_raw);
    if (rpm_status == VTEL_HAL_OK) {
        last_rpm_ = adc_raw_to_rpm(rpm_raw);
    } else {
        last_rpm_.reset();
        sample_valid_ = false;
    }
}

void EngineEcu::apply_command(EcuCommand command) {
    if (command == EcuCommand::Reset) {
        reset();
        return;
    }

    if (state_ == EngineStateId::Standby && command == EcuCommand::Start && !fault_latched_) {
        state_ = EngineStateId::Running;
        fault_ = EngineFaultCode::None;
        return;
    }
    if (state_ == EngineStateId::Standby && command == EcuCommand::Shutdown) {
        state_ = EngineStateId::Shutdown;
        return;
    }
    if ((state_ == EngineStateId::Running || state_ == EngineStateId::Warning) &&
        command == EcuCommand::Stop) {
        state_ = EngineStateId::Standby;
        if (!fault_latched_) {
            fault_ = EngineFaultCode::None;
        }
        return;
    }
    if ((state_ == EngineStateId::Running || state_ == EngineStateId::Warning) &&
        command == EcuCommand::Shutdown) {
        state_ = EngineStateId::Shutdown;
        return;
    }
    if (state_ == EngineStateId::Fault && command == EcuCommand::Stop) {
        return;
    }
    if (state_ == EngineStateId::Fault && command == EcuCommand::Shutdown) {
        state_ = EngineStateId::Shutdown;
        return;
    }
    if (state_ == EngineStateId::Fault && command == EcuCommand::ClearFault) {
        const bool recovered = sample_valid_ && last_temperature_c_.has_value() &&
                               last_temperature_c_.value() <= kRecoveryTempC &&
                               last_temperature_c_.value() < kCriticalTempC;
        if (recovered) {
            fault_latched_ = false;
            latched_fault_ = EngineFaultCode::None;
            fault_ = EngineFaultCode::None;
            state_ = EngineStateId::Standby;
        }
    }
}

void EngineEcu::observe_temperature() {
    if (!has_sample_ || !sample_valid_ || !last_temperature_c_.has_value()) {
        if (state_ == EngineStateId::Initializing || state_ == EngineStateId::Running ||
            state_ == EngineStateId::Warning) {
            state_ = EngineStateId::Fault;
            fault_ = EngineFaultCode::SensorInvalid;
            fault_latched_ = true;
            latched_fault_ = EngineFaultCode::SensorInvalid;
        }
        return;
    }

    const double temperature_c = last_temperature_c_.value();

    if (state_ == EngineStateId::Initializing) {
        state_ = EngineStateId::Standby;
        if (!fault_latched_) {
            fault_ = EngineFaultCode::None;
        }
        return;
    }

    if (state_ == EngineStateId::Fault) {
        fault_ = latched_fault_;
        return;
    }

    if (state_ == EngineStateId::Running) {
        if (temperature_c >= kCriticalTempC) {
            state_ = EngineStateId::Fault;
            fault_ = EngineFaultCode::OvertempCritical;
            fault_latched_ = true;
            latched_fault_ = EngineFaultCode::OvertempCritical;
        } else if (temperature_c >= kWarningTempC) {
            state_ = EngineStateId::Warning;
            fault_ = EngineFaultCode::OvertempWarning;
        }
        return;
    }

    if (state_ == EngineStateId::Warning) {
        if (temperature_c >= kCriticalTempC) {
            state_ = EngineStateId::Fault;
            fault_ = EngineFaultCode::OvertempCritical;
            fault_latched_ = true;
            latched_fault_ = EngineFaultCode::OvertempCritical;
        } else if (temperature_c <= kRecoveryTempC) {
            state_ = EngineStateId::Running;
            fault_ = EngineFaultCode::None;
        }
    }
}

std::uint16_t EngineEcu::cooling_duty_from_temperature(double temperature_c) const {
    const double clamped = std::min(115.0, std::max(20.0, temperature_c));
    const double duty = 200.0 + ((clamped - 20.0) / 95.0) * 800.0;
    return static_cast<std::uint16_t>(std::lround(std::min(1000.0, std::max(0.0, duty))));
}

void EngineEcu::write_outputs() {
    const double temperature_c = last_temperature_c_.value_or(20.0);
    std::uint16_t cooling = 0;
    std::uint16_t throttle = 0;

    if (state_ == EngineStateId::Running || state_ == EngineStateId::Warning) {
        cooling = cooling_duty_from_temperature(temperature_c);
        throttle = static_cast<std::uint16_t>(std::lround(throttle_percent_ * 10.0));
    } else if (state_ == EngineStateId::Fault) {
        cooling = cooling_duty_from_temperature(temperature_c);
        throttle = 0;
    }

    vtel_hal_pwm_set(as_c_context(&hal_), VTEL_HAL_PWM_COOLING, cooling);
    vtel_hal_pwm_set(as_c_context(&hal_), VTEL_HAL_PWM_THROTTLE, throttle);
}

void EngineEcu::run_control() {
    ++control_steps_;
    observe_temperature();
    while (!commands_.empty()) {
        const EcuCommand command = commands_.front();
        commands_.pop_front();
        apply_command(command);
        if (command == EcuCommand::Reset) {
            break;
        }
    }
    write_outputs();
}

void EngineEcu::publish_can() {
    EngineEcuSignals signals;
    signals.state = state_;
    signals.fault = fault_latched_ ? latched_fault_ : fault_;
    signals.rpm = rpm_to_u16(last_rpm_.value_or(0.0));
    signals.temperature_centi_deg_c = temperature_to_centi(last_temperature_c_.value_or(20.0));
    signals.sequence = sequence_;

    const CanFrame frame = encode_engine_ecu_frame(signals);
    ++publish_attempts_;
    publish_hal_frame(hal_, frame);
    publish_hal_frame(hal_, encode_j1939_engine_status(signals));
    sequence_ = next_sequence(sequence_);
}

void EngineEcu::run_diagnostics() {
    ++diagnostic_cycles_;
}

void EngineEcu::poll_diagnostic_requests() {
    for (;;) {
        CanFrame frame;
        if (hal_.can_receive(&frame) != VTEL_HAL_OK) {
            break;
        }
        UdsEngineView view;
        view.state = state_;
        view.fault = fault_latched_ ? latched_fault_ : fault_;
        view.fault_latched = fault_latched_;
        view.rpm = rpm_to_u16(last_rpm_.value_or(0.0));
        view.temperature_centi_deg_c = temperature_to_centi(last_temperature_c_.value_or(20.0));
        view.temperature_c = last_temperature_c_.value_or(20.0);
        view.sample_valid = sample_valid_;
        const UdsHandleResult handled = handle_engine_uds_request(frame, view, uds_session_);
        if (!handled.handled) {
            continue;
        }
        last_diagnostic_summary_ = handled.summary;
        if (handled.clear_requested) {
            apply_command(EcuCommand::ClearFault);
        }
        if (handled.response.has_value()) {
            publish_hal_frame(hal_, handled.response.value());
        }
    }
}

}  // namespace vtel
