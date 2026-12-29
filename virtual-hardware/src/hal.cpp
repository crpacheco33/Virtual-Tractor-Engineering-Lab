#include "vtel/hal_context.hpp"

#include <algorithm>
#include <cmath>

namespace vtel {
namespace {

std::uint16_t scale_to_adc(double value, double min_value, double max_value) {
    const double clamped = std::min(max_value, std::max(min_value, value));
    const double scaled = ((clamped - min_value) / (max_value - min_value)) * static_cast<double>(kAdcMaxRaw);
    const long rounded = std::lround(scaled);
    if (rounded < 0) {
        return 0;
    }
    if (rounded > static_cast<long>(kAdcMaxRaw)) {
        return kAdcMaxRaw;
    }
    return static_cast<std::uint16_t>(rounded);
}

double scale_from_adc(std::uint16_t raw, double min_value, double max_value) {
    const std::uint16_t clamped = std::min(raw, kAdcMaxRaw);
    return min_value + (static_cast<double>(clamped) / static_cast<double>(kAdcMaxRaw)) * (max_value - min_value);
}

}  // namespace

std::uint16_t temperature_to_adc_raw(double temperature_c) {
    return scale_to_adc(temperature_c, kAdcTempMinC, kAdcTempMaxC);
}

double adc_raw_to_temperature(std::uint16_t raw) {
    return scale_from_adc(raw, kAdcTempMinC, kAdcTempMaxC);
}

std::uint16_t rpm_to_adc_raw(double rpm) {
    return scale_to_adc(rpm, 0.0, 8000.0);
}

double adc_raw_to_rpm(std::uint16_t raw) {
    return scale_from_adc(raw, 0.0, 8000.0);
}

std::uint16_t speed_to_adc_raw(double speed_kph) {
    return scale_to_adc(speed_kph, 0.0, kAdcSpeedMaxKph);
}

double adc_raw_to_speed(std::uint16_t raw) {
    return scale_from_adc(raw, 0.0, kAdcSpeedMaxKph);
}

std::uint16_t pressure_to_adc_raw(double pressure_bar) {
    return scale_to_adc(pressure_bar, 0.0, kAdcPressureMaxBar);
}

double adc_raw_to_pressure(std::uint16_t raw) {
    return scale_from_adc(raw, 0.0, kAdcPressureMaxBar);
}

HalContext::HalContext(HalProfile profile) : profile_(profile) {}

void HalContext::attach_bus(VirtualCanBus* bus, std::optional<std::uint32_t> filter_id) {
    if (subscribed_ && bus_ != nullptr) {
        bus_->unsubscribe(subscriber_id_);
    }
    bus_ = bus;
    subscribed_ = false;
    subscriber_id_ = 0;
    if (bus_ != nullptr) {
        subscriber_id_ = bus_->subscribe(filter_id);
        subscribed_ = true;
    }
}

void HalContext::sample_temperature(double temperature_c) {
    sampled_temperature_c_ = temperature_c;
}

void HalContext::sample_rpm(double rpm) {
    sampled_rpm_ = rpm;
}

void HalContext::sample_speed(double speed_kph) {
    sampled_speed_kph_ = speed_kph;
}

void HalContext::sample_pressure(double pressure_bar) {
    sampled_pressure_bar_ = pressure_bar;
}

void HalContext::sample_engine_running(bool running) {
    sampled_engine_running_ = running;
}

void HalContext::flush_tx() {
    if (bus_ == nullptr) {
        tx_drops_ += tx_queue_.size();
        tx_queue_.clear();
        return;
    }
    while (!tx_queue_.empty()) {
        const CanFrame frame = tx_queue_.front();
        tx_queue_.pop_front();
        if (!bus_->send(frame)) {
            ++tx_drops_;
        }
    }
}

void HalContext::reset_local_state() {
    sampled_temperature_c_ = 20.0;
    sampled_rpm_ = 0.0;
    sampled_speed_kph_ = 0.0;
    sampled_pressure_bar_ = 0.0;
    sampled_engine_running_ = false;
    cooling_pwm_permille_ = 0;
    throttle_pwm_permille_ = 0;
    valve_pwm_permille_ = 0;
    commanded_gear_ = 0;
    tx_queue_.clear();
    tx_drops_ = 0;
}

VtelHalStatus HalContext::adc_read(std::uint8_t channel, std::uint16_t* out_raw) const {
    if (out_raw == nullptr) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    if (profile_ == HalProfile::Engine || profile_ == HalProfile::VehicleControl) {
        if (channel == VTEL_HAL_ADC_COOLANT_TEMPERATURE && profile_ == HalProfile::Engine) {
            *out_raw = temperature_to_adc_raw(sampled_temperature_c_);
            return VTEL_HAL_OK;
        }
        if (channel == VTEL_HAL_ADC_ENGINE_RPM) {
            *out_raw = rpm_to_adc_raw(sampled_rpm_);
            return VTEL_HAL_OK;
        }
    }
    if (profile_ == HalProfile::Transmission) {
        if (channel == VTEL_HAL_ADC_ENGINE_RPM) {
            *out_raw = rpm_to_adc_raw(sampled_rpm_);
            return VTEL_HAL_OK;
        }
        if (channel == VTEL_HAL_ADC_VEHICLE_SPEED) {
            *out_raw = speed_to_adc_raw(sampled_speed_kph_);
            return VTEL_HAL_OK;
        }
    }
    if (profile_ == HalProfile::Hydraulic && channel == VTEL_HAL_ADC_HYDRAULIC_PRESSURE) {
        *out_raw = pressure_to_adc_raw(sampled_pressure_bar_);
        return VTEL_HAL_OK;
    }
    return VTEL_HAL_UNSUPPORTED_CHANNEL;
}

VtelHalStatus HalContext::gpio_read(std::uint8_t pin, std::uint8_t* out_level) const {
    if (out_level == nullptr) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    if ((profile_ == HalProfile::VehicleControl || profile_ == HalProfile::Hydraulic) &&
        pin == VTEL_HAL_GPIO_ENGINE_RUNNING) {
        *out_level = sampled_engine_running_ ? 1 : 0;
        return VTEL_HAL_OK;
    }
    if (profile_ == HalProfile::Transmission && pin <= VTEL_HAL_GPIO_GEAR_BIT2) {
        *out_level = static_cast<std::uint8_t>((static_cast<unsigned>(commanded_gear_) >> pin) & 0x01u);
        return VTEL_HAL_OK;
    }
    return VTEL_HAL_UNSUPPORTED_CHANNEL;
}

VtelHalStatus HalContext::gpio_write(std::uint8_t pin, std::uint8_t level) {
    if (level > 1) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    if (profile_ != HalProfile::Transmission || pin > VTEL_HAL_GPIO_GEAR_BIT2) {
        return VTEL_HAL_UNSUPPORTED_CHANNEL;
    }
    const std::uint8_t mask = static_cast<std::uint8_t>(1u << pin);
    if (level == 1) {
        commanded_gear_ = static_cast<std::uint8_t>(commanded_gear_ | mask);
    } else {
        commanded_gear_ = static_cast<std::uint8_t>(commanded_gear_ & static_cast<std::uint8_t>(~mask));
    }
    return VTEL_HAL_OK;
}

VtelHalStatus HalContext::pwm_set(std::uint8_t channel, std::uint16_t duty_permille) {
    if (duty_permille > 1000) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    if (profile_ == HalProfile::Engine) {
        if (channel == VTEL_HAL_PWM_COOLING) {
            cooling_pwm_permille_ = duty_permille;
            return VTEL_HAL_OK;
        }
        if (channel == VTEL_HAL_PWM_THROTTLE) {
            throttle_pwm_permille_ = duty_permille;
            return VTEL_HAL_OK;
        }
    }
    if (profile_ == HalProfile::Hydraulic && channel == VTEL_HAL_PWM_HYDRAULIC_VALVE) {
        valve_pwm_permille_ = duty_permille;
        return VTEL_HAL_OK;
    }
    return VTEL_HAL_UNSUPPORTED_CHANNEL;
}

VtelHalStatus HalContext::can_send(const CanFrame& frame) {
    if (tx_queue_.size() >= kHalTxCapacity) {
        ++tx_drops_;
        return VTEL_HAL_OK;
    }
    tx_queue_.push_back(frame);
    return VTEL_HAL_OK;
}

VtelHalStatus HalContext::can_receive(CanFrame* out_frame) {
    if (out_frame == nullptr) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    if (bus_ == nullptr || !subscribed_) {
        return VTEL_HAL_EMPTY;
    }
    const auto frame = bus_->receive(subscriber_id_);
    if (!frame.has_value()) {
        return VTEL_HAL_EMPTY;
    }
    *out_frame = frame.value();
    return VTEL_HAL_OK;
}

VtelHalContext* as_c_context(HalContext* context) {
    return reinterpret_cast<VtelHalContext*>(context);
}

HalContext* as_cpp_context(VtelHalContext* context) {
    return reinterpret_cast<HalContext*>(context);
}

}  // namespace vtel

