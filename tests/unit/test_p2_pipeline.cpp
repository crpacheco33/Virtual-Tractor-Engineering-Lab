#include "doctest.h"

#include "vtel/api_service.hpp"
#include "vtel/can_frame.hpp"
#include "vtel/ingest_node.hpp"
#include "vtel/pipeline_runtime.hpp"
#include "vtel/processing_node.hpp"
#include "vtel/sqlite_storage.hpp"

#include <array>
#include <cstdio>
#include <string>

namespace {

vtel::CanFrame golden_running_frame() {
    vtel::CanFrame frame;
    frame.id = vtel::kEngineEcuFrameId;
    frame.format = vtel::FrameFormat::Standard;
    frame.dlc = 8;
    frame.data = {0x02, 0x00, 0x08, 0x07, 0xFC, 0x21, 0x2A, 0x00};
    return frame;
}

std::string temp_db_path(const char* name) {
    return std::string("/tmp/") + name;
}

}  // namespace

TEST_CASE("ingest accepts a golden frame and rejects a malformed frame") {
    vtel::IngestNode ingest;
    CHECK(ingest.ingest(golden_running_frame(), "run-001", "engine-ecu-01", 0, 1));
    vtel::CanFrame bad = golden_running_frame();
    bad.dlc = 7;
    CHECK_FALSE(ingest.ingest(bad, "run-001", "engine-ecu-01", 0, 2));
    CHECK(ingest.accepted() == 1);
    CHECK(ingest.rejected() == 1);
}

TEST_CASE("ingest queue stays bounded and counts drops") {
    vtel::IngestNode ingest;
    for (int i = 0; i < 1030; ++i) {
        ingest.ingest(golden_running_frame(), "run-001", "engine-ecu-01", static_cast<std::uint64_t>(i), 1);
    }
    CHECK(ingest.queue_depth() == vtel::kIngestQueueCapacity);
    CHECK(ingest.dropped() == 6);
}

TEST_CASE("processing decodes the golden frame into documented signals") {
    vtel::RawFrameRecord raw;
    raw.run_id = "run-001";
    raw.source_id = "engine-ecu-01";
    raw.frame = golden_running_frame();
    raw.simulation_time_ns = 1000000000;
    vtel::ProcessingNode processing;
    const auto result = processing.process(raw);
    REQUIRE(result.records.size() == 4);
    CHECK(result.records[1].signal == "engine.coolant_temperature");
    CHECK(result.records[1].unit == "degC");
    CHECK(result.records[1].value == doctest::Approx(87.0));
    CHECK(result.records[0].sequence == "42");
    CHECK(result.records[0].simulation_time_ns == "1000000000");
}

TEST_CASE("processing detects a sequence gap") {
    vtel::ProcessingNode processing;
    vtel::RawFrameRecord first;
    first.run_id = "run-001";
    first.source_id = "engine-ecu-01";
    first.frame = golden_running_frame();
    processing.process(first);

    vtel::RawFrameRecord second = first;
    second.frame.data[6] = 44;
    const auto result = processing.process(second);
    REQUIRE_FALSE(result.events.empty());
    CHECK(result.events.front().event_type == "sequence_gap");
}

TEST_CASE("sqlite storage survives reopen and query by run and time") {
    const std::string path = temp_db_path("vtel-p2-storage.sqlite");
    std::remove(path.c_str());
    {
        vtel::SqliteStorage storage(path);
        REQUIRE(storage.open());
        vtel::TelemetryRecord record;
        record.run_id = "run-009";
        record.source_id = "engine-ecu-01";
        record.sequence = "1";
        record.simulation_time_ns = "100";
        record.signal = "engine.rpm";
        record.value = 1800;
        record.unit = "rpm";
        record.quality = "good";
        record.provenance = "simulated";
        CHECK(storage.append_batch({record}));
        storage.close();
    }
    vtel::SqliteStorage reopened(path);
    REQUIRE(reopened.open());
    const auto rows = reopened.query_range("run-009", "0", "200");
    REQUIRE(rows.size() == 1);
    CHECK(rows.front().value == doctest::Approx(1800));
}

