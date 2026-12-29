#pragma once

#include "vtel/can_frame.hpp"
#include "vtel/spdk_capability.hpp"
#include "vtel/storage_engine.hpp"
#include "vtel/telemetry.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace vtel {

struct PipelineNodeStatus {
    std::string id;
    std::string state = "CREATED";
    std::uint64_t heartbeat_age_ms = 0;
    std::uint32_t restart_count = 0;
    std::uint32_t config_revision = 1;
    std::uint64_t accepted = 0;
    std::uint64_t dropped = 0;
    std::uint64_t queued = 0;
    int pid = -1;
};

struct DistributionSnapshot {
    bool active = false;
    std::string mode = "in-process";
    std::uint64_t supervisor_drops = 0;
    std::vector<PipelineNodeStatus> nodes;
    StorageHealth storage;
    std::uint64_t ingest_accepted = 0;
    std::uint64_t ingest_rejected = 0;
    std::uint64_t ingest_dropped = 0;
    std::uint64_t ingest_queue_depth = 0;
    SpdkCapability capability;
    std::string benchmark_json = "{}";
};

class NodeSupervisor {
public:
    NodeSupervisor();
    ~NodeSupervisor();

    NodeSupervisor(const NodeSupervisor&) = delete;
    NodeSupervisor& operator=(const NodeSupervisor&) = delete;

    bool start(const std::string& storage_path);
    void stop();
    bool active() const;

    bool offer_frame(const std::string& run_id,
                     const std::string& source_id,
                     const CanFrame& frame,
                     std::uint64_t simulation_time_ns,
                     std::uint64_t host_receive_monotonic_ns);
    void set_storage_available(bool available);
    bool flush_storage();
    std::vector<TelemetryRecord> query_run(const std::string& run_id,
                                           const std::string& start_time_ns,
                                           const std::string& end_time_ns,
                                           std::size_t limit = 0);
    DistributionSnapshot snapshot() const;
    int node_pid(const std::string& id) const;
    bool kill_node_for_test(const std::string& id);
    void set_benchmark_json(std::string json);

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

std::string distribution_snapshot_json(const DistributionSnapshot& snapshot);
std::string run_sqlite_benchmark_json();

}  // namespace vtel
