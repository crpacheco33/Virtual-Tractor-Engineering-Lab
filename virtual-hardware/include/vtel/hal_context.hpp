#pragma once

#include "vtel/can_frame.hpp"
#include "vtel/hal.h"
#include "vtel/virtual_can_bus.hpp"

#include <cstdint>
#include <deque>

namespace vtel {

inline constexpr double kAdcTempMinC = -40.0;
inline constexpr double kAdcTempMaxC = 150.0;
inline constexpr std::uint16_t kAdcMaxRaw = 4095;
inline constexpr std::size_t kHalTxCapacity = 16;

std::uint16_t temperature_to_adc_raw(double temperature_c);
double adc_raw_to_temperature(std::uint16_t raw);
std::uint16_t rpm_to_adc_raw(double rpm);
double adc_raw_to_rpm(std::uint16_t raw);

class HalContext {
public:
    void attach_bus(VirtualCanBus* bus);
    void sample_temperature(double temperature_c);
    void sample_rpm(double rpm);
    std::uint16_t cooling_pwm_permille() const { return cooling_pwm_permille_; }
    std::uint16_t throttle_pwm_permille() const { return throttle_pwm_permille_; }
    std::uint64_t tx_drop_count() const { return tx_drops_; }
    void flush_tx();
    void reset_local_state();

    VtelHalStatus adc_read(std::uint8_t channel, std::uint16_t* out_raw) const;
    VtelHalStatus gpio_read(std::uint8_t pin, std::uint8_t* out_level) const;
    VtelHalStatus gpio_write(std::uint8_t pin, std::uint8_t level);
    VtelHalStatus pwm_set(std::uint8_t channel, std::uint16_t duty_permille);
    VtelHalStatus can_send(const CanFrame& frame);
    VtelHalStatus can_receive(CanFrame* out_frame);

private:
    VirtualCanBus* bus_ = nullptr;
    VirtualCanBus::SubscriberId subscriber_id_ = 0;
    bool subscribed_ = false;
    double sampled_temperature_c_ = 20.0;
    double sampled_rpm_ = 0.0;
    std::uint16_t cooling_pwm_permille_ = 0;
    std::uint16_t throttle_pwm_permille_ = 0;
    std::deque<CanFrame> tx_queue_;
    std::uint64_t tx_drops_ = 0;
};

VtelHalContext* as_c_context(HalContext* context);
HalContext* as_cpp_context(VtelHalContext* context);

}  // namespace vtel
