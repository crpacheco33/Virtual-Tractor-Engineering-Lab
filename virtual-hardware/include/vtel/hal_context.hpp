#pragma once

#include "vtel/can_frame.hpp"
#include "vtel/hal.h"
#include "vtel/virtual_can_bus.hpp"

#include <cstdint>
#include <deque>
#include <optional>

namespace vtel {

inline constexpr double kAdcTempMinC = -40.0;
inline constexpr double kAdcTempMaxC = 150.0;
inline constexpr double kAdcSpeedMaxKph = 80.0;
inline constexpr double kAdcPressureMaxBar = 250.0;
inline constexpr std::uint16_t kAdcMaxRaw = 4095;
inline constexpr std::size_t kHalTxCapacity = 16;

enum class HalProfile {
    Engine = 0,
    Transmission = 1,
    Hydraulic = 2,
    VehicleControl = 3
};

std::uint16_t temperature_to_adc_raw(double temperature_c);
double adc_raw_to_temperature(std::uint16_t raw);
std::uint16_t rpm_to_adc_raw(double rpm);
double adc_raw_to_rpm(std::uint16_t raw);
std::uint16_t speed_to_adc_raw(double speed_kph);
double adc_raw_to_speed(std::uint16_t raw);
std::uint16_t pressure_to_adc_raw(double pressure_bar);
double adc_raw_to_pressure(std::uint16_t raw);

class HalContext {
public:
    explicit HalContext(HalProfile profile = HalProfile::Engine);

    void attach_bus(VirtualCanBus* bus, std::optional<std::uint32_t> filter_id = kEngineEcuFrameId);
    void sample_temperature(double temperature_c);
    void sample_rpm(double rpm);
    void sample_speed(double speed_kph);
    void sample_pressure(double pressure_bar);
    void sample_engine_running(bool running);
    std::uint16_t cooling_pwm_permille() const { return cooling_pwm_permille_; }
    std::uint16_t throttle_pwm_permille() const { return throttle_pwm_permille_; }
    std::uint16_t valve_pwm_permille() const { return valve_pwm_permille_; }
    std::uint8_t commanded_gear() const { return commanded_gear_; }
    std::uint64_t tx_drop_count() const { return tx_drops_; }
    HalProfile profile() const { return profile_; }
    void flush_tx();
    void reset_local_state();

    VtelHalStatus adc_read(std::uint8_t channel, std::uint16_t* out_raw) const;
    VtelHalStatus gpio_read(std::uint8_t pin, std::uint8_t* out_level) const;
    VtelHalStatus gpio_write(std::uint8_t pin, std::uint8_t level);
    VtelHalStatus pwm_set(std::uint8_t channel, std::uint16_t duty_permille);
    VtelHalStatus can_send(const CanFrame& frame);
    VtelHalStatus can_receive(CanFrame* out_frame);

private:
    HalProfile profile_ = HalProfile::Engine;
    VirtualCanBus* bus_ = nullptr;
    VirtualCanBus::SubscriberId subscriber_id_ = 0;
    bool subscribed_ = false;
    double sampled_temperature_c_ = 20.0;
    double sampled_rpm_ = 0.0;
    double sampled_speed_kph_ = 0.0;
    double sampled_pressure_bar_ = 0.0;
    bool sampled_engine_running_ = false;
    std::uint16_t cooling_pwm_permille_ = 0;
    std::uint16_t throttle_pwm_permille_ = 0;
    std::uint16_t valve_pwm_permille_ = 0;
    std::uint8_t commanded_gear_ = 0;
    std::deque<CanFrame> tx_queue_;
    std::uint64_t tx_drops_ = 0;
};

VtelHalContext* as_c_context(HalContext* context);
HalContext* as_cpp_context(VtelHalContext* context);

}  // namespace vtel
