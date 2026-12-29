#include "doctest.h"

#include "vtel/isobus.hpp"
#include "vtel/j1939.hpp"
#include "vtel/laboratory.hpp"
#include "vtel/pipeline_runtime.hpp"
#include "vtel/processing_node.hpp"
#include "vtel/protocol_frames.hpp"
#include "vtel/socketcan_adapter.hpp"
#include "vtel/uds.hpp"

TEST_CASE("educational J1939 engine status round trip matches the golden payload") {
    vtel::EngineEcuSignals signals;
    signals.state = vtel::EngineStateId::Running;
    signals.fault = vtel::EngineFaultCode::None;
    signals.rpm = 1800;
    signals.temperature_centi_deg_c = 8700;
    signals.sequence = 42;
    const auto frame = vtel::encode_j1939_engine_status(signals);
    CHECK(frame.format == vtel::FrameFormat::Extended);
    CHECK(vtel::decode_j1939_id(frame.id).pgn == vtel::kJ1939PgnEngineStatus);
    CHECK(vtel::decode_j1939_id(frame.id).source_address == vtel::kJ1939EngineAddress);
    const auto decoded = vtel::decode_j1939_frame(frame);
    REQUIRE(decoded.quality == vtel::DecodeQuality::Good);
    CHECK(decoded.engine.rpm == 1800);
    CHECK(decoded.engine.temperature_centi_deg_c == 8700);
    CHECK(decoded.engine.sequence == 42);
    CHECK(vtel::laboratory_frame_is_accepted(frame));
}

TEST_CASE("J1939 decoder rejects a truncated educational frame") {
    auto frame = vtel::encode_j1939_engine_status(vtel::EngineEcuSignals{});
    frame.dlc = 7;
    CHECK(vtel::decode_j1939_frame(frame).quality == vtel::DecodeQuality::Invalid);
    CHECK_FALSE(vtel::laboratory_frame_is_accepted(frame));
}

TEST_CASE("UDS fixtures cover a positive DID read and an unknown identifier") {
    vtel::UdsEngineView view;
    view.state = vtel::EngineStateId::Running;
    view.rpm = 1600;
    view.temperature_centi_deg_c = 8700;
    view.temperature_c = 87.0;
    view.sample_valid = true;
    vtel::UdsSession session;

    const auto positive = vtel::handle_engine_uds_request(vtel::make_uds_read_did_request(vtel::kUdsDidEngineRpm),
                                                         view, session);
    REQUIRE(positive.response.has_value());
    CHECK(positive.response->data[1] == 0x62);
    CHECK(positive.response->data[4] == 0x06);
    CHECK(positive.response->data[5] == 0x40);

    const auto unknown =
        vtel::handle_engine_uds_request(vtel::make_uds_read_did_request(0xF1FF), view, session);
    REQUIRE(unknown.response.has_value());
    CHECK(unknown.response->data[1] == vtel::kUdsNegativeResponse);
    CHECK(unknown.response->data[3] == vtel::kUdsNrcRequestOutOfRange);
}

TEST_CASE("ISOBUS address claim uses the educational NAME and global destination") {
    const auto frame = vtel::encode_address_claim(vtel::kJ1939ImplementAddress, vtel::educational_implement_name());
    const auto decoded = vtel::decode_isobus_frame(frame);
    REQUIRE(decoded.quality == vtel::DecodeQuality::Good);
    CHECK(decoded.id.pgn == vtel::kJ1939PgnAddressClaim);
    CHECK(decoded.id.source_address == vtel::kJ1939ImplementAddress);
    CHECK(decoded.name.manufacturer_code == 0x7FE);
    CHECK(decoded.name.identity_number == 0x2002);
}

TEST_CASE("cooling-loss FAULT is visible as a UDS DTC and clear is rejected while latched hot") {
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
    REQUIRE(saw_fault);

    while (lab.receive_pipeline()) {
    }
    CHECK(lab.inject_diagnostic_request(vtel::make_uds_read_dtc_request()));
    lab.step();

    bool saw_dtc = false;
    while (const auto frame = lab.receive_pipeline()) {
        if (frame->id == vtel::kUdsEngineResponseId && frame->data[1] == 0x59 && frame->data[0] >= 7) {
            const std::uint32_t dtc = (static_cast<std::uint32_t>(frame->data[4]) << 16u) |
                                      (static_cast<std::uint32_t>(frame->data[5]) << 8u) | frame->data[6];
            saw_dtc = dtc == vtel::kUdsDtcOvertempCritical;
        }
    }
    CHECK(saw_dtc);

    CHECK(lab.inject_diagnostic_request(vtel::make_uds_clear_dtc_request()));
    lab.step();
    bool saw_reject = false;
    while (const auto frame = lab.receive_pipeline()) {
        if (frame->id == vtel::kUdsEngineResponseId && frame->data[1] == vtel::kUdsNegativeResponse) {
            saw_reject = frame->data[3] == vtel::kUdsNrcConditionsNotCorrect;
        }
    }
    CHECK(saw_reject);
    CHECK(lab.ecu().fault_latched());
}

TEST_CASE("pipeline stores decoded J1939 and ISOBUS signals from a laboratory run") {
    vtel::PipelineRuntime runtime("/tmp/vtel-p5-pipeline.sqlite");
    REQUIRE(runtime.open());
    REQUIRE(runtime.start_run("p5", 1).accepted);
    runtime.engine_start();
    runtime.set_throttle_percent(50.0);
    runtime.step_n("p5-step", 40);
    const auto rows = runtime.query_current_run();
    bool saw_j1939_rpm = false;
    bool saw_isobus = false;
    for (const auto& row : rows) {
        if (row.signal == "j1939.engine.rpm") {
            saw_j1939_rpm = true;
        }
        if (row.signal == "isobus.claimed_address" || row.signal == "isobus.implement_state") {
            saw_isobus = true;
        }
    }
    CHECK(saw_j1939_rpm);
    CHECK(saw_isobus);
}

TEST_CASE("SocketCAN probe rejects a physical interface name and reports missing vcan honestly") {
    const auto physical = vtel::probe_socketcan("can0");
    CHECK_FALSE(physical.available);
    CHECK(physical.reason == "only virtual vcan interfaces are allowed");

    const auto virtual_bus = vtel::probe_socketcan("vcan0");
    CHECK(virtual_bus.interface_name == "vcan0");
    if (!virtual_bus.available) {
        CHECK_FALSE(virtual_bus.reason.empty());
    }
}
