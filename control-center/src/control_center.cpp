#include "vtel/control_center.hpp"

#include <sstream>

namespace vtel {

CommandAck ControlCenter::reject(const std::string& request_id, const std::string& detail) const {
    return CommandAck{request_id, false, detail};
}

CommandAck ControlCenter::accept(const std::string& request_id, const std::string& detail) const {
    return CommandAck{request_id, true, detail};
}

CommandAck ControlCenter::start_run(const std::string& request_id, std::uint64_t seed) {
    if (run_state_ == RunState::Running || run_state_ == RunState::Paused) {
        return reject(request_id, "a run is already active");
    }
    seed_ = seed;
    std::ostringstream id;
    id << "run-" << next_run_number_++;
    run_id_ = id.str();
    run_state_ = RunState::Running;
    node_state_ = NodeState::Running;
    return accept(request_id, run_id_);
}

CommandAck ControlCenter::pause(const std::string& request_id) {
    if (run_state_ != RunState::Running) {
        return reject(request_id, "pause requires a running run");
    }
    run_state_ = RunState::Paused;
    return accept(request_id, "paused");
}

CommandAck ControlCenter::resume(const std::string& request_id) {
    if (run_state_ != RunState::Paused) {
        return reject(request_id, "resume requires a paused run");
    }
    run_state_ = RunState::Running;
    return accept(request_id, "running");
}

CommandAck ControlCenter::stop(const std::string& request_id) {
    if (run_state_ != RunState::Running && run_state_ != RunState::Paused) {
        return reject(request_id, "stop requires an active run");
    }
    run_state_ = RunState::Stopped;
    node_state_ = NodeState::Ready;
    return accept(request_id, "stopped");
}

CommandAck ControlCenter::reset(const std::string& request_id) {
    run_state_ = RunState::Idle;
    node_state_ = NodeState::Ready;
    run_id_.clear();
    return accept(request_id, "reset");
}

void ControlCenter::observe_node(const std::string& id,
                                 NodeState state,
                                 std::uint64_t heartbeat_age_ms,
                                 std::uint32_t restart_count) {
    for (auto& node : nodes_) {
        if (node.id == id) {
            node.state = state;
            node.last_heartbeat_age_ms = heartbeat_age_ms;
            node.restart_count = restart_count;
            return;
        }
    }
    NodeInventory created;
    created.id = id;
    created.state = state;
    created.last_heartbeat_age_ms = heartbeat_age_ms;
    created.restart_count = restart_count;
    nodes_.push_back(created);
}

void ControlCenter::set_degraded(bool degraded) {
    if (degraded) {
        node_state_ = NodeState::Degraded;
    } else if (run_state_ == RunState::Running || run_state_ == RunState::Paused) {
        node_state_ = NodeState::Running;
    } else {
        node_state_ = NodeState::Ready;
    }
}

const char* to_string(RunState state) {
    switch (state) {
        case RunState::Idle:
            return "idle";
        case RunState::Running:
            return "running";
        case RunState::Paused:
            return "paused";
        case RunState::Stopped:
            return "stopped";
    }
    return "unknown";
}

const char* to_string(NodeState state) {
    switch (state) {
        case NodeState::Created:
            return "CREATED";
        case NodeState::Starting:
            return "STARTING";
        case NodeState::Ready:
            return "READY";
        case NodeState::Running:
            return "RUNNING";
        case NodeState::Degraded:
            return "DEGRADED";
        case NodeState::Stopping:
            return "STOPPING";
        case NodeState::Stopped:
            return "STOPPED";
        case NodeState::Failed:
            return "FAILED";
    }
    return "UNKNOWN";
}

}  // namespace vtel
