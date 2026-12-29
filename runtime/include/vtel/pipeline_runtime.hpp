#pragma once

#include "vtel/control_center.hpp"
#include "vtel/ingest_node.hpp"
#include "vtel/laboratory.hpp"
#include "vtel/processing_node.hpp"
#include "vtel/realtime_lab.hpp"
#include "vtel/sqlite_storage.hpp"

#include "vtel/node_supervisor.hpp"

#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace vtel {

class PipelineRuntime {
public:
    explicit PipelineRuntime(std::string storage_path);
    ~PipelineRuntime();

    PipelineRuntime(const PipelineRuntime&) = delete;
    PipelineRuntime& operator=(const PipelineRuntime&) = delete;

    bool open();
    bool start_distributed();
    void stop_distributed();
    bool distributed() const { return distributed_; }
    CommandAck start_run(const std::string& request_id, std::uint64_t seed);
    CommandAck pause(const std::string& request_id);
    CommandAck resume(const std::string& request_id);
    CommandAck step_once(const std::string& request_id);
    CommandAck step_n(const std::string& request_id, int count);
    CommandAck stop(const std::string& request_id);
    CommandAck reset(const std::string& request_id);

    void engine_start();
    void engine_stop();
    void set_throttle_percent(double throttle_percent);
    void set_load_percent(double load_percent);
    void inject_cooling_loss();
    void clear_cooling_loss();
    void clear_ecu_fault();
    CommandAck diagnostic_read_dtc(const std::string& request_id);
    CommandAck diagnostic_read_rpm(const std::string& request_id);
    CommandAck diagnostic_clear(const std::string& request_id);
    CommandAck run_realtime_experiment(const std::string& request_id);
    CommandAck run_realtime_experiment(const std::string& request_id, const ExperimentRequest& request);
    std::string realtime_export_json();
    void set_storage_available(bool available);
    void disconnect_live();
    void tick_if_running();
    std::string snapshot_json();
    std::string health_json();

    std::vector<TelemetryRecord> query_current_run();
    std::vector<TelemetryRecord> query_run(const std::string& run_id,
                                           const std::string& start_time_ns,
                                           const std::string& end_time_ns,
                                           std::size_t limit = 0);

    Laboratory& laboratory() { return laboratory_; }
    ControlCenter& scc() { return scc_; }
    IngestNode& ingest() { return ingest_; }
    ProcessingNode& processing() { return processing_; }
    SqliteStorage& storage() { return storage_; }
    NodeSupervisor* supervisor() { return supervisor_.get(); }

private:
    void drain_pipeline();
    std::uint64_t host_monotonic_ns() const;

    Laboratory laboratory_{};
    IngestNode ingest_{};
    ProcessingNode processing_{};
    SqliteStorage storage_;
    ControlCenter scc_{};
    std::deque<CanFrame> recent_frames_;
    ExperimentController realtime_controller_{};
    std::unique_ptr<NodeSupervisor> supervisor_;
    bool distributed_ = false;
    DistributionSnapshot distribution_{};
    mutable std::recursive_mutex mutex_;
};

}  // namespace vtel
