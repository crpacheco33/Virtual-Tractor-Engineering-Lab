#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vtel {

enum class NodeState {
    Created,
    Starting,
    Ready,
    Running,
    Degraded,
    Stopping,
    Stopped,
    Failed
};

enum class RunState {
    Idle,
    Running,
    Paused,
    Stopped
};

struct CommandAck {
    std::string request_id;
    bool accepted = false;
    std::string detail;
};

struct NodeInventory {
    std::string id;
    NodeState state = NodeState::Created;
    std::uint64_t last_heartbeat_age_ms = 0;
    std::uint32_t restart_count = 0;
    std::uint32_t config_revision = 1;
};

class ControlCenter {
public:
    CommandAck start_run(const std::string& request_id, std::uint64_t seed);
    CommandAck pause(const std::string& request_id);
    CommandAck resume(const std::string& request_id);
    CommandAck stop(const std::string& request_id);
    CommandAck reset(const std::string& request_id);

    const std::string& run_id() const { return run_id_; }
    std::uint64_t seed() const { return seed_; }
    RunState run_state() const { return run_state_; }
    NodeState node_state() const { return node_state_; }
    void set_degraded(bool degraded);
    void observe_node(const std::string& id,
                      NodeState state,
                      std::uint64_t heartbeat_age_ms,
                      std::uint32_t restart_count);
    const std::vector<NodeInventory>& nodes() const { return nodes_; }
    std::uint64_t next_run_number() const { return next_run_number_; }

private:
    CommandAck reject(const std::string& request_id, const std::string& detail) const;
    CommandAck accept(const std::string& request_id, const std::string& detail) const;

    std::string run_id_;
    std::uint64_t seed_ = 1;
    std::uint64_t next_run_number_ = 1;
    RunState run_state_ = RunState::Idle;
    NodeState node_state_ = NodeState::Ready;
    std::vector<NodeInventory> nodes_;
};

const char* to_string(RunState state);
const char* to_string(NodeState state);

}  // namespace vtel
