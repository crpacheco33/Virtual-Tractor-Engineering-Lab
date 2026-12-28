#include "doctest.h"

#include "vtel/can_frame.hpp"
#include "vtel/hal.h"
#include "vtel/hal_context.hpp"
#include "vtel/laboratory.hpp"

TEST_CASE("transmission HAL contexts expose independent gear GPIO") {
    vtel::HalContext first(vtel::HalProfile::Transmission);
    vtel::HalContext second(vtel::HalProfile::Transmission);
    CHECK(vtel_hal_gpio_write(vtel::as_c_context(&first), VTEL_HAL_GPIO_GEAR_BIT0, 1) == VTEL_HAL_OK);
    CHECK(vtel_hal_gpio_write(vtel::as_c_context(&first), VTEL_HAL_GPIO_GEAR_BIT1, 1) == VTEL_HAL_OK);
    CHECK(first.commanded_gear() == 3);
    CHECK(second.commanded_gear() == 0);
}

TEST_CASE("engine HAL still rejects GPIO writes") {
    vtel::HalContext engine;
    CHECK(vtel_hal_gpio_write(vtel::as_c_context(&engine), 0, 1) == VTEL_HAL_UNSUPPORTED_CHANNEL);
}

TEST_CASE("educational transmission and hydraulic frames decode") {
    vtel::TransmissionEcuSignals transmission;
    transmission.state = vtel::EngineStateId::Running;
    transmission.gear = 2;
    transmission.rpm = 1800;
    transmission.speed_centi_kph = 1260;
    transmission.sequence = 7;
    const auto encoded_transmission = vtel::encode_transmission_ecu_frame(transmission);
    const auto decoded_transmission = vtel::decode_transmission_ecu_frame(encoded_transmission);
    REQUIRE(decoded_transmission.quality == vtel::DecodeQuality::Good);
    CHECK(decoded_transmission.signals.gear == 2);
    CHECK(decoded_transmission.signals.sequence == 7);

    vtel::HydraulicEcuSignals hydraulic;
    hydraulic.state = vtel::EngineStateId::Running;
    hydraulic.pressure_centi_bar = 4000;
    hydraulic.valve_permille = 750;
    hydraulic.sequence = 3;
    const auto encoded_hydraulic = vtel::encode_hydraulic_ecu_frame(hydraulic);
    const auto decoded_hydraulic = vtel::decode_hydraulic_ecu_frame(encoded_hydraulic);
    REQUIRE(decoded_hydraulic.quality == vtel::DecodeQuality::Good);
    CHECK(decoded_hydraulic.signals.pressure_centi_bar == 4000);
}

TEST_CASE("P4 laboratory couples additional ECUs to the plant through HAL") {
    vtel::Laboratory lab;
    lab.reset(1);
    lab.engine_start();
    lab.set_throttle_percent(60.0);
    lab.step_n(80);

    CHECK(lab.ecu().control_steps() == 80);
    CHECK(lab.transmission().control_steps() > 0);
    CHECK(lab.hydraulic().control_steps() > 0);
    CHECK(lab.vcu().control_steps() > 0);
    CHECK(lab.plant().read_snapshot().engine_running);
    CHECK(lab.hydraulic().valve_permille() > 0);
    CHECK(lab.plant().read_snapshot().hydraulic_pressure_bar > 1.0);
    CHECK(lab.transmission().gear() >= 1);

    bool saw_engine = false;
    bool saw_transmission = false;
    bool saw_hydraulic = false;
    bool saw_vcu = false;
    while (const auto frame = lab.receive_pipeline()) {
        if (frame->id == vtel::kEngineEcuFrameId) {
            saw_engine = true;
        } else if (frame->id == vtel::kTransmissionEcuFrameId) {
            saw_transmission = vtel::decode_transmission_ecu_frame(*frame).quality == vtel::DecodeQuality::Good;
        } else if (frame->id == vtel::kHydraulicEcuFrameId) {
            saw_hydraulic = vtel::decode_hydraulic_ecu_frame(*frame).quality == vtel::DecodeQuality::Good;
        } else if (frame->id == vtel::kVehicleControlFrameId) {
            saw_vcu = vtel::decode_vehicle_control_frame(*frame).quality == vtel::DecodeQuality::Good;
        }
    }
    CHECK(saw_engine);
    CHECK(saw_transmission);
    CHECK(saw_hydraulic);
    CHECK(saw_vcu);

    const auto tasks = lab.firmware_tasks();
    REQUIRE(tasks.size() >= 4);
    CHECK(tasks.front().model == "freertos-posix-host");
    CHECK(tasks.front().run_count > 0);
}

TEST_CASE("cooling-loss FAULT still latches on the FreeRTOS Engine ECU target") {
    vtel::Laboratory lab;
    lab.reset(1);
    lab.set_load_percent(40.0);
    lab.engine_start();
    lab.set_throttle_percent(80.0);
    lab.step_n(30);
    lab.inject_cooling_loss();

    bool saw_fault = false;
    for (int i = 0; i < 20000; ++i) {
        lab.step();
        if (lab.ecu().state() == vtel::EngineStateId::Fault) {
            saw_fault = true;
            break;
        }
    }
    CHECK(saw_fault);
    CHECK(lab.ecu().fault_latched());
}
