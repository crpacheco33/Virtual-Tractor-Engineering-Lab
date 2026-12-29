#pragma once

#include "vtel/api_service.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace vtel {

class HttpServer {
public:
    HttpServer(ApiService& api, std::string host, std::uint16_t port);
    void set_static_root(std::string static_root);
    bool start();
    void serve_forever();
    void stop();
    std::uint16_t port() const { return bound_port_; }

private:
    void handle_client(int client_fd);

    ApiService& api_;
    std::string host_;
    std::uint16_t port_;
    std::uint16_t bound_port_ = 0;
    int listen_fd_ = -1;
    std::atomic<bool> running_{false};
    std::string static_root_;
    std::mutex api_mutex_;
    std::atomic<int> inflight_{0};
};

}  // namespace vtel
