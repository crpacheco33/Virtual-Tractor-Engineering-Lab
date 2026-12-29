#include "vtel/node_supervisor.hpp"

#include "vtel/json_util.hpp"
#include "vtel/ndjson_transport.hpp"
#include "vtel/node_process.hpp"
#include "vtel/sqlite_storage.hpp"
#include "vtel/storage_path.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <limits.h>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace vtel {
namespace {

constexpr std::size_t kOfferQueueCapacity = 1024;
constexpr int kMaxRestarts = 8;
constexpr std::uint64_t kDegradedAfterMs = 1000;
constexpr std::uint64_t kFailedAfterMs = 3000;

std::string find_binary(const std::string& name) {
    char path[PATH_MAX];
    const ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (length <= 0) {
        return name;
    }
    path[length] = '\0';
    std::string exe(path);
    const auto slash = exe.find_last_of('/');
    const std::string dir = slash == std::string::npos ? "." : exe.substr(0, slash);
    const std::string candidate = dir + "/" + name;
    if (access(candidate.c_str(), X_OK) == 0) {
        return candidate;
    }
    const std::string parent = dir + "/../" + name;
    if (access(parent.c_str(), X_OK) == 0) {
        return parent;
    }
    return candidate;
}

std::uint16_t allocate_port() {
    NdjsonListener listener;
    if (!listener.bind_local(0)) {
        return 0;
    }
    return listener.port();
}

pid_t spawn_process(const std::string& binary, const std::vector<std::string>& args) {
    const pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        std::vector<char*> argv;
        argv.push_back(const_cast<char*>(binary.c_str()));
        std::vector<std::string> storage = args;
        for (auto& arg : storage) {
            argv.push_back(arg.data());
        }
        argv.push_back(nullptr);
        execv(binary.c_str(), argv.data());
        _exit(127);
    }
    return pid;
}

bool process_alive(pid_t pid) {
    if (pid <= 0) {
        return false;
    }
    int status = 0;
    const pid_t result = waitpid(pid, &status, WNOHANG);
    return result == 0;
}

std::uint64_t now_ms() {
    return host_monotonic_ns() / 1000000ULL;
}

}  // namespace

struct NodeSupervisor::Impl {
    struct Child {
        std::string id;
        std::string binary;
        std::vector<std::string> args;
        std::uint16_t port = 0;
        pid_t pid = -1;
        std::unique_ptr<NdjsonConnection> connection;
        PipelineNodeStatus status;
        std::uint64_t last_heartbeat_ms = 0;
        std::uint32_t restarts = 0;
    };

    std::mutex mutex;
    std::condition_variable cv;
    std::atomic<bool> running{false};
    std::thread io_thread;
    std::string storage_path;
    Child ingest;
    Child processing;
    Child storage;
    std::deque<std::string> offer_queue;
    std::uint64_t supervisor_drops = 0;
    std::uint64_t ingest_rejected = 0;
    bool query_waiting = false;
    bool query_done = false;
    std::string query_request_id;
    std::vector<TelemetryRecord> query_rows;
    bool flush_waiting = false;
    bool flush_done = false;
    SpdkCapability capability;
    std::string benchmark_json = "{}";

    void start_child(Child& child) {
        child.args.clear();
        child.args.push_back("--port");
        child.args.push_back(std::to_string(child.port));
        if (child.id == "ingest") {
            child.args.push_back("--forward-port");
            child.args.push_back(std::to_string(processing.port));
        } else if (child.id == "processing") {
            child.args.push_back("--forward-port");
            child.args.push_back(std::to_string(storage.port));
        } else {
            child.args.push_back("--db");
            child.args.push_back(storage_path);
        }
        child.pid = spawn_process(child.binary, child.args);
        child.status.id = child.id;
        child.status.state = "STARTING";
        child.status.pid = static_cast<int>(child.pid);
        child.status.restart_count = child.restarts;
        child.last_heartbeat_ms = now_ms();
    }

    bool connect_child(Child& child) {
        if (!child.connection) {
            child.connection = std::make_unique<NdjsonConnection>();
        }
        if (child.connection->connected()) {
            return true;
        }
        if (child.connection->connect_local(child.port)) {
            child.connection->send_line("{\"schema_version\":1,\"type\":\"hello\",\"node\":\"scc\"}");
            return true;
        }
        return false;
    }

