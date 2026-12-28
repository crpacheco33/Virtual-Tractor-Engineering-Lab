#pragma once

#include "vtel/can_frame.hpp"

#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace vtel {

inline constexpr std::size_t kSubscriberQueueCapacity = 32;

struct CanFaultConfig {
    bool drop_next = false;
};

class VirtualCanBus {
public:
    using SubscriberId = std::uint32_t;

    SubscriberId subscribe(std::optional<std::uint32_t> filter_id = std::nullopt);
    void unsubscribe(SubscriberId subscriber_id);
    bool send(const CanFrame& frame);
    std::optional<CanFrame> receive(SubscriberId subscriber_id);
    void configure_fault(CanFaultConfig config);
    std::uint64_t drop_count(SubscriberId subscriber_id) const;
    std::uint64_t bus_drop_count() const;
    std::size_t queue_depth(SubscriberId subscriber_id) const;
    bool subscriber_exists(SubscriberId subscriber_id) const;

private:
    struct Subscriber {
        SubscriberId id = 0;
        std::optional<std::uint32_t> filter_id;
        std::deque<CanFrame> queue;
        std::uint64_t drops = 0;
        bool active = true;
    };

    Subscriber* find_subscriber(SubscriberId subscriber_id);
    const Subscriber* find_subscriber(SubscriberId subscriber_id) const;

    std::vector<Subscriber> subscribers_;
    SubscriberId next_id_ = 1;
    CanFaultConfig fault_{};
    std::uint64_t bus_drops_ = 0;
};

}  // namespace vtel
