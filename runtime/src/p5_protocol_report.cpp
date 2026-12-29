#include "vtel/can_frame.hpp"
#include "vtel/j1939.hpp"
#include "vtel/socketcan_adapter.hpp"

#include <chrono>
#include <iostream>
#include <string>
#include <thread>

int main(int argc, char** argv) {
    const bool socketcan = argc > 1 && std::string(argv[1]) == "--socketcan";
    const vtel::SocketCanCapability capability = vtel::probe_socketcan("vcan0");
    std::cout << "socketcan_available=" << (capability.available ? "true" : "false") << '\n';
    std::cout << "socketcan_interface=" << capability.interface_name << '\n';
    std::cout << "socketcan_reason=" << capability.reason << '\n';

    if (!socketcan) {
        return 0;
    }
    if (!capability.available) {
        std::cout << "SKIP socketcan-vcan: " << capability.reason << '\n';
        return 77;
    }

    vtel::SocketCanAdapter transmitter;
    vtel::SocketCanAdapter receiver;
    if (!transmitter.open("vcan0").available || !receiver.open("vcan0").available) {
        std::cerr << "failed to open vcan0 after a successful probe\n";
        return 1;
    }

    vtel::EngineEcuSignals signals;
    signals.state = vtel::EngineStateId::Running;
    signals.rpm = 1800;
    signals.temperature_centi_deg_c = 8700;
    signals.sequence = 42;
    const vtel::CanFrame frame = vtel::encode_j1939_engine_status(signals);
    if (!transmitter.send(frame)) {
        std::cerr << "failed to send the educational J1939 fixture on vcan0\n";
        return 1;
    }

    for (int i = 0; i < 50; ++i) {
        if (const auto received = receiver.receive()) {
            if (received->id == frame.id && received->format == vtel::FrameFormat::Extended &&
                received->data == frame.data) {
                std::cout << "socketcan_loopback=passed\n";
                return 0;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    std::cerr << "vcan0 loopback did not receive the transmitted fixture\n";
    return 1;
}
