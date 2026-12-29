#pragma once

#include "vtel/can_frame.hpp"

#include <optional>
#include <string>

namespace vtel {

struct SocketCanCapability {
    bool available = false;
    std::string interface_name;
    std::string reason;
};

SocketCanCapability probe_socketcan(const std::string& interface_name = "vcan0");
bool socketcan_interface_is_virtual(const std::string& interface_name);

class SocketCanAdapter {
public:
    SocketCanAdapter() = default;
    ~SocketCanAdapter();

    SocketCanAdapter(const SocketCanAdapter&) = delete;
    SocketCanAdapter& operator=(const SocketCanAdapter&) = delete;

    SocketCanCapability open(const std::string& interface_name = "vcan0");
    void close();
    bool is_open() const { return fd_ >= 0; }
    bool send(const CanFrame& frame);
    std::optional<CanFrame> receive();
    const SocketCanCapability& capability() const { return capability_; }

private:
    int fd_ = -1;
    SocketCanCapability capability_{};
};

}  // namespace vtel
