#include "vtel/ndjson_transport.hpp"

#include "vtel/json_util.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sstream>
#include <sys/socket.h>
#include <unistd.h>

namespace vtel {
namespace {

bool set_nonblocking(int fd) {
    const int flags = fcntl(fd, F_GETFL, 0);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

int hex_value(char ch) {
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return ch - 'a' + 10;
    }
    if (ch >= 'A' && ch <= 'F') {
        return ch - 'A' + 10;
    }
    return -1;
}

std::uint64_t parse_u64(const std::map<std::string, std::string>& fields, const std::string& key) {
    const auto value = json_string_field(fields, key);
    if (!value.has_value() || value->empty()) {
        return 0;
    }
    try {
        return static_cast<std::uint64_t>(std::stoull(*value));
    } catch (...) {
        return 0;
    }
}

}  // namespace

std::string payload_to_hex(const CanFrame& frame) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.resize(static_cast<std::size_t>(frame.dlc) * 2);
    for (std::uint8_t i = 0; i < frame.dlc && i < 8; ++i) {
        out[static_cast<std::size_t>(i) * 2] = kHex[(frame.data[i] >> 4) & 0x0f];
        out[static_cast<std::size_t>(i) * 2 + 1] = kHex[frame.data[i] & 0x0f];
    }
    return out;
}

bool hex_to_payload(const std::string& hex, CanFrame& frame) {
    if (hex.size() != static_cast<std::size_t>(frame.dlc) * 2 || frame.dlc > 8) {
        return false;
    }
    for (std::uint8_t i = 0; i < frame.dlc; ++i) {
        const int hi = hex_value(hex[static_cast<std::size_t>(i) * 2]);
        const int lo = hex_value(hex[static_cast<std::size_t>(i) * 2 + 1]);
        if (hi < 0 || lo < 0) {
            return false;
        }
        frame.data[i] = static_cast<std::uint8_t>((hi << 4) | lo);
    }
    return true;
}

std::string ndjson_frame_message(const std::string& run_id,
                                 const std::string& source_id,
                                 const CanFrame& frame,
                                 std::uint64_t simulation_time_ns,
                                 std::uint64_t host_receive_monotonic_ns) {
    std::ostringstream out;
    out << "{\"schema_version\":1,\"type\":\"frame\","
        << "\"run_id\":\"" << json_escape(run_id) << "\","
        << "\"source_id\":\"" << json_escape(source_id) << "\","
        << "\"frame_id\":" << frame.id << ','
        << "\"format\":\"" << (frame.format == FrameFormat::Extended ? "extended" : "standard") << "\","
        << "\"dlc\":" << static_cast<unsigned>(frame.dlc) << ','
        << "\"payload_hex\":\"" << payload_to_hex(frame) << "\","
        << "\"simulation_time_ns\":\"" << simulation_time_ns << "\","
        << "\"host_receive_monotonic_ns\":\"" << host_receive_monotonic_ns << "\"}";
    return out.str();
}

std::string ndjson_raw_message(const RawFrameRecord& record) {
    std::ostringstream out;
    out << "{\"schema_version\":1,\"type\":\"raw_record\","
        << "\"run_id\":\"" << json_escape(record.run_id) << "\","
        << "\"source_id\":\"" << json_escape(record.source_id) << "\","
        << "\"bus_id\":\"" << json_escape(record.bus_id) << "\","
        << "\"frame_id\":" << record.frame.id << ','
        << "\"format\":\"" << (record.frame.format == FrameFormat::Extended ? "extended" : "standard") << "\","
        << "\"dlc\":" << static_cast<unsigned>(record.frame.dlc) << ','
        << "\"payload_hex\":\"" << payload_to_hex(record.frame) << "\","
        << "\"simulation_time_ns\":\"" << record.simulation_time_ns << "\","
        << "\"host_receive_monotonic_ns\":\"" << record.host_receive_monotonic_ns << "\","
        << "\"ingest_sequence\":\"" << record.ingest_sequence << "\"}";
    return out.str();
}

std::string ndjson_telemetry_message(const TelemetryRecord& record) {
    std::string json = telemetry_to_json(record);
    if (!json.empty() && json.front() == '{') {
        json.insert(1, "\"type\":\"telemetry\",");
    }
    return json;
}

std::string ndjson_heartbeat_message(const std::string& node,
                                     const std::string& state,
                                     std::uint64_t accepted,
                                     std::uint64_t dropped,
                                     std::uint64_t queued) {
    std::ostringstream out;
    out << "{\"schema_version\":1,\"type\":\"heartbeat\","
        << "\"node\":\"" << json_escape(node) << "\","
        << "\"state\":\"" << json_escape(state) << "\","
        << "\"accepted\":" << accepted << ','
        << "\"dropped\":" << dropped << ','
        << "\"queued\":" << queued << '}';
    return out.str();
}

bool parse_ndjson_object(const std::string& line, std::map<std::string, std::string>& object) {
    const auto parsed = parse_flat_json_object(line);
    if (!parsed.has_value()) {
        return false;
    }
    object = *parsed;
    return true;
}

bool frame_from_fields(const std::map<std::string, std::string>& fields, CanFrame& frame) {
    frame.id = static_cast<std::uint32_t>(json_number_field(fields, "frame_id").value_or(0.0));
    frame.dlc = static_cast<std::uint8_t>(json_number_field(fields, "dlc").value_or(0.0));
    const auto format = json_string_field(fields, "format").value_or("standard");
    frame.format = format == "extended" ? FrameFormat::Extended : FrameFormat::Standard;
    const auto hex = json_string_field(fields, "payload_hex").value_or("");
    return hex_to_payload(hex, frame);
}

