#pragma once

#include "vtel/can_frame.hpp"
#include "vtel/hal_context.hpp"

#include <cstdint>
#include <optional>

namespace vtel {

class TransmissionEcu {
public:
    static constexpr std::uint64_t kControlPeriodNs = 20'000'000;
    static constexpr std::uint64_t kCanPeriodNs = 100'000'000;

    explicit TransmissionEcu(HalContext& hal);

    void reset();
    void run_control();
    void publish_can();

    EngineStateId state() const { return state_; }
    std::uint8_t gear() const { return gear_; }
    std::uint16_t sequence() const { return sequence_; }
    std::uint64_t control_steps() const { return control_steps_; }
    std::optional<double> last_rpm() const { return last_rpm_; }
    std::optional<double> last_speed_kph() const { return last_speed_kph_; }

private:
    void write_gear(std::uint8_t gear);
    std::uint8_t select_gear(double speed_kph) const;

    HalContext& hal_;
    EngineStateId state_ = EngineStateId::Initializing;
    std::uint8_t gear_ = 0;
    std::uint16_t sequence_ = 0;
    std::uint64_t control_steps_ = 0;
    std::optional<double> last_rpm_;
    std::optional<double> last_speed_kph_;
};

}  // namespace vtel
