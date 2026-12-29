#include "vtel/api_service.hpp"
#include "vtel/http_server.hpp"
#include "vtel/pipeline_runtime.hpp"

#include <atomic>
#include <chrono>
#include <iostream>
#include <string>
#include <thread>

namespace {

int run_self_test(const std::string& db_path) {
    vtel::PipelineRuntime runtime(db_path);
    if (!runtime.open()) {
        std::cerr << "failed to open storage\n";
        return 1;
    }
    if (!runtime.start_run("req-1", 1).accepted) {
        std::cerr << "failed to start run\n";
        return 1;
    }
    runtime.set_load_percent(20.0);
    runtime.engine_start();
    runtime.set_throttle_percent(50.0);
    runtime.step_n("req-2", 40);
    runtime.inject_cooling_loss();
    runtime.step_n("req-3", 20);
    const auto run_id = runtime.scc().run_id();
    runtime.stop("req-4");

    vtel::PipelineRuntime reopened(db_path);
    if (!reopened.open()) {
        std::cerr << "failed to reopen storage\n";
        return 1;
    }
    const auto rows = reopened.query_run(run_id, "0", "18446744073709551615");
    if (rows.empty()) {
        std::cerr << "no telemetry survived restart\n";
        return 1;
    }
    bool saw_temperature = false;
    for (const auto& row : rows) {
        if (row.signal == "engine.coolant_temperature" && row.unit == "degC") {
            saw_temperature = true;
            break;
        }
    }
    if (!saw_temperature) {
        std::cerr << "coolant temperature was not stored\n";
        return 1;
    }
    std::cout << "p2_vertical_slice passed\n";
    std::cout << "run_id=" << run_id << '\n';
    std::cout << "records=" << rows.size() << '\n';
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::string db_path = "vtel-run.sqlite";
    std::string ui_root = "web-interface/dist";
    std::string bind_host = "127.0.0.1";
    bool serve = false;
    bool self_test = false;
    std::uint16_t port = 8080;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--db" && i + 1 < argc) {
            db_path = argv[++i];
        } else if (arg == "--ui" && i + 1 < argc) {
            ui_root = argv[++i];
        } else if (arg == "--bind" && i + 1 < argc) {
            bind_host = argv[++i];
        } else if (arg == "--serve") {
            serve = true;
        } else if (arg == "--self-test") {
            self_test = true;
        } else if (arg == "--port" && i + 1 < argc) {
            port = static_cast<std::uint16_t>(std::stoi(argv[++i]));
        }
    }

    if (self_test) {
        return run_self_test(db_path);
    }

    vtel::PipelineRuntime runtime(db_path);
    if (!runtime.open()) {
        std::cerr << "failed to open storage\n";
        return 1;
    }

    if (!serve) {
        return run_self_test(db_path);
    }

    if (!runtime.start_distributed()) {
        std::cerr << "failed to start ingest, processing, and storage children\n";
        return 1;
    }

    std::atomic<bool> ticking{true};
    std::thread stepper([&]() {
        while (ticking.load()) {
            runtime.tick_if_running();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    });

    vtel::ApiService api(runtime);
    vtel::HttpServer server(api, bind_host, port);
    server.set_static_root(ui_root);
    if (!server.start()) {
        ticking = false;
        stepper.join();
        std::cerr << "failed to bind API on " << bind_host << '\n';
        return 1;
    }
    std::cout << "lab_runtime listening on " << bind_host << ":" << server.port() << '\n';
    server.serve_forever();
    ticking = false;
    stepper.join();
    return 0;
}
