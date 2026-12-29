#include "vtel/http_server.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <fstream>
#include <sstream>
#include <string>
#include <thread>

namespace vtel {
namespace {

std::string read_request(int client_fd) {
    std::string data;
    char buffer[1024];
    while (data.find("\r\n\r\n") == std::string::npos) {
        const ssize_t n = recv(client_fd, buffer, sizeof(buffer), 0);
        if (n <= 0) {
            break;
        }
        data.append(buffer, static_cast<std::size_t>(n));
        if (data.size() > 65536) {
            break;
        }
    }
    const auto header_end = data.find("\r\n\r\n");
    if (header_end == std::string::npos) {
        return data;
    }
    std::size_t content_length = 0;
    const auto length_pos = data.find("Content-Length:");
    if (length_pos != std::string::npos && length_pos < header_end) {
        content_length = static_cast<std::size_t>(std::stoul(data.substr(length_pos + 15)));
    }
    const std::size_t body_start = header_end + 4;
    while (data.size() < body_start + content_length) {
        const ssize_t n = recv(client_fd, buffer, sizeof(buffer), 0);
        if (n <= 0) {
            break;
        }
        data.append(buffer, static_cast<std::size_t>(n));
    }
    return data;
}

const char* status_text(int status) {
    switch (status) {
        case 200:
            return "OK";
        case 400:
            return "Bad Request";
        case 404:
            return "Not Found";
        case 409:
            return "Conflict";
        default:
            return "OK";
    }
}

std::string mime_type(const std::string& path) {
    if (path.size() >= 5 && path.substr(path.size() - 5) == ".html") {
        return "text/html; charset=utf-8";
    }
    if (path.size() >= 3 && path.substr(path.size() - 3) == ".js") {
        return "text/javascript; charset=utf-8";
    }
    if (path.size() >= 4 && path.substr(path.size() - 4) == ".css") {
        return "text/css; charset=utf-8";
    }
    if (path.size() >= 4 && path.substr(path.size() - 4) == ".svg") {
        return "image/svg+xml";
    }
    if (path.size() >= 4 && path.substr(path.size() - 4) == ".png") {
        return "image/png";
    }
    if (path.size() >= 5 && path.substr(path.size() - 5) == ".json") {
        return "application/json";
    }
    return "application/octet-stream";
}

bool is_api_route(const std::string& path) {
    return path.rfind("/health", 0) == 0 || path.rfind("/snapshot", 0) == 0 || path.rfind("/runs", 0) == 0 ||
           path.rfind("/engine", 0) == 0 || path.rfind("/faults", 0) == 0 || path.rfind("/ecu", 0) == 0 ||
           path.rfind("/realtime", 0) == 0 || path.rfind("/diagnostics", 0) == 0;
}

bool send_all(int client_fd, const std::string& payload) {
    std::size_t sent = 0;
    while (sent < payload.size()) {
        const ssize_t n = send(client_fd, payload.data() + sent, payload.size() - sent, 0);
        if (n <= 0) {
            return false;
        }
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

}  // namespace

HttpServer::HttpServer(ApiService& api, std::string host, std::uint16_t port)
    : api_(api), host_(std::move(host)), port_(port) {}

void HttpServer::set_static_root(std::string static_root) {
    static_root_ = std::move(static_root);
}

bool HttpServer::start() {
    listen_fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd_ < 0) {
        return false;
    }
    int yes = 1;
    setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port_);
    if (inet_pton(AF_INET, host_.c_str(), &addr.sin_addr) != 1) {
        return false;
    }
    if (bind(listen_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        return false;
    }
    if (listen(listen_fd_, 128) != 0) {
        return false;
    }
    sockaddr_in bound{};
    socklen_t bound_len = sizeof(bound);
    if (getsockname(listen_fd_, reinterpret_cast<sockaddr*>(&bound), &bound_len) == 0) {
        bound_port_ = ntohs(bound.sin_port);
    }
    running_ = true;
    return true;
}

void HttpServer::handle_client(int client_fd) {
    timeval timeout{};
    timeout.tv_sec = 30;
    setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(client_fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

    const std::string request = read_request(client_fd);
    std::istringstream stream(request);
    std::string method;
    std::string path;
    std::string version;
    stream >> method >> path >> version;
    const auto header_end = request.find("\r\n\r\n");
    const std::string body = header_end == std::string::npos ? std::string{} : request.substr(header_end + 4);

    ApiResponse response;
    if (method == "GET" && !static_root_.empty() && !is_api_route(path)) {
        std::string relative = path == "/" ? "/index.html" : path;
        if (relative.find("..") != std::string::npos) {
            response = ApiResponse{400, "text/plain", "invalid path"};
        } else {
            const std::string file_path = static_root_ + relative;
            std::ifstream file(file_path, std::ios::binary);
            if (!file) {
                std::ifstream fallback(static_root_ + "/index.html", std::ios::binary);
                if (!fallback) {
                    response = ApiResponse{404, "text/plain", "not found"};
                } else {
                    std::ostringstream buffer;
                    buffer << fallback.rdbuf();
                    response = ApiResponse{200, "text/html; charset=utf-8", buffer.str()};
                }
            } else {
                std::ostringstream buffer;
                buffer << file.rdbuf();
                response = ApiResponse{200, mime_type(relative), buffer.str()};
            }
        }
    } else if (method == "GET" && (path.rfind("/health", 0) == 0 || path.rfind("/snapshot", 0) == 0)) {
        response = api_.handle(method, path, body);
    } else {
        std::lock_guard<std::mutex> lock(api_mutex_);
        response = api_.handle(method, path, body);
    }

    const bool html = response.content_type.find("text/html") != std::string::npos;
    const char* cache = html ? "no-store" : "no-cache";
    std::ostringstream out;
    out << "HTTP/1.1 " << response.status << ' ' << status_text(response.status) << "\r\n"
        << "Content-Type: " << response.content_type << "\r\n"
        << "Content-Length: " << response.body.size() << "\r\n"
        << "Cache-Control: " << cache << "\r\n"
        << "Access-Control-Allow-Origin: *\r\n"
        << "Connection: close\r\n\r\n"
        << response.body;
    const std::string payload = out.str();
    send_all(client_fd, payload);
}

void HttpServer::serve_forever() {
    while (running_) {
        const int client_fd = accept(listen_fd_, nullptr, nullptr);
        if (client_fd < 0) {
            continue;
        }
        if (inflight_.load() >= 32) {
            const std::string busy =
                "HTTP/1.1 503 Service Unavailable\r\nContent-Type: text/plain\r\nContent-Length: 4\r\nConnection: close\r\n\r\nbusy";
            send_all(client_fd, busy);
            close(client_fd);
            continue;
        }
        inflight_.fetch_add(1);
        std::thread([this, client_fd]() {
            handle_client(client_fd);
            close(client_fd);
            inflight_.fetch_sub(1);
        }).detach();
    }
}

void HttpServer::stop() {
    running_ = false;
    if (listen_fd_ >= 0) {
        close(listen_fd_);
        listen_fd_ = -1;
    }
}

}  // namespace vtel
