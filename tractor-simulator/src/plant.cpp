#include "vtel/plant.hpp"

#include <algorithm>
#include <cmath>

namespace vtel {
namespace {

double clamp_range(double value, double low, double high) {
    return std::min(high, std::max(low, value));
}

}  // namespace

void Plant::reset(std::uint64_t seed) {
    seed_ = seed;
    rng_.seed(seed_);
    engine_running_ = false;
    cooling_loss_ = false;
    load_percent_ = 0.0;
    rpm_ = 0.0;
    temperature_c_ = 20.0;
    fuel_level_percent_ = 100.0;
    cooling_pwm_permille_ = 0;
    throttle_pwm_permille_ = 0;
    gear_ = 1;
    hydraulic_valve_permille_ = 0;
}

void Plant::set_engine_running(bool running) {
    engine_running_ = running;
}

void Plant::set_load_percent(double load_percent) {
    load_percent_ = clamp_range(load_percent, 0.0, 100.0);
}

void Plant::apply_actuators(std::uint16_t cooling_pwm_permille, std::uint16_t throttle_pwm_permille) {
    cooling_pwm_permille_ = std::min<std::uint16_t>(cooling_pwm_permille, 1000);
    throttle_pwm_permille_ = std::min<std::uint16_t>(throttle_pwm_permille, 1000);
}

void Plant::apply_transmission_gear(std::uint8_t gear) {
    gear_ = gear > 4 ? 4 : gear;
}

void Plant::apply_hydraulic_valve(std::uint16_t valve_pwm_permille) {
    hydraulic_valve_permille_ = std::min<std::uint16_t>(valve_pwm_permille, 1000);
}

void Plant::inject_fault(PlantFault fault) {
    if (fault == PlantFault::CoolingLoss) {
        cooling_loss_ = true;
    }
}

void Plant::clear_fault(PlantFault fault) {
    if (fault == PlantFault::CoolingLoss) {
        cooling_loss_ = false;
    }
}

void Plant::step(std::uint64_t delta_ns) {
    const double dt = static_cast<double>(delta_ns) / 1'000'000'000.0;
    const double throttle_percent = static_cast<double>(throttle_pwm_permille_) / 10.0;

    double rpm_target = 0.0;
    if (engine_running_) {
        rpm_target = 800.0 + 22.0 * throttle_percent - 4.0 * load_percent_;
        rpm_target = clamp_range(rpm_target, 800.0, 3000.0);
    }

    const double alpha = std::min(1.0, dt / 0.20);
    rpm_ += (rpm_target - rpm_) * alpha;

    const double heat = engine_running_
                            ? (1.80 + 0.80 * rpm_ / 1000.0 + 1.20 * load_percent_ / 100.0)
                            : 0.0;
    const double base_gain = cooling_loss_ ? 0.008 : 0.050;
    const double pwm_scale = 0.25 + 0.75 * (static_cast<double>(cooling_pwm_permille_) / 1000.0);
    const double rejection = (base_gain * pwm_scale) * (temperature_c_ - 20.0);
    const double noise = -0.002 + rng_.next_unit() * 0.004;
    temperature_c_ += (heat - rejection) * dt + noise;

    if (engine_running_) {
        fuel_level_percent_ = std::max(0.0, fuel_level_percent_ - (rpm_ / 1000.0) * dt * 0.02);
    }
}

PlantSnapshot Plant::read_snapshot() const {
    PlantSnapshot snapshot;
    snapshot.engine_rpm = rpm_;
    snapshot.coolant_temperature_c = temperature_c_;
    snapshot.engine_load_percent = engine_running_ ? load_percent_ : 0.0;
    double gear_ratio = 0.0;
    switch (gear_) {
        case 1:
            gear_ratio = 0.004;
            break;
        case 2:
            gear_ratio = 0.007;
            break;
        case 3:
            gear_ratio = 0.010;
            break;
        case 4:
            gear_ratio = 0.013;
            break;
        default:
            gear_ratio = 0.0;
            break;
    }
    snapshot.vehicle_speed_kph = engine_running_ ? rpm_ * gear_ratio : 0.0;
    snapshot.fuel_level_percent = fuel_level_percent_;
    snapshot.battery_voltage_v = engine_running_ ? 13.8 : 12.4;
    const double pump_bar = engine_running_ ? (20.0 + rpm_ / 100.0) : 0.0;
    snapshot.hydraulic_pressure_bar = pump_bar * (static_cast<double>(hydraulic_valve_permille_) / 1000.0);
    snapshot.engine_running = engine_running_;
    snapshot.cooling_loss = cooling_loss_;
    snapshot.gear = gear_;
    snapshot.hydraulic_valve_permille = hydraulic_valve_permille_;
    return snapshot;
}

}  // namespace vtel
