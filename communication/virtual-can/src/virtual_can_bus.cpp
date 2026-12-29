#include "vtel/virtual_can_bus.hpp"

#include "vtel/protocol_frames.hpp"

namespace vtel {

VirtualCanBus::Subscriber* VirtualCanBus::find_subscriber(SubscriberId subscriber_id) {
    for (auto& subscriber : subscribers_) {
        if (subscriber.id == subscriber_id) {
            return &subscriber;
        }
    }
    return nullptr;
}

const VirtualCanBus::Subscriber* VirtualCanBus::find_subscriber(SubscriberId subscriber_id) const {
    for (const auto& subscriber : subscribers_) {
        if (subscriber.id == subscriber_id) {
            return &subscriber;
        }
    }
    return nullptr;
}

VirtualCanBus::SubscriberId VirtualCanBus::subscribe(std::optional<std::uint32_t> filter_id) {
    Subscriber subscriber;
    subscriber.id = next_id_++;
    subscriber.filter_id = filter_id;
    subscribers_.push_back(subscriber);
    return subscriber.id;
}

void VirtualCanBus::unsubscribe(SubscriberId subscriber_id) {
    if (Subscriber* subscriber = find_subscriber(subscriber_id)) {
        subscriber->active = false;
        subscriber->queue.clear();
    }
}

bool VirtualCanBus::send(const CanFrame& frame) {
    if (!laboratory_frame_is_accepted(frame)) {
        return false;
    }

    if (fault_.drop_next) {
        fault_.drop_next = false;
        ++bus_drops_;
        return true;
    }

    bool delivered_or_dropped = false;
    for (auto& subscriber : subscribers_) {
        if (!subscriber.active) {
            continue;
        }
        if (subscriber.filter_id.has_value() && subscriber.filter_id.value() != frame.id) {
            continue;
        }
        delivered_or_dropped = true;
        if (subscriber.queue.size() >= kSubscriberQueueCapacity) {
            ++subscriber.drops;
            continue;
        }
        subscriber.queue.push_back(frame);
    }

    // A disconnected consumer is not a publisher error.
    (void)delivered_or_dropped;
    return true;
}

std::optional<CanFrame> VirtualCanBus::receive(SubscriberId subscriber_id) {
    Subscriber* subscriber = find_subscriber(subscriber_id);
    if (subscriber == nullptr || !subscriber->active || subscriber->queue.empty()) {
        return std::nullopt;
    }
    CanFrame frame = subscriber->queue.front();
    subscriber->queue.pop_front();
    return frame;
}

void VirtualCanBus::configure_fault(CanFaultConfig config) {
    fault_ = config;
}

std::uint64_t VirtualCanBus::drop_count(SubscriberId subscriber_id) const {
    const Subscriber* subscriber = find_subscriber(subscriber_id);
    return subscriber == nullptr ? 0 : subscriber->drops;
}

std::uint64_t VirtualCanBus::bus_drop_count() const {
    return bus_drops_;
}

std::size_t VirtualCanBus::queue_depth(SubscriberId subscriber_id) const {
    const Subscriber* subscriber = find_subscriber(subscriber_id);
    return subscriber == nullptr ? 0 : subscriber->queue.size();
}

bool VirtualCanBus::subscriber_exists(SubscriberId subscriber_id) const {
    const Subscriber* subscriber = find_subscriber(subscriber_id);
    return subscriber != nullptr && subscriber->active;
}

}  // namespace vtel