    bool connect_child_retry(Child& child) {
        for (int i = 0; i < 50; ++i) {
            if (connect_child(child)) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return false;
    }

    void handle_line(Child& child, const std::string& line) {
        std::map<std::string, std::string> fields;
        if (!parse_ndjson_object(line, fields)) {
            return;
        }
        const auto type = json_string_field(fields, "type").value_or("");
        if (type == "heartbeat") {
            child.last_heartbeat_ms = now_ms();
            child.status.accepted = static_cast<std::uint64_t>(json_number_field(fields, "accepted").value_or(0.0));
            child.status.dropped = static_cast<std::uint64_t>(json_number_field(fields, "dropped").value_or(0.0));
            child.status.queued = static_cast<std::uint64_t>(json_number_field(fields, "queued").value_or(0.0));
            child.status.state = json_string_field(fields, "state").value_or("RUNNING");
            child.status.heartbeat_age_ms = 0;
            return;
        }
        if (type == "query_begin") {
            query_rows.clear();
            return;
        }
        if (type == "telemetry" && query_waiting) {
            query_rows.push_back(telemetry_from_fields(fields));
            return;
        }
        if (type == "query_end" && query_waiting) {
            query_done = true;
            cv.notify_all();
            return;
        }
        if (type == "flush_done" && flush_waiting) {
            flush_done = true;
            cv.notify_all();
        }
    }

    void poll_child(Child& child) {
        if (!child.connection || !child.connection->connected()) {
            connect_child(child);
        }
        if (!child.connection || !child.connection->connected()) {
            return;
        }
        child.connection->flush();
        while (const auto line = child.connection->recv_line()) {
            handle_line(child, *line);
        }
        const std::uint64_t age = now_ms() - child.last_heartbeat_ms;
        child.status.heartbeat_age_ms = age;
        child.status.pid = static_cast<int>(child.pid);
        child.status.restart_count = child.restarts;
        if (!process_alive(child.pid)) {
            child.status.state = "FAILED";
            if (child.restarts < static_cast<std::uint32_t>(kMaxRestarts) && running.load()) {
                ++child.restarts;
                start_child(child);
                connect_child(child);
            }
            return;
        }
        if (age >= kFailedAfterMs) {
            child.status.state = "FAILED";
        } else if (age >= kDegradedAfterMs) {
            child.status.state = "DEGRADED";
        }
    }

    void io_loop() {
        while (running.load()) {
            {
                std::lock_guard<std::mutex> lock(mutex);
                while (!offer_queue.empty() && ingest.connection && ingest.connection->connected()) {
                    if (!ingest.connection->send_line(offer_queue.front())) {
                        break;
                    }
                    offer_queue.pop_front();
                }
                poll_child(storage);
                poll_child(processing);
                poll_child(ingest);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
};

NodeSupervisor::NodeSupervisor() : impl_(new Impl) {}

NodeSupervisor::~NodeSupervisor() {
    stop();
    delete impl_;
}

bool NodeSupervisor::start(const std::string& storage_path) {
    stop();
    if (storage_path_is_forbidden(storage_path)) {
        return false;
    }
    impl_->storage_path = storage_path;
    impl_->capability = probe_spdk_capability();
    impl_->ingest.id = "ingest";
    impl_->processing.id = "processing";
    impl_->storage.id = "storage";
    impl_->ingest.binary = find_binary("vtel_ingest_node");
    impl_->processing.binary = find_binary("vtel_processing_node");
    impl_->storage.binary = find_binary("vtel_storage_node");
    impl_->storage.port = allocate_port();
    impl_->processing.port = allocate_port();
    impl_->ingest.port = allocate_port();
    if (impl_->storage.port == 0 || impl_->processing.port == 0 || impl_->ingest.port == 0) {
        return false;
    }
    impl_->start_child(impl_->storage);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    impl_->start_child(impl_->processing);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    impl_->start_child(impl_->ingest);
    if (!impl_->connect_child_retry(impl_->storage) || !impl_->connect_child_retry(impl_->processing) ||
        !impl_->connect_child_retry(impl_->ingest)) {
        stop();
        return false;
    }
    impl_->running = true;
    impl_->io_thread = std::thread([this]() { impl_->io_loop(); });
    return true;
}

void NodeSupervisor::stop() {
    if (!impl_) {
        return;
    }
    impl_->running = false;
    if (impl_->io_thread.joinable()) {
        impl_->io_thread.join();
    }
    auto shutdown_child = [](Impl::Child& child) {
        if (child.connection && child.connection->connected()) {
            child.connection->send_line("{\"schema_version\":1,\"type\":\"shutdown\"}");
        }
        if (child.pid > 0) {
            kill(child.pid, SIGTERM);
            int status = 0;
            waitpid(child.pid, &status, 0);
            child.pid = -1;
        }
        if (child.connection) {
            child.connection->close();
        }
        child.status.state = "STOPPED";
    };
    shutdown_child(impl_->ingest);
    shutdown_child(impl_->processing);
    shutdown_child(impl_->storage);
}

bool NodeSupervisor::active() const {
    return impl_ && impl_->running.load();
}

bool NodeSupervisor::offer_frame(const std::string& run_id,
                                 const std::string& source_id,
                                 const CanFrame& frame,
                                 std::uint64_t simulation_time_ns,
                                 std::uint64_t host_receive_monotonic_ns) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->offer_queue.size() >= kOfferQueueCapacity) {
        ++impl_->supervisor_drops;
        return false;
    }
    impl_->offer_queue.push_back(
        ndjson_frame_message(run_id, source_id, frame, simulation_time_ns, host_receive_monotonic_ns));
    return true;
}

void NodeSupervisor::set_storage_available(bool available) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->storage.connection && impl_->storage.connection->connected()) {
        impl_->storage.connection->send_line(std::string("{\"schema_version\":1,\"type\":\"health\",\"available\":\"") +
                                             (available ? "true" : "false") + "\"}");
    }
}

