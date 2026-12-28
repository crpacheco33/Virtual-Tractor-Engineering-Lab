#include "vtel/hal_context.hpp"

#include <algorithm>
#include <cmath>

namespace vtel {

std::uint16_t temperature_to_adc_raw(double temperature_c) {
    const double clamped = std::min(kAdcTempMaxC, std::max(kAdcTempMinC, temperature_c));
    const double scaled = ((clamped - kAdcTempMinC) / (kAdcTempMaxC - kAdcTempMinC)) *
                          static_cast<double>(kAdcMaxRaw);
    const long rounded = std::lround(scaled);
    if (rounded < 0) {
        return 0;
    }
    if (rounded > static_cast<long>(kAdcMaxRaw)) {
        return kAdcMaxRaw;
    }
    return static_cast<std::uint16_t>(rounded);
}

double adc_raw_to_temperature(std::uint16_t raw) {
    const std::uint16_t clamped = std::min(raw, kAdcMaxRaw);
    return kAdcTempMinC + (static_cast<double>(clamped) / static_cast<double>(kAdcMaxRaw)) *
                              (kAdcTempMaxC - kAdcTempMinC);
}

std::uint16_t rpm_to_adc_raw(double rpm) {
    const double clamped = std::min(8000.0, std::max(0.0, rpm));
    const double scaled = (clamped / 8000.0) * static_cast<double>(kAdcMaxRaw);
    const long rounded = std::lround(scaled);
    if (rounded < 0) {
        return 0;
    }
    if (rounded > static_cast<long>(kAdcMaxRaw)) {
        return kAdcMaxRaw;
    }
    return static_cast<std::uint16_t>(rounded);
}

double adc_raw_to_rpm(std::uint16_t raw) {
    const std::uint16_t clamped = std::min(raw, kAdcMaxRaw);
    return (static_cast<double>(clamped) / static_cast<double>(kAdcMaxRaw)) * 8000.0;
}

void HalContext::attach_bus(VirtualCanBus* bus) {
    if (subscribed_ && bus_ != nullptr) {
        bus_->unsubscribe(subscriber_id_);
    }
    bus_ = bus;
    subscribed_ = false;
    subscriber_id_ = 0;
    if (bus_ != nullptr) {
        subscriber_id_ = bus_->subscribe(kEngineEcuFrameId);
        subscribed_ = true;
    }
}

void HalContext::sample_temperature(double temperature_c) {
    sampled_temperature_c_ = temperature_c;
}

void HalContext::sample_rpm(double rpm) {
    sampled_rpm_ = rpm;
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
    cooling_pwm_permille_ = 0;
    throttle_pwm_permille_ = 0;
    tx_queue_.clear();
    tx_drops_ = 0;
}

VtelHalStatus HalContext::adc_read(std::uint8_t channel, std::uint16_t* out_raw) const {
    if (out_raw == nullptr) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    if (channel == VTEL_HAL_ADC_COOLANT_TEMPERATURE) {
        *out_raw = temperature_to_adc_raw(sampled_temperature_c_);
        return VTEL_HAL_OK;
    }
    if (channel == VTEL_HAL_ADC_ENGINE_RPM) {
        *out_raw = rpm_to_adc_raw(sampled_rpm_);
        return VTEL_HAL_OK;
    }
    return VTEL_HAL_UNSUPPORTED_CHANNEL;
}

VtelHalStatus HalContext::gpio_read(std::uint8_t, std::uint8_t* out_level) const {
    if (out_level == nullptr) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    return VTEL_HAL_UNSUPPORTED_CHANNEL;
}

VtelHalStatus HalContext::gpio_write(std::uint8_t, std::uint8_t) {
    return VTEL_HAL_UNSUPPORTED_CHANNEL;
}

VtelHalStatus HalContext::pwm_set(std::uint8_t channel, std::uint16_t duty_permille) {
    if (duty_permille > 1000) {
        return VTEL_HAL_INVALID_ARGUMENT;
    }
    if (channel == VTEL_HAL_PWM_COOLING) {
        cooling_pwm_permille_ = duty_permille;
        return VTEL_HAL_OK;
    }
    if (channel == VTEL_HAL_PWM_THROTTLE) {
        throttle_pwm_permille_ = duty_permille;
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
    converted.format = vtel::FrameFormat::Standard;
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
    out_frame->dlc = converted.dlc;
    for (std::uint8_t i = 0; i < 8; ++i) {
        out_frame->data[i] = converted.data[i];
    }
    return VTEL_HAL_OK;
}

}
