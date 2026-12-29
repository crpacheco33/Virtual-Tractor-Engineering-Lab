#include "vtel/node_process.hpp"

#include <chrono>
#include <csignal>
#include <string>

namespace vtel {

bool parse_node_args(int argc, char** argv, NodeProcessArgs& args) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            args.port = static_cast<std::uint16_t>(std::stoi(argv[++i]));
        } else if (arg == "--forward-port" && i + 1 < argc) {
            args.forward_port = static_cast<std::uint16_t>(std::stoi(argv[++i]));
        } else if (arg == "--db" && i + 1 < argc) {
            args.db_path = argv[++i];
        }
    }
    return args.port != 0;
}

std::uint64_t host_monotonic_ns() {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
}

void ignore_sigpipe() {
    std::signal(SIGPIPE, SIG_IGN);
}

void accept_clients(NdjsonListener& listener, std::vector<std::unique_ptr<NdjsonConnection>>& clients) {
    while (true) {
        const int fd = listener.accept_fd();
        if (fd < 0) {
            break;
        }
        clients.push_back(std::make_unique<NdjsonConnection>(fd));
    }
}

void prune_clients(std::vector<std::unique_ptr<NdjsonConnection>>& clients) {
    for (auto it = clients.begin(); it != clients.end();) {
        if (!(*it)->connected()) {
            it = clients.erase(it);
        } else {
            ++it;
        }
    }
}

void broadcast(std::vector<std::unique_ptr<NdjsonConnection>>& clients, const std::string& line) {
    for (auto& client : clients) {
        client->send_line(line);
        client->flush();
    }
}

}  // namespace vtel