TelemetryRecord telemetry_from_fields(const std::map<std::string, std::string>& fields) {
    TelemetryRecord record;
    record.schema_version = static_cast<int>(json_number_field(fields, "schema_version").value_or(1.0));
    record.run_id = json_string_field(fields, "run_id").value_or("");
    record.source_id = json_string_field(fields, "source_id").value_or("");
    record.sequence = json_string_field(fields, "sequence").value_or("0");
    record.simulation_time_ns = json_string_field(fields, "simulation_time_ns").value_or("0");
    record.signal = json_string_field(fields, "signal").value_or("");
    record.value = json_number_field(fields, "value").value_or(0.0);
    record.unit = json_string_field(fields, "unit").value_or("");
    record.quality = json_string_field(fields, "quality").value_or("");
    record.provenance = json_string_field(fields, "provenance").value_or("");
    return record;
}

RawFrameRecord raw_from_fields(const std::map<std::string, std::string>& fields) {
    RawFrameRecord record;
    record.run_id = json_string_field(fields, "run_id").value_or("");
    record.source_id = json_string_field(fields, "source_id").value_or("");
    record.bus_id = json_string_field(fields, "bus_id").value_or("vcan-edu-0");
    record.simulation_time_ns = parse_u64(fields, "simulation_time_ns");
    record.host_receive_monotonic_ns = parse_u64(fields, "host_receive_monotonic_ns");
    record.ingest_sequence = parse_u64(fields, "ingest_sequence");
    frame_from_fields(fields, record.frame);
    return record;
}

NdjsonListener::~NdjsonListener() {
    close();
}

bool NdjsonListener::bind_local(std::uint16_t port) {
    close();
    fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (fd_ < 0) {
        return false;
    }
    int yes = 1;
    setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(port);
    if (bind(fd_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        close();
        return false;
    }
    if (listen(fd_, 8) != 0) {
        close();
        return false;
    }
    sockaddr_in bound{};
    socklen_t length = sizeof(bound);
    if (getsockname(fd_, reinterpret_cast<sockaddr*>(&bound), &length) == 0) {
        port_ = ntohs(bound.sin_port);
    }
    set_nonblocking(fd_);
    return true;
}

int NdjsonListener::accept_fd() {
    if (fd_ < 0) {
        return -1;
    }
    const int client = accept(fd_, nullptr, nullptr);
    if (client >= 0) {
        set_nonblocking(client);
    }
    return client;
}

void NdjsonListener::close() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

NdjsonConnection::NdjsonConnection(int fd) {
    attach(fd);
}

NdjsonConnection::~NdjsonConnection() {
    close();
}

void NdjsonConnection::attach(int fd) {
    close();
    fd_ = fd;
    if (fd_ >= 0) {
        set_nonblocking(fd_);
    }
}

bool NdjsonConnection::connect_local(std::uint16_t port) {
    close();
    fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (fd_ < 0) {
        return false;
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(port);
    if (connect(fd_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        close();
        return false;
    }
    set_nonblocking(fd_);
    return true;
}

bool NdjsonConnection::send_line(const std::string& line) {
    if (fd_ < 0 || line.size() + 1 > kNdjsonMaxLine) {
        ++dropped_;
        return false;
    }
    if (outgoing_.size() >= kNdjsonQueueCapacity) {
        ++dropped_;
        return false;
    }
    outgoing_.push_back(line);
    return flush();
}

bool NdjsonConnection::flush() {
    if (fd_ < 0) {
        return false;
    }
    while (!outgoing_.empty() || !outgoing_partial_.empty()) {
        if (outgoing_partial_.empty()) {
            outgoing_partial_ = outgoing_.front();
            outgoing_partial_.push_back('\n');
            outgoing_offset_ = 0;
            outgoing_.pop_front();
        }
        const char* data = outgoing_partial_.data() + outgoing_offset_;
        const std::size_t remaining = outgoing_partial_.size() - outgoing_offset_;
        const ssize_t n = send(fd_, data, remaining, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return true;
            }
            close();
            return false;
        }
        if (n == 0) {
            close();
            return false;
        }
        outgoing_offset_ += static_cast<std::size_t>(n);
        if (outgoing_offset_ >= outgoing_partial_.size()) {
            outgoing_partial_.clear();
            outgoing_offset_ = 0;
        }
    }
    return true;
}

std::optional<std::string> NdjsonConnection::recv_line() {
    if (fd_ < 0) {
        return std::nullopt;
    }
    char buffer[512];
    while (true) {
        const auto newline = incoming_.find('\n');
        if (newline != std::string::npos) {
            std::string line = incoming_.substr(0, newline);
            incoming_.erase(0, newline + 1);
            return line;
        }
        const ssize_t n = recv(fd_, buffer, sizeof(buffer), 0);
        if (n > 0) {
            incoming_.append(buffer, static_cast<std::size_t>(n));
            if (incoming_.size() > kNdjsonMaxLine * 2) {
                incoming_.clear();
                ++dropped_;
            }
            continue;
        }
        if (n == 0) {
            close();
        }
        break;
    }
    return std::nullopt;
}

void NdjsonConnection::close() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
    incoming_.clear();
    outgoing_.clear();
    outgoing_partial_.clear();
    outgoing_offset_ = 0;
}

}  // namespace vtel
