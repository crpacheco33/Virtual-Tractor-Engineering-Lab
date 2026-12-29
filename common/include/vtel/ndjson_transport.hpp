#pragma once

#include "vtel/can_frame.hpp"
#include "vtel/ingest_node.hpp"
#include "vtel/telemetry.hpp"

#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>

namespace vtel {

inline constexpr std::size_t kNdjsonMaxLine = 8192;
inline constexpr std::size_t kNdjsonQueueCapacity = 1024;

std::string payload_to_hex(const CanFrame& frame);
bool hex_to_payload(const std::string& hex, CanFrame& frame);
std::string ndjson_frame_message(const std::string& run_id,
                                 const std::string& source_id,
                                 const CanFrame& frame,
                                 std::uint64_t simulation_time_ns,
                                 std::uint64_t host_receive_monotonic_ns);
std::string ndjson_raw_message(const RawFrameRecord& record);
std::string ndjson_telemetry_message(const TelemetryRecord& record);
std::string ndjson_heartbeat_message(const std::string& node,
                                     const std::string& state,
                                     std::uint64_t accepted,
                                     std::uint64_t dropped,
                                     std::uint64_t queued);
bool parse_ndjson_object(const std::string& line, std::map<std::string, std::string>& object);
bool frame_from_fields(const std::map<std::string, std::string>& fields, CanFrame& frame);
TelemetryRecord telemetry_from_fields(const std::map<std::string, std::string>& fields);
RawFrameRecord raw_from_fields(const std::map<std::string, std::string>& fields);

class NdjsonListener {
public:
    NdjsonListener() = default;
    ~NdjsonListener();
    NdjsonListener(const NdjsonListener&) = delete;
    NdjsonListener& operator=(const NdjsonListener&) = delete;

    bool bind_local(std::uint16_t port);
    std::uint16_t port() const { return port_; }
    int accept_fd();
    void close();

private:
    int fd_ = -1;
    std::uint16_t port_ = 0;
};

class NdjsonConnection {
public:
    NdjsonConnection() = default;
    explicit NdjsonConnection(int fd);
    ~NdjsonConnection();
    NdjsonConnection(const NdjsonConnection&) = delete;
    NdjsonConnection& operator=(const NdjsonConnection&) = delete;

    bool connect_local(std::uint16_t port);
    void attach(int fd);
    bool send_line(const std::string& line);
    std::optional<std::string> recv_line();
    bool flush();
    bool connected() const { return fd_ >= 0; }
    int fd() const { return fd_; }
    void close();
    std::uint64_t dropped() const { return dropped_; }

private:
    int fd_ = -1;
    std::string incoming_;
    std::string outgoing_partial_;
    std::size_t outgoing_offset_ = 0;
    std::deque<std::string> outgoing_;
    std::uint64_t dropped_ = 0;
};

}  // namespace vtel
