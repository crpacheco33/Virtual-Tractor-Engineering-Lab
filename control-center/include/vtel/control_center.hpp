#pragma once

#include <cstdint>
#include <string>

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
    std::uint64_t next_run_number() const { return next_run_number_; }

private:
    CommandAck reject(const std::string& request_id, const std::string& detail) const;
    CommandAck accept(const std::string& request_id, const std::string& detail) const;

    std::string run_id_;
    std::uint64_t seed_ = 1;
    std::uint64_t next_run_number_ = 1;
    RunState run_state_ = RunState::Idle;
    NodeState node_state_ = NodeState::Ready;
};

const char* to_string(RunState state);
const char* to_string(NodeState state);

}  // namespace vtel
