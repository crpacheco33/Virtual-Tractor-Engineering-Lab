#include "vtel/json_util.hpp"
#include "vtel/ndjson_transport.hpp"
#include "vtel/node_process.hpp"
#include "vtel/processing_node.hpp"

#include <chrono>
#include <iostream>
#include <map>
#include <memory>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
    vtel::ignore_sigpipe();
    vtel::NodeProcessArgs args;
    if (!vtel::parse_node_args(argc, argv, args)) {
        std::cerr << "usage: vtel_processing_node --port PORT --forward-port PORT\n";
        return 1;
    }

    vtel::NdjsonListener listener;
    if (!listener.bind_local(args.port)) {
        std::cerr << "processing failed to bind localhost port\n";
        return 1;
    }
    std::cout << "listen_port=" << listener.port() << std::endl;

    vtel::ProcessingNode processing;
    vtel::NdjsonConnection peer;
    std::vector<std::unique_ptr<vtel::NdjsonConnection>> clients;
    bool running = true;
    std::uint64_t accepted = 0;
    std::uint64_t dropped = 0;
    auto last_heartbeat = std::chrono::steady_clock::now();

    while (running) {
        if (!peer.connected() && args.forward_port != 0) {
            peer.connect_local(args.forward_port);
        }
        vtel::accept_clients(listener, clients);
        for (auto& client : clients) {
            while (const auto line = client->recv_line()) {
                std::map<std::string, std::string> fields;
                if (!vtel::parse_ndjson_object(*line, fields)) {
                    continue;
                }
                const auto type = vtel::json_string_field(fields, "type").value_or("");
                if (type == "shutdown") {
                    running = false;
                    break;
                }
                if (type == "hello") {
                    client->send_line("{\"schema_version\":1,\"type\":\"hello\",\"node\":\"processing\"}");
                    continue;
                }
                if (type != "raw_record") {
                    continue;
                }
                const auto raw = vtel::raw_from_fields(fields);
                const auto processed = processing.process(raw);
                ++accepted;
                for (const auto& record : processed.records) {
                    const std::string message = vtel::ndjson_telemetry_message(record);
                    if (peer.connected()) {
                        if (!peer.send_line(message)) {
                            ++dropped;
                        }
                        peer.flush();
                    } else {
                        ++dropped;
                    }
                    vtel::broadcast(clients, message);
                    processing.publish_live(record);
                }
            }
        }
        vtel::prune_clients(clients);
        const auto now = std::chrono::steady_clock::now();
        if (now - last_heartbeat >= std::chrono::milliseconds(200)) {
            vtel::broadcast(clients, vtel::ndjson_heartbeat_message("processing", "RUNNING", accepted, dropped, processing.live_depth()));
            last_heartbeat = now;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return 0;
}