TEST_CASE("pipeline records a run and queries it after restart") {
    const std::string path = temp_db_path("vtel-p2-pipeline.sqlite");
    std::remove(path.c_str());
    std::string run_id;
    {
        vtel::PipelineRuntime runtime(path);
        REQUIRE(runtime.open());
        REQUIRE(runtime.start_run("req-1", 1).accepted);
        runtime.engine_start();
        runtime.set_throttle_percent(45.0);
        REQUIRE(runtime.step_n("req-2", 30).accepted);
        run_id = runtime.scc().run_id();
        runtime.stop("req-3");
        CHECK_FALSE(runtime.query_run(run_id, "0", "18446744073709551615").empty());
    }
    vtel::PipelineRuntime reopened(path);
    REQUIRE(reopened.open());
    const auto rows = reopened.query_run(run_id, "0", "18446744073709551615");
    CHECK_FALSE(rows.empty());
}

TEST_CASE("disconnected live stream does not stop storage") {
    const std::string path = temp_db_path("vtel-p2-live.sqlite");
    std::remove(path.c_str());
    vtel::PipelineRuntime runtime(path);
    REQUIRE(runtime.open());
    REQUIRE(runtime.start_run("req-1", 1).accepted);
    runtime.disconnect_live();
    runtime.engine_start();
    runtime.step_n("req-2", 20);
    CHECK(runtime.processing().live_depth() == 0);
    CHECK_FALSE(runtime.query_current_run().empty());
}

TEST_CASE("unavailable storage keeps ECU control moving") {
    const std::string path = temp_db_path("vtel-p2-degraded.sqlite");
    std::remove(path.c_str());
    vtel::PipelineRuntime runtime(path);
    REQUIRE(runtime.open());
    REQUIRE(runtime.start_run("req-1", 1).accepted);
    runtime.engine_start();
    runtime.set_storage_available(false);
    const auto before = runtime.laboratory().ecu().control_steps();
    runtime.step_n("req-2", 25);
    CHECK(runtime.laboratory().ecu().control_steps() == before + 25);
    CHECK(runtime.scc().node_state() == vtel::NodeState::Degraded);
}

TEST_CASE("API can start a run, step it, and query telemetry") {
    const std::string path = temp_db_path("vtel-p2-api.sqlite");
    std::remove(path.c_str());
    vtel::PipelineRuntime runtime(path);
    REQUIRE(runtime.open());
    vtel::ApiService api(runtime);
    CHECK(api.handle("POST", "/runs/start", "{\"request_id\":\"a1\",\"seed\":1}").status == 200);
    CHECK(api.handle("POST", "/engine/start", "{}").status == 200);
    CHECK(api.handle("POST", "/engine/throttle", "{\"percent\":40}").status == 200);
    CHECK(api.handle("POST", "/runs/step", "{\"count\":20}").status == 200);
    const auto run_id = runtime.scc().run_id();
    const auto response = api.handle("GET", "/runs/" + run_id + "/telemetry?from=0&to=1000000000", "");
    CHECK(response.status == 200);
    CHECK(response.body.find("engine.coolant_temperature") != std::string::npos);
}

TEST_CASE("snapshot reports live backend state") {
    const std::string path = temp_db_path("vtel-p3-snapshot.sqlite");
    std::remove(path.c_str());
    vtel::PipelineRuntime runtime(path);
    REQUIRE(runtime.open());
    vtel::ApiService api(runtime);
    CHECK(api.handle("POST", "/runs/start", "{\"request_id\":\"s1\",\"seed\":1}").status == 200);
    CHECK(api.handle("POST", "/engine/start", "{}").status == 200);
    CHECK(api.handle("POST", "/runs/step", "{\"count\":15}").status == 200);
    const auto snapshot = api.handle("GET", "/snapshot", "");
    CHECK(snapshot.status == 200);
    CHECK(snapshot.body.find("engine_rpm") != std::string::npos);
    CHECK(snapshot.body.find("freertos-posix-host") != std::string::npos);
    CHECK(snapshot.body.find("transmission_ecu") != std::string::npos);
    CHECK(snapshot.body.find("\"backend\":\"sqlite\"") != std::string::npos);
}

TEST_CASE("SCC pause and reset follow documented acknowledgments") {
    const std::string path = temp_db_path("vtel-p2-scc.sqlite");
    std::remove(path.c_str());
    vtel::PipelineRuntime runtime(path);
    REQUIRE(runtime.open());
    CHECK(runtime.start_run("r1", 1).accepted);
    CHECK(runtime.pause("r2").accepted);
    CHECK(runtime.scc().run_state() == vtel::RunState::Paused);
    const auto time_before = runtime.laboratory().clock().now_ns();
    runtime.laboratory().step();
    CHECK(runtime.laboratory().clock().now_ns() == time_before);
    CHECK(runtime.reset("r3").accepted);
    CHECK(runtime.scc().run_state() == vtel::RunState::Idle);
}
