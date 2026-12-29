#include "vtel/api_service.hpp"

#include "vtel/json_util.hpp"

#include <cstdint>
#include <sstream>
#include <string>

namespace vtel {
namespace {

ApiResponse json_response(int status, const std::string& body) {
    return ApiResponse{status, "application/json", body};
}

std::string ack_json(const CommandAck& ack) {
    std::ostringstream out;
    out << "{\"request_id\":\"" << json_escape(ack.request_id) << "\","
        << "\"accepted\":" << (ack.accepted ? "true" : "false") << ','
        << "\"detail\":\"" << json_escape(ack.detail) << "\"}";
    return out.str();
}

std::string query_value(const std::string& path, const std::string& key) {
    const auto q = path.find('?');
    if (q == std::string::npos) {
        return {};
    }
    const std::string query = path.substr(q + 1);
    const std::string token = key + "=";
    const auto pos = query.find(token);
    if (pos == std::string::npos) {
        return {};
    }
    const auto start = pos + token.size();
    const auto end = query.find('&', start);
    return query.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

std::string path_only(const std::string& path) {
    const auto q = path.find('?');
    return q == std::string::npos ? path : path.substr(0, q);
}

}  // namespace

ApiService::ApiService(PipelineRuntime& runtime) : runtime_(runtime) {}

ApiResponse ApiService::handle(const std::string& method, const std::string& path, const std::string& body) {
    const std::string route = path_only(path);
    const auto object = body.empty() ? std::map<std::string, std::string>{} : parse_flat_json_object(body);
    if (!body.empty() && !object.has_value()) {
        return json_response(400, "{\"error\":\"invalid json\"}");
    }
    const auto fields = object.value_or(std::map<std::string, std::string>{});
    const std::string request_id = json_string_field(fields, "request_id").value_or("req-local");

    if (method == "GET" && route == "/health") {
        return json_response(200, runtime_.health_json());
    }
    if (method == "GET" && route == "/snapshot") {
        return json_response(200, runtime_.snapshot_json());
    }

    if (method == "POST" && route == "/runs/start") {
        const auto seed = json_number_field(fields, "seed").value_or(1.0);
        const auto ack = runtime_.start_run(request_id, static_cast<std::uint64_t>(seed));
        return json_response(ack.accepted ? 200 : 409, ack_json(ack));
    }
    if (method == "POST" && route == "/runs/pause") {
        const auto ack = runtime_.pause(request_id);
        return json_response(ack.accepted ? 200 : 409, ack_json(ack));
    }
    if (method == "POST" && route == "/runs/resume") {
        const auto ack = runtime_.resume(request_id);
        return json_response(ack.accepted ? 200 : 409, ack_json(ack));
    }
    if (method == "POST" && route == "/runs/step") {
        const int count = static_cast<int>(json_number_field(fields, "count").value_or(1.0));
        const auto ack = runtime_.step_n(request_id, count);
        return json_response(ack.accepted ? 200 : 409, ack_json(ack));
    }
    if (method == "POST" && route == "/runs/stop") {
        const auto ack = runtime_.stop(request_id);
        return json_response(ack.accepted ? 200 : 409, ack_json(ack));
    }
    if (method == "POST" && route == "/runs/reset") {
        const auto ack = runtime_.reset(request_id);
        return json_response(ack.accepted ? 200 : 409, ack_json(ack));
    }
    if (method == "POST" && route == "/engine/start") {
        runtime_.engine_start();
        return json_response(200, "{\"accepted\":true}");
    }
    if (method == "POST" && route == "/engine/stop") {
        runtime_.engine_stop();
        return json_response(200, "{\"accepted\":true}");
    }
    if (method == "POST" && route == "/engine/throttle") {
        runtime_.set_throttle_percent(json_number_field(fields, "percent").value_or(0.0));
        return json_response(200, "{\"accepted\":true}");
    }
    if (method == "POST" && route == "/engine/load") {
        runtime_.set_load_percent(json_number_field(fields, "percent").value_or(0.0));
        return json_response(200, "{\"accepted\":true}");
    }
    if (method == "POST" && route == "/faults/cooling-loss") {
        runtime_.inject_cooling_loss();
        return json_response(200, "{\"accepted\":true}");
    }
    if (method == "POST" && route == "/faults/cooling-restore") {
        runtime_.clear_cooling_loss();
        return json_response(200, "{\"accepted\":true}");
    }
    if (method == "POST" && route == "/ecu/clear-fault") {
        runtime_.clear_ecu_fault();
        return json_response(200, "{\"accepted\":true}");
    }
    if (method == "POST" && route == "/diagnostics/read-dtc") {
        const auto ack = runtime_.diagnostic_read_dtc(request_id);
        return json_response(ack.accepted ? 200 : 409, ack_json(ack));
    }
    if (method == "POST" && route == "/diagnostics/read-rpm") {
        const auto ack = runtime_.diagnostic_read_rpm(request_id);
        return json_response(ack.accepted ? 200 : 409, ack_json(ack));
    }
    if (method == "POST" && route == "/diagnostics/clear") {
        const auto ack = runtime_.diagnostic_clear(request_id);
        return json_response(ack.accepted ? 200 : 409, ack_json(ack));
    }
    if (method == "POST" && route == "/realtime/run") {
        ExperimentRequest request;
        request.scenario = json_string_field(fields, "scenario").value_or("feasible");
        request.native.samples = static_cast<std::uint32_t>(json_number_field(fields, "samples").value_or(20.0));
        request.native.period_us = static_cast<std::uint32_t>(json_number_field(fields, "period_us").value_or(10000.0));
        request.native.work_ns = static_cast<std::uint64_t>(json_number_field(fields, "work_ns").value_or(150000.0));
        request.native.repetitions = static_cast<std::uint32_t>(json_number_field(fields, "repetitions").value_or(1.0));
        const auto ack = runtime_.run_realtime_experiment(request_id, request);
        return json_response(ack.accepted ? 200 : 409, ack_json(ack));
    }
    if (method == "GET" && route == "/realtime/export") {
        return json_response(200, runtime_.realtime_export_json());
    }
    if (method == "GET" && route == "/realtime/status") {
        return json_response(200, runtime_.realtime_export_json());
    }
    if (method == "GET" && route.rfind("/runs/", 0) == 0 && route.find("/telemetry") != std::string::npos) {
        const std::string prefix = "/runs/";
        const auto telemetry_pos = route.find("/telemetry");
        const std::string run_id = route.substr(prefix.size(), telemetry_pos - prefix.size());
        const std::string start = query_value(path, "from").empty() ? "0" : query_value(path, "from");
        const std::string end = query_value(path, "to").empty() ? "18446744073709551615" : query_value(path, "to");
        const std::string limit_text = query_value(path, "limit");
        std::size_t limit = 500;
        if (!limit_text.empty()) {
            try {
                limit = static_cast<std::size_t>(std::stoull(limit_text));
            } catch (...) {
                limit = 500;
            }
        }
        if (limit == 0 || limit > 2000) {
            limit = 2000;
        }
        const auto rows = runtime_.query_run(run_id, start, end, limit);
        std::ostringstream out;
        out << '[';
        for (std::size_t i = 0; i < rows.size(); ++i) {
            if (i != 0) {
                out << ',';
            }
            out << telemetry_to_json(rows[i]);
        }
        out << ']';
        return json_response(200, out.str());
    }

    return json_response(404, "{\"error\":\"not found\"}");
}

}  // namespace vtel
