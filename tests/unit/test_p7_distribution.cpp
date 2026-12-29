#include "doctest.h"

#include "vtel/can_frame.hpp"
#include "vtel/ndjson_transport.hpp"
#include "vtel/node_supervisor.hpp"
#include "vtel/pipeline_runtime.hpp"
#include "vtel/spdk_capability.hpp"
#include "vtel/sqlite_storage.hpp"
#include "vtel/storage_path.hpp"

#include <chrono>
#include <csignal>
#include <map>
#include <optional>
#include <string>
#include <thread>

namespace {

vtel::CanFrame golden_running_frame() {
    vtel::CanFrame frame;
    frame.id = vtel::kEngineEcuFrameId;
    frame.format = vtel::FrameFormat::Standard;
    frame.dlc = 8;
    frame.data = {0x02, 0x00, 0x08, 0x07, 0xFC, 0x21, 0x2A, 0x00};
    return frame;
}

}  // namespace

TEST_CASE("ndjson transport round-trips a bounded localhost line") {
    vtel::NdjsonListener listener;
    REQUIRE(listener.bind_local(0));
    vtel::NdjsonConnection client;
    REQUIRE(client.connect_local(listener.port()));
    const int fd = listener.accept_fd();
    REQUIRE(fd >= 0);
    vtel::NdjsonConnection server(fd);
    REQUIRE(client.send_line("{\"schema_version\":1,\"type\":\"hello\",\"node\":\"test\"}"));
    std::optional<std::string> line;
    for (int i = 0; i < 50 && !line.has_value(); ++i) {
        line = server.recv_line();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(line.has_value());
    std::map<std::string, std::string> fields;
    REQUIRE(vtel::parse_ndjson_object(*line, fields));
    CHECK(fields["type"] == "hello");
}

TEST_CASE("ndjson send queue stays bounded") {
    vtel::NdjsonConnection connection;
    int drops_before = 0;
    (void)drops_before;
    vtel::NdjsonListener listener;
    REQUIRE(listener.bind_local(0));
    REQUIRE(connection.connect_local(listener.port()));
    const int fd = listener.accept_fd();
    REQUIRE(fd >= 0);
    vtel::NdjsonConnection server(fd);
    std::string payload(4000, 'a');
    bool saw_drop = false;
    for (int i = 0; i < 2000; ++i) {
        if (!connection.send_line(payload)) {
            saw_drop = true;
            break;
        }
    }
    CHECK(saw_drop);
    CHECK(connection.dropped() >= 1);
}

TEST_CASE("system nvme and device paths are rejected") {
    CHECK(vtel::storage_path_is_forbidden("/dev/nvme0n1"));
    CHECK(vtel::storage_path_is_forbidden("/dev/sda"));
    CHECK_FALSE(vtel::storage_path_is_forbidden("/tmp/vtel-p7.sqlite"));
    vtel::SqliteStorage storage("/dev/nvme0n1");
    CHECK_FALSE(storage.open());
}

TEST_CASE("spdk and qemu capability probe reports skip reasons without opening disks") {
    const auto capability = vtel::probe_spdk_capability();
    CHECK(capability.sqlite_backend == "sqlite");
    CHECK_FALSE(capability.spdk_reason.empty());
    CHECK_FALSE(capability.qemu_reason.empty());
    if (!capability.spdk_available) {
        CHECK(capability.spdk_status == "skipped");
    }
}

TEST_CASE("sqlite benchmark records actual temporary-file results") {
    const std::string json = vtel::run_sqlite_benchmark_json();
    CHECK(json.find("\"backend\":\"sqlite\"") != std::string::npos);
    CHECK(json.find("\"spdk_compared\":false") != std::string::npos);
    CHECK(json.find("\"ran\":true") != std::string::npos);
}

TEST_CASE("supervised pipeline keeps control running if storage is killed") {
    vtel::PipelineRuntime runtime("/tmp/vtel-p7-crash.sqlite");
    REQUIRE(runtime.open());
    REQUIRE(runtime.start_distributed());
    REQUIRE(runtime.start_run("p7-start", 1).accepted);
    runtime.engine_start();
    runtime.set_throttle_percent(40.0);
    runtime.step_n("p7-step", 20);
    const auto before = runtime.laboratory().clock().now_ns();
    REQUIRE(runtime.supervisor() != nullptr);
    REQUIRE(runtime.supervisor()->kill_node_for_test("storage"));
    runtime.step_n("p7-after-kill", 10);
    CHECK(runtime.laboratory().clock().now_ns() > before);
    const std::string snapshot = runtime.snapshot_json();
    CHECK(snapshot.find("supervised-processes") != std::string::npos);
    runtime.stop("p7-stop");
    runtime.stop_distributed();
}

TEST_CASE("recorded run remains queryable after storage restart") {
    vtel::PipelineRuntime runtime("/tmp/vtel-p7-restart.sqlite");
    REQUIRE(runtime.open());
    REQUIRE(runtime.start_distributed());
    REQUIRE(runtime.start_run("p7-restart", 1).accepted);
    runtime.engine_start();
    runtime.set_throttle_percent(45.0);
    runtime.step_n("p7-run", 25);
    const auto run_id = runtime.scc().run_id();
    runtime.stop("p7-stop");
    const auto first = runtime.query_run(run_id, "0", "18446744073709551615");
    REQUIRE_FALSE(first.empty());
    REQUIRE(runtime.supervisor()->kill_node_for_test("storage"));
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    runtime.step_n("p7-wait", 1);
    const auto second = runtime.query_run(run_id, "0", "18446744073709551615");
    CHECK_FALSE(second.empty());
    runtime.stop_distributed();
}

TEST_CASE("heartbeat timeout marks a stopped child degraded or failed") {
    vtel::NodeSupervisor supervisor;
    REQUIRE(supervisor.start("/tmp/vtel-p7-heartbeat.sqlite"));
    const int pid = supervisor.node_pid("processing");
    REQUIRE(pid > 0);
    REQUIRE(kill(pid, SIGSTOP) == 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(3200));
    const auto snapshot = supervisor.snapshot();
    bool timed_out = false;
    for (const auto& node : snapshot.nodes) {
        if (node.id == "processing" && (node.state == "DEGRADED" || node.state == "FAILED")) {
            timed_out = true;
        }
    }
    CHECK(timed_out);
    kill(pid, SIGCONT);
    supervisor.stop();
}

TEST_CASE("supervisor offer queue drops newest frames under overload") {
    vtel::NodeSupervisor supervisor;
    REQUIRE(supervisor.start("/tmp/vtel-p7-overload.sqlite"));
    const int pid = supervisor.node_pid("ingest");
    REQUIRE(pid > 0);
    REQUIRE(kill(pid, SIGSTOP) == 0);
    std::uint64_t rejected = 0;
    const auto frame = golden_running_frame();
    for (int i = 0; i < 2000; ++i) {
        if (!supervisor.offer_frame("run-over", "engine-ecu-01", frame, static_cast<std::uint64_t>(i), 1)) {
            ++rejected;
        }
    }
    CHECK(rejected > 0);
    kill(pid, SIGCONT);
    supervisor.stop();
}
