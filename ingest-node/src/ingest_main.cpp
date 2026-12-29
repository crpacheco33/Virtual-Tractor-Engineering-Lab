#include "vtel/ingest_node.hpp"
#include "vtel/json_util.hpp"
#include "vtel/ndjson_transport.hpp"
#include "vtel/node_process.hpp"
#include "vtel/protocol_frames.hpp"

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
        std::cerr << "usage: vtel_ingest_node --port PORT --forward-port PORT\n";
        return 1;
    }

    vtel::NdjsonListener listener;
    if (!listener.bind_local(args.port)) {
        std::cerr << "ingest failed to bind localhost port\n";
        return 1;
    }
    std::cout << "listen_port=" << listener.port() << std::endl;

    vtel::IngestNode ingest;
    vtel::NdjsonConnection peer;
    std::vector<std::unique_ptr<vtel::NdjsonConnection>> clients;
    bool running = true;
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
                    client->send_line("{\"schema_version\":1,\"type\":\"hello\",\"node\":\"ingest\"}");
                    continue;
                }
                if (type != "frame") {
                    continue;
                }
                vtel::CanFrame frame;
                if (!vtel::frame_from_fields(fields, frame)) {
                    continue;
                }
                const auto run_id = vtel::json_string_field(fields, "run_id").value_or("");
                const auto source_id = vtel::json_string_field(fields, "source_id").value_or(vtel::laboratory_frame_source_id(frame));
                std::uint64_t sim_ns = 0;
                std::uint64_t host_ns = 0;
                try {
                    sim_ns = std::stoull(vtel::json_string_field(fields, "simulation_time_ns").value_or("0"));
                    host_ns = std::stoull(vtel::json_string_field(fields, "host_receive_monotonic_ns").value_or("0"));
                } catch (...) {
                }
                ingest.ingest(frame, run_id, source_id, sim_ns, host_ns);
            }
        }
        vtel::prune_clients(clients);
        while (const auto raw = ingest.pop()) {
            if (peer.connected()) {
                peer.send_line(vtel::ndjson_raw_message(*raw));
                peer.flush();
            }
        }
        const auto now = std::chrono::steady_clock::now();
        if (now - last_heartbeat >= std::chrono::milliseconds(200)) {
            vtel::broadcast(clients,
                            vtel::ndjson_heartbeat_message("ingest",
                                                           "RUNNING",
                                                           ingest.accepted(),
                                                           ingest.dropped(),
                                                           ingest.queue_depth()));
            last_heartbeat = now;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return 0;
}