extern "C" {

VtelHalStatus vtel_hal_adc_read(VtelHalContext* ctx, uint8_t channel, uint16_t* out_raw) {
    if (ctx == nullptr) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    return vtel::as_cpp_context(ctx)->adc_read(channel, out_raw);
}

VtelHalStatus vtel_hal_gpio_read(VtelHalContext* ctx, uint8_t pin, uint8_t* out_level) {
    if (ctx == nullptr) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    return vtel::as_cpp_context(ctx)->gpio_read(pin, out_level);
}

VtelHalStatus vtel_hal_gpio_write(VtelHalContext* ctx, uint8_t pin, uint8_t level) {
    if (ctx == nullptr) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    return vtel::as_cpp_context(ctx)->gpio_write(pin, level);
}

VtelHalStatus vtel_hal_pwm_set(VtelHalContext* ctx, uint8_t channel, uint16_t duty_permille) {
    if (ctx == nullptr) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    return vtel::as_cpp_context(ctx)->pwm_set(channel, duty_permille);
}

VtelHalStatus vtel_hal_can_send(VtelHalContext* ctx, const VtelCanFrameC* frame) {
    if (ctx == nullptr || frame == nullptr) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    vtel::CanFrame converted;
    converted.id = frame->id;
    converted.format = frame->format == 1 ? vtel::FrameFormat::Extended : vtel::FrameFormat::Standard;
    converted.dlc = frame->dlc;
    for (std::uint8_t i = 0; i < 8; ++i) {
        converted.data[i] = frame->data[i];
    }
    return vtel::as_cpp_context(ctx)->can_send(converted);
}

VtelHalStatus vtel_hal_can_receive(VtelHalContext* ctx, VtelCanFrameC* out_frame) {
    if (ctx == nullptr || out_frame == nullptr) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    vtel::CanFrame converted;
    const VtelHalStatus status = vtel::as_cpp_context(ctx)->can_receive(&converted);
    if (status != VTEL_HAL_OK) {
        return status;
    }
    out_frame->id = converted.id;
    out_frame->format = converted.format == vtel::FrameFormat::Extended ? 1 : 0;
    out_frame->dlc = converted.dlc;
    for (std::uint8_t i = 0; i < 8; ++i) {
        out_frame->data[i] = converted.data[i];
    }
    return VTEL_HAL_OK;
}

}
