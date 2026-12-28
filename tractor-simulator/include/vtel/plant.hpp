#pragma once

#include "vtel/pcg32.hpp"

#include <cstdint>

namespace vtel {

enum class PlantFault {
    None = 0,
    CoolingLoss = 1
};

struct PlantSnapshot {
    double engine_rpm = 0.0;
    double coolant_temperature_c = 20.0;
    double engine_load_percent = 0.0;
    double vehicle_speed_kph = 0.0;
    double fuel_level_percent = 100.0;
    double battery_voltage_v = 12.4;
    double hydraulic_pressure_bar = 0.0;
    bool engine_running = false;
    bool cooling_loss = false;
    std::uint8_t gear = 1;
    std::uint16_t hydraulic_valve_permille = 0;
};

class Plant {
public:
    void reset(std::uint64_t seed);
    void set_engine_running(bool running);
    void set_load_percent(double load_percent);
    void apply_actuators(std::uint16_t cooling_pwm_permille, std::uint16_t throttle_pwm_permille);
    void apply_transmission_gear(std::uint8_t gear);
    void apply_hydraulic_valve(std::uint16_t valve_pwm_permille);
    void inject_fault(PlantFault fault);
    void clear_fault(PlantFault fault);
    void step(std::uint64_t delta_ns);
    PlantSnapshot read_snapshot() const;

private:
    Pcg32 rng_{};
    std::uint64_t seed_ = 1;
    bool engine_running_ = false;
    bool cooling_loss_ = false;
    double load_percent_ = 0.0;
    double rpm_ = 0.0;
    double temperature_c_ = 20.0;
    double fuel_level_percent_ = 100.0;
    std::uint16_t cooling_pwm_permille_ = 0;
    std::uint16_t throttle_pwm_permille_ = 0;
    std::uint8_t gear_ = 1;
    std::uint16_t hydraulic_valve_permille_ = 0;
};

}  // namespace vtel
