#include "vtel/json_util.hpp"
#include "vtel/ndjson_transport.hpp"
#include "vtel/node_process.hpp"
#include "vtel/sqlite_storage.hpp"
#include "vtel/storage_path.hpp"

#include <chrono>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
    vtel::ignore_sigpipe();
    vtel::NodeProcessArgs args;
    if (!vtel::parse_node_args(argc, argv, args) || args.db_path.empty()) {
        std::cerr << "usage: vtel_storage_node --port PORT --db PATH\n";
        return 1;
    }
    if (vtel::storage_path_is_forbidden(args.db_path)) {
        std::cerr << vtel::storage_path_reject_reason(args.db_path) << '\n';
        return 1;
    }

    vtel::SqliteStorage storage(args.db_path);
    if (!storage.open()) {
        std::cerr << "storage failed to open sqlite file\n";
        return 1;
    }

    vtel::NdjsonListener listener;
    if (!listener.bind_local(args.port)) {
        std::cerr << "storage failed to bind localhost port\n";
        return 1;
    }
    std::cout << "listen_port=" << listener.port() << std::endl;

    std::vector<std::unique_ptr<vtel::NdjsonConnection>> clients;
    bool running = true;
    std::uint64_t accepted = 0;
    auto last_heartbeat = std::chrono::steady_clock::now();

    while (running) {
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
                    client->send_line("{\"schema_version\":1,\"type\":\"hello\",\"node\":\"storage\"}");
                    continue;
                }
                if (type == "health") {
                    const auto available = vtel::json_string_field(fields, "available").value_or("true");
                    storage.set_available(available != "false");
                    continue;
                }
                if (type == "flush") {
                    storage.flush();
                    client->send_line("{\"schema_version\":1,\"type\":\"flush_done\"}");
                    continue;
                }
                if (type == "telemetry") {
                    storage.append_batch({vtel::telemetry_from_fields(fields)});
                    ++accepted;
                    continue;
                }
                if (type == "query") {
                    storage.flush();
                    const auto request_id = vtel::json_string_field(fields, "request_id").value_or("query");
                    const auto run_id = vtel::json_string_field(fields, "run_id").value_or("");
                    const auto start = vtel::json_string_field(fields, "from").value_or("0");
                    const auto end = vtel::json_string_field(fields, "to").value_or("18446744073709551615");
                    const auto limit_text = vtel::json_string_field(fields, "limit").value_or("0");
                    std::size_t limit = 0;
                    try {
                        limit = static_cast<std::size_t>(std::stoull(limit_text));
                    } catch (...) {
                        limit = 0;
                    }
                    const auto rows = storage.query_range(run_id, start, end, limit);
                    std::ostringstream begin;
                    begin << "{\"schema_version\":1,\"type\":\"query_begin\",\"request_id\":\"" << vtel::json_escape(request_id)
                          << "\",\"count\":" << rows.size() << '}';
                    client->send_line(begin.str());
                    for (const auto& row : rows) {
                        client->send_line(vtel::ndjson_telemetry_message(row));
                    }
                    client->send_line("{\"schema_version\":1,\"type\":\"query_end\",\"request_id\":\"" + vtel::json_escape(request_id) +
                                      "\"}");
                    client->flush();
                }
            }
        }
        vtel::prune_clients(clients);
        const auto now = std::chrono::steady_clock::now();
        if (now - last_heartbeat >= std::chrono::milliseconds(200)) {
            const auto health = storage.health();
            vtel::broadcast(clients,
                            vtel::ndjson_heartbeat_message("storage",
                                                           health.available ? "RUNNING" : "DEGRADED",
                                                           accepted,
                                                           health.dropped,
                                                           health.queued));
            last_heartbeat = now;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    storage.flush();
    return 0;
}
