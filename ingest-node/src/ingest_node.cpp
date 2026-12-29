#include "vtel/ingest_node.hpp"

#include "vtel/protocol_frames.hpp"

namespace vtel {

bool IngestNode::ingest(const CanFrame& frame,
                        const std::string& run_id,
                        const std::string& source_id,
                        std::uint64_t simulation_time_ns,
                        std::uint64_t host_receive_monotonic_ns) {
    if (!laboratory_frame_is_accepted(frame)) {
        ++rejected_;
        return false;
    }
    if (queue_.size() >= kIngestQueueCapacity) {
        ++dropped_;
        return false;
    }

    RawFrameRecord record;
    record.run_id = run_id;
    record.source_id = source_id;
    record.bus_id = "vcan-edu-0";
    record.frame = frame;
    record.simulation_time_ns = simulation_time_ns;
    record.host_receive_monotonic_ns = host_receive_monotonic_ns;
    record.ingest_sequence = next_ingest_sequence_++;
    queue_.push_back(record);
    ++accepted_;
    return true;
}

std::optional<RawFrameRecord> IngestNode::pop() {
    if (queue_.empty()) {
        return std::nullopt;
    }
    RawFrameRecord record = queue_.front();
    queue_.pop_front();
    return record;
}

void IngestNode::reset_counters() {
    queue_.clear();
    next_ingest_sequence_ = 1;
    accepted_ = 0;
    rejected_ = 0;
    dropped_ = 0;
}

}  // namespace vtel