bool NodeSupervisor::flush_storage() {
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->flush_waiting = true;
        impl_->flush_done = false;
        if (impl_->storage.connection && impl_->storage.connection->connected()) {
            impl_->storage.connection->send_line("{\"schema_version\":1,\"type\":\"flush\"}");
        }
    }
    std::unique_lock<std::mutex> lock(impl_->mutex);
    const bool ok = impl_->cv.wait_for(lock, std::chrono::milliseconds(1500), [&]() { return impl_->flush_done; });
    impl_->flush_waiting = false;
    return ok;
}

std::vector<TelemetryRecord> NodeSupervisor::query_run(const std::string& run_id,
                                                      const std::string& start_time_ns,
                                                      const std::string& end_time_ns,
                                                      std::size_t limit) {
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->query_waiting = true;
        impl_->query_done = false;
        impl_->query_rows.clear();
        impl_->query_request_id = "q-" + std::to_string(now_ms());
        std::ostringstream query;
        query << "{\"schema_version\":1,\"type\":\"query\",\"request_id\":\"" << json_escape(impl_->query_request_id) << "\","
              << "\"run_id\":\"" << json_escape(run_id) << "\","
              << "\"from\":\"" << json_escape(start_time_ns) << "\","
              << "\"to\":\"" << json_escape(end_time_ns) << "\","
              << "\"limit\":\"" << limit << "\"}";
        if (impl_->storage.connection && impl_->storage.connection->connected()) {
            impl_->storage.connection->send_line(query.str());
        }
    }
    std::unique_lock<std::mutex> lock(impl_->mutex);
    impl_->cv.wait_for(lock, std::chrono::milliseconds(8000), [&]() { return impl_->query_done; });
    impl_->query_waiting = false;
    return impl_->query_rows;
}

DistributionSnapshot NodeSupervisor::snapshot() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    DistributionSnapshot snapshot;
    snapshot.active = impl_->running.load();
    snapshot.mode = snapshot.active ? "supervised-processes" : "in-process";
    snapshot.supervisor_drops = impl_->supervisor_drops + impl_->offer_queue.size() * 0;
    snapshot.nodes = {impl_->ingest.status, impl_->processing.status, impl_->storage.status};
    snapshot.ingest_accepted = impl_->ingest.status.accepted;
    snapshot.ingest_dropped = impl_->ingest.status.dropped + impl_->supervisor_drops;
    snapshot.ingest_queue_depth = impl_->ingest.status.queued + impl_->offer_queue.size();
    snapshot.ingest_rejected = impl_->ingest_rejected;
    snapshot.storage.backend = "sqlite";
    snapshot.storage.available = impl_->storage.status.state != "FAILED" && impl_->storage.status.state != "STOPPED";
    snapshot.storage.queued = impl_->storage.status.queued;
    snapshot.storage.dropped = impl_->storage.status.dropped;
    snapshot.storage.detail = impl_->storage_path;
    snapshot.capability = impl_->capability;
    snapshot.benchmark_json = impl_->benchmark_json;
    return snapshot;
}

