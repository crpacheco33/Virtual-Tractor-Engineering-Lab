#include "doctest.h"

#include "vtel/can_frame.hpp"
#include "vtel/hal.h"
#include "vtel/hal_context.hpp"
#include "vtel/virtual_can_bus.hpp"

#include <array>
#include <cstdint>

namespace {

vtel::CanFrame frame_from_payload(const std::array<std::uint8_t, 8>& payload) {
    vtel::CanFrame frame;
    frame.id = vtel::kEngineEcuFrameId;
    frame.format = vtel::FrameFormat::Standard;
    frame.dlc = 8;
    frame.data = payload;
    return frame;
}

}  // namespace

TEST_CASE("golden educational frames decode") {
    const auto running = frame_from_payload({0x02, 0x00, 0x08, 0x07, 0xFC, 0x21, 0x2A, 0x00});
    const auto decoded_running = vtel::decode_engine_ecu_frame(running);
    REQUIRE(decoded_running.quality == vtel::DecodeQuality::Good);
    CHECK(decoded_running.signals.state == vtel::EngineStateId::Running);
    CHECK(decoded_running.signals.rpm == 1800);
    CHECK(decoded_running.signals.temperature_centi_deg_c == 8700);
    CHECK(decoded_running.signals.sequence == 42);

    const auto fault = frame_from_payload({0x04, 0x02, 0x08, 0x07, 0x50, 0x2D, 0x2B, 0x00});
    const auto decoded_fault = vtel::decode_engine_ecu_frame(fault);
    REQUIRE(decoded_fault.quality == vtel::DecodeQuality::Good);
    CHECK(decoded_fault.signals.state == vtel::EngineStateId::Fault);
    CHECK(decoded_fault.signals.fault == vtel::EngineFaultCode::OvertempCritical);
    CHECK(decoded_fault.signals.temperature_centi_deg_c == 11600);
}

TEST_CASE("invalid DLC is rejected") {
    vtel::CanFrame frame;
    frame.id = vtel::kEngineEcuFrameId;
    frame.format = vtel::FrameFormat::Standard;
    frame.dlc = 7;
    CHECK(vtel::decode_engine_ecu_frame(frame).quality == vtel::DecodeQuality::Invalid);
}

TEST_CASE("sequence wraps from 65535 to 0") {
    CHECK(vtel::next_sequence(65535) == 0);
}

TEST_CASE("ADC mapping round trip stays within one tenth of a degree") {
    const double temperature = 87.0;
    const auto raw = vtel::temperature_to_adc_raw(temperature);
    CHECK(vtel::adc_raw_to_temperature(raw) == doctest::Approx(temperature).epsilon(0.001));
}

TEST_CASE("HAL contexts keep independent PWM state and reject GPIO") {
    vtel::HalContext first;
    vtel::HalContext second;
    CHECK(vtel_hal_pwm_set(vtel::as_c_context(&first), VTEL_HAL_PWM_THROTTLE, 400) == VTEL_HAL_OK);
    CHECK(first.throttle_pwm_permille() == 400);
    CHECK(second.throttle_pwm_permille() == 0);

    std::uint8_t level = 1;
    CHECK(vtel_hal_gpio_read(vtel::as_c_context(&first), 0, &level) == VTEL_HAL_UNSUPPORTED_CHANNEL);
    CHECK(vtel_hal_gpio_write(vtel::as_c_context(&first), 0, 1) == VTEL_HAL_UNSUPPORTED_CHANNEL);
}

TEST_CASE("subscriber queue drops newest frames and counts them") {
    vtel::VirtualCanBus bus;
    const auto subscriber = bus.subscribe(vtel::kEngineEcuFrameId);
    const auto running = frame_from_payload({0x02, 0x00, 0x08, 0x07, 0xFC, 0x21, 0x2A, 0x00});
    for (int i = 0; i < 40; ++i) {
        CHECK(bus.send(running));
    }
    CHECK(bus.queue_depth(subscriber) == vtel::kSubscriberQueueCapacity);
    CHECK(bus.drop_count(subscriber) == 8);
}

TEST_CASE("two endpoints exchange a known frame") {
    vtel::VirtualCanBus bus;
    const auto subscriber = bus.subscribe(vtel::kEngineEcuFrameId);
    const auto running = frame_from_payload({0x02, 0x00, 0x08, 0x07, 0xFC, 0x21, 0x2A, 0x00});
    CHECK(bus.send(running));
    const auto received = bus.receive(subscriber);
    REQUIRE(received.has_value());
    CHECK(received->data[6] == 0x2A);
}
