#pragma once

#include "vtel/ndjson_transport.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace vtel {

struct NodeProcessArgs {
    std::uint16_t port = 0;
    std::uint16_t forward_port = 0;
    std::string db_path;
};

bool parse_node_args(int argc, char** argv, NodeProcessArgs& args);
std::uint64_t host_monotonic_ns();
void ignore_sigpipe();
void accept_clients(NdjsonListener& listener, std::vector<std::unique_ptr<NdjsonConnection>>& clients);
void prune_clients(std::vector<std::unique_ptr<NdjsonConnection>>& clients);
void broadcast(std::vector<std::unique_ptr<NdjsonConnection>>& clients, const std::string& line);

}  // namespace vtel