int NodeSupervisor::node_pid(const std::string& id) const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (id == "ingest") {
        return static_cast<int>(impl_->ingest.pid);
    }
    if (id == "processing") {
        return static_cast<int>(impl_->processing.pid);
    }
    if (id == "storage") {
        return static_cast<int>(impl_->storage.pid);
    }
    return -1;
}

bool NodeSupervisor::kill_node_for_test(const std::string& id) {
    const int pid = node_pid(id);
    if (pid <= 0) {
        return false;
    }
    return kill(pid, SIGKILL) == 0;
}

void NodeSupervisor::set_benchmark_json(std::string json) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->benchmark_json = std::move(json);
}

std::string distribution_snapshot_json(const DistributionSnapshot& snapshot) {
    std::ostringstream out;
    out << '{'
        << "\"active\":" << (snapshot.active ? "true" : "false") << ','
        << "\"mode\":\"" << json_escape(snapshot.mode) << "\","
        << "\"supervisor_drops\":" << snapshot.supervisor_drops << ','
        << "\"nodes\":[";
    for (std::size_t i = 0; i < snapshot.nodes.size(); ++i) {
        const auto& node = snapshot.nodes[i];
        if (i != 0) {
            out << ',';
        }
        out << "{\"id\":\"" << json_escape(node.id) << "\","
            << "\"state\":\"" << json_escape(node.state) << "\","
            << "\"heartbeat_age_ms\":" << node.heartbeat_age_ms << ','
            << "\"restart_count\":" << node.restart_count << ','
            << "\"config_revision\":" << node.config_revision << ','
            << "\"accepted\":" << node.accepted << ','
            << "\"dropped\":" << node.dropped << ','
            << "\"queued\":" << node.queued << ','
            << "\"pid\":" << node.pid << '}';
    }
    out << "],\"capability\":" << spdk_capability_json(snapshot.capability)
        << ",\"benchmark\":" << (snapshot.benchmark_json.empty() ? "{}" : snapshot.benchmark_json) << '}';
    return out.str();
}

std::string run_sqlite_benchmark_json() {
    const std::string path = "/tmp/vtel-p7-sqlite-benchmark.sqlite";
    std::remove(path.c_str());
    SqliteStorage storage(path);
    if (!storage.open()) {
        return "{\"backend\":\"sqlite\",\"ran\":false,\"reason\":\"failed to open temporary sqlite file\"}";
    }
    constexpr int kRecords = 2000;
    const std::uint64_t start = host_monotonic_ns();
    std::vector<TelemetryRecord> batch;
    batch.reserve(100);
    for (int i = 0; i < kRecords; ++i) {
        TelemetryRecord record;
        record.run_id = "bench-run";
        record.source_id = "engine-ecu-01";
        record.sequence = std::to_string(i);
        record.simulation_time_ns = std::to_string(static_cast<std::uint64_t>(i) * static_cast<std::uint64_t>(10000000));
        record.signal = "engine.rpm";
        record.value = 800.0 + static_cast<double>(i % 50);
        record.unit = "rpm";
        record.quality = "good";
        record.provenance = "simulated";
        batch.push_back(record);
        if (batch.size() == 100) {
            storage.append_batch(batch);
            batch.clear();
        }
    }
    if (!batch.empty()) {
        storage.append_batch(batch);
    }
    storage.flush();
    const auto rows = storage.query_range("bench-run", "0", "18446744073709551615");
    const std::uint64_t elapsed_ns = host_monotonic_ns() - start;
    storage.close();
    std::remove(path.c_str());
    std::ostringstream out;
    out << '{'
        << "\"backend\":\"sqlite\","
        << "\"ran\":true,"
        << "\"records_written\":" << kRecords << ','
        << "\"records_queried\":" << rows.size() << ','
        << "\"elapsed_ns\":" << elapsed_ns << ','
        << "\"durability\":\"sqlite DELETE journal, flush after append\","
        << "\"spdk_compared\":false,"
        << "\"notes\":\"SQLite temporary-file benchmark. SPDK numbers are not reported because the experiment was skipped.\""
        << '}';
    return out.str();
}

}  // namespace vtel
