#pragma once

#include "vtel/can_frame.hpp"
#include "vtel/j1939.hpp"

#include <cstdint>
#include <string>

namespace vtel {

struct IsobusName {
    std::uint32_t identity_number = 0;
    std::uint16_t manufacturer_code = 0x7FE;
    std::uint8_t ecu_instance = 0;
    std::uint8_t function_instance = 0;
    std::uint8_t function = 0;
    std::uint8_t vehicle_system = 0;
    std::uint8_t industry_group = 2;
    bool arbitrary_address_capable = true;
};

struct ImplementStatusSignals {
    std::uint8_t implement_state = 0;
    std::uint8_t flags = 0;
    std::uint16_t pressure_centi_bar = 0;
    std::uint16_t speed_centi_kph = 0;
    std::uint16_t sequence = 0;
};

struct IsobusDecodeResult {
    DecodeQuality quality = DecodeQuality::Invalid;
    J1939IdFields id{};
    IsobusName name{};
    ImplementStatusSignals implement{};
    std::string reason;
};

IsobusName educational_engine_name();
IsobusName educational_implement_name();
CanFrame encode_address_claim(std::uint8_t source_address, const IsobusName& name);
CanFrame encode_implement_status(const ImplementStatusSignals& signals);
IsobusDecodeResult decode_isobus_frame(const CanFrame& frame);
bool isobus_frame_is_valid(const CanFrame& frame);

class IsobusLearningNode {
public:
    void reset();
    CanFrame claim_frame() const;
    CanFrame publish_status(bool engine_running, double pressure_bar, double speed_kph);

    std::uint16_t sequence() const { return sequence_; }
    bool claimed() const { return claimed_; }
    void mark_claimed() { claimed_ = true; }

private:
    std::uint16_t sequence_ = 0;
    bool claimed_ = false;
};

}  // namespace vtel
