#include "vtel/socketcan_adapter.hpp"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

namespace vtel {
namespace {

SocketCanCapability unavailable(const std::string& interface_name, const std::string& reason) {
    SocketCanCapability capability;
    capability.available = false;
    capability.interface_name = interface_name;
    capability.reason = reason;
    return capability;
}

}  // namespace

bool socketcan_interface_is_virtual(const std::string& interface_name) {
    return interface_name.rfind("vcan", 0) == 0;
}

SocketCanCapability probe_socketcan(const std::string& interface_name) {
    if (!socketcan_interface_is_virtual(interface_name)) {
        return unavailable(interface_name, "only virtual vcan interfaces are allowed");
    }

    const int fd = ::socket(PF_CAN, SOCK_RAW, CAN_RAW);
    if (fd < 0) {
        return unavailable(interface_name, "PF_CAN socket is unavailable");
    }

    ifreq request{};
    std::strncpy(request.ifr_name, interface_name.c_str(), IFNAMSIZ - 1);
    if (ioctl(fd, SIOCGIFINDEX, &request) < 0) {
        const std::string reason = std::string(interface_name) + " is not present";
        ::close(fd);
        return unavailable(interface_name, reason);
    }

    sockaddr_can address{};
    address.can_family = AF_CAN;
    address.can_ifindex = request.ifr_ifindex;
    if (bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        ::close(fd);
        return unavailable(interface_name, "unable to bind the virtual CAN interface");
    }

    ::close(fd);
    SocketCanCapability capability;
    capability.available = true;
    capability.interface_name = interface_name;
    capability.reason = "bound";
    return capability;
}

SocketCanAdapter::~SocketCanAdapter() {
    close();
}

SocketCanCapability SocketCanAdapter::open(const std::string& interface_name) {
    close();
    capability_ = probe_socketcan(interface_name);
    if (!capability_.available) {
        return capability_;
    }

    fd_ = ::socket(PF_CAN, SOCK_RAW, CAN_RAW);
    if (fd_ < 0) {
        capability_ = unavailable(interface_name, "PF_CAN socket is unavailable");
        return capability_;
    }

    ifreq request{};
    std::strncpy(request.ifr_name, interface_name.c_str(), IFNAMSIZ - 1);
    if (ioctl(fd_, SIOCGIFINDEX, &request) < 0) {
        close();
        capability_ = unavailable(interface_name, interface_name + " is not present");
        return capability_;
    }

    sockaddr_can address{};
    address.can_family = AF_CAN;
    address.can_ifindex = request.ifr_ifindex;
    if (bind(fd_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        close();
        capability_ = unavailable(interface_name, "unable to bind the virtual CAN interface");
        return capability_;
    }

    const int flags = fcntl(fd_, F_GETFL, 0);
    if (flags >= 0) {
        fcntl(fd_, F_SETFL, flags | O_NONBLOCK);
    }
    capability_.reason = "open";
    return capability_;
}

void SocketCanAdapter::close() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

bool SocketCanAdapter::send(const CanFrame& frame) {
    if (fd_ < 0) {
        return false;
    }
    can_frame native{};
    native.can_id = frame.id;
    if (frame.format == FrameFormat::Extended) {
        native.can_id |= CAN_EFF_FLAG;
    }
    native.len = frame.dlc;
    for (std::uint8_t i = 0; i < frame.dlc && i < 8; ++i) {
        native.data[i] = frame.data[i];
    }
    const ssize_t written = ::write(fd_, &native, sizeof(native));
    return written == static_cast<ssize_t>(sizeof(native));
}

std::optional<CanFrame> SocketCanAdapter::receive() {
    if (fd_ < 0) {
        return std::nullopt;
    }
    can_frame native{};
    const ssize_t nread = ::read(fd_, &native, sizeof(native));
    if (nread < 0) {
        return std::nullopt;
    }
    if (nread != static_cast<ssize_t>(sizeof(native))) {
        return std::nullopt;
    }
    CanFrame frame;
    const bool extended = (native.can_id & CAN_EFF_FLAG) != 0;
    frame.format = extended ? FrameFormat::Extended : FrameFormat::Standard;
    frame.id = native.can_id & (extended ? CAN_EFF_MASK : CAN_SFF_MASK);
    frame.dlc = native.len;
    for (std::uint8_t i = 0; i < frame.dlc && i < 8; ++i) {
        frame.data[i] = native.data[i];
    }
    return frame;
}

}  // namespace vtel
