#include "vtel/pipeline_runtime.hpp"

#include "vtel/can_frame.hpp"
#include "vtel/json_util.hpp"

#include <chrono>
#include <sstream>

namespace vtel {
namespace {

const char* state_name(EngineStateId state) {
    switch (state) {
        case EngineStateId::Initializing:
            return "INITIALIZING";
        case EngineStateId::Standby:
            return "STANDBY";
        case EngineStateId::Running:
            return "RUNNING";
        case EngineStateId::Warning:
            return "WARNING";
        case EngineStateId::Fault:
            return "FAULT";
        case EngineStateId::Shutdown:
            return "SHUTDOWN";
    }
    return "UNKNOWN";
}

const char* fault_name(EngineFaultCode fault) {
    switch (fault) {
        case EngineFaultCode::None:
            return "NONE";
        case EngineFaultCode::OvertempWarning:
            return "OVERTEMP_WARNING";
        case EngineFaultCode::OvertempCritical:
            return "OVERTEMP_CRITICAL";
        case EngineFaultCode::SensorInvalid:
            return "SENSOR_INVALID";
    }
    return "UNKNOWN";
}

std::string hex_payload(const CanFrame& frame) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.resize(static_cast<std::size_t>(frame.dlc) * 2);
    for (std::uint8_t i = 0; i < frame.dlc && i < 8; ++i) {
        out[static_cast<std::size_t>(i) * 2] = kHex[(frame.data[i] >> 4u) & 0x0Fu];
        out[static_cast<std::size_t>(i) * 2 + 1] = kHex[frame.data[i] & 0x0Fu];
    }
    return out;
}

}  // namespace

PipelineRuntime::PipelineRuntime(std::string storage_path) : storage_(std::move(storage_path)) {}

bool PipelineRuntime::open() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return storage_.open();
}

std::uint64_t PipelineRuntime::host_monotonic_ns() const {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
}

void PipelineRuntime::drain_pipeline() {
    while (const auto frame = laboratory_.receive_pipeline()) {
        recent_frames_.push_back(*frame);
        if (recent_frames_.size() > 64) {
            recent_frames_.pop_front();
        }
        ingest_.ingest(*frame,
                       scc_.run_id(),
                       "engine-ecu-01",
                       laboratory_.clock().now_ns(),
                       host_monotonic_ns());
    }
    while (const auto raw = ingest_.pop()) {
        const ProcessResult processed = processing_.process(*raw);
        storage_.append_batch(processed.records);
        for (const auto& record : processed.records) {
            processing_.publish_live(record);
        }
    }
    scc_.set_degraded(!storage_.health().available);
}

CommandAck PipelineRuntime::start_run(const std::string& request_id, std::uint64_t seed) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const CommandAck ack = scc_.start_run(request_id, seed);
    if (!ack.accepted) {
        return ack;
    }
    laboratory_.reset(seed);
    ingest_.reset_counters();
    processing_.reset();
    recent_frames_.clear();
    return ack;
}

CommandAck PipelineRuntime::pause(const std::string& request_id) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const CommandAck ack = scc_.pause(request_id);
    if (ack.accepted) {
        laboratory_.pause();
    }
    return ack;
}

CommandAck PipelineRuntime::resume(const std::string& request_id) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const CommandAck ack = scc_.resume(request_id);
    if (ack.accepted) {
        laboratory_.resume();
    }
    return ack;
}

CommandAck PipelineRuntime::step_once(const std::string& request_id) {
    return step_n(request_id, 1);
}

CommandAck PipelineRuntime::step_n(const std::string& request_id, int count) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (scc_.run_state() != RunState::Running && scc_.run_state() != RunState::Paused) {
        return CommandAck{request_id, false, "step requires an active run"};
    }
    const bool was_paused = laboratory_.paused();
    if (was_paused) {
        laboratory_.resume();
    }
    for (int i = 0; i < count; ++i) {
        laboratory_.step();
        drain_pipeline();
    }
    if (was_paused || scc_.run_state() == RunState::Paused) {
        laboratory_.pause();
    }
    return CommandAck{request_id, true, "stepped"};
}

CommandAck PipelineRuntime::stop(const std::string& request_id) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    drain_pipeline();
    storage_.flush();
    laboratory_.pause();
    return scc_.stop(request_id);
}

CommandAck PipelineRuntime::reset(const std::string& request_id) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    laboratory_.reset(scc_.seed());
    ingest_.reset_counters();
    processing_.reset();
    recent_frames_.clear();
    return scc_.reset(request_id);
}

void PipelineRuntime::engine_start() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    laboratory_.engine_start();
}

void PipelineRuntime::engine_stop() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    laboratory_.engine_stop();
}

void PipelineRuntime::set_throttle_percent(double throttle_percent) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    laboratory_.set_throttle_percent(throttle_percent);
}

void PipelineRuntime::set_load_percent(double load_percent) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    laboratory_.set_load_percent(load_percent);
}

void PipelineRuntime::inject_cooling_loss() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    laboratory_.inject_cooling_loss();
}

void PipelineRuntime::clear_cooling_loss() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    laboratory_.clear_cooling_loss();
}

void PipelineRuntime::clear_ecu_fault() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    laboratory_.clear_ecu_fault();
}

void PipelineRuntime::set_storage_available(bool available) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    storage_.set_available(available);
    scc_.set_degraded(!available);
}

void PipelineRuntime::disconnect_live() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    processing_.disconnect_live();
}

void PipelineRuntime::tick_if_running() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (scc_.run_state() != RunState::Running || laboratory_.paused()) {
        return;
    }
    laboratory_.step();
    drain_pipeline();
}

std::vector<TelemetryRecord> PipelineRuntime::query_current_run() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    storage_.flush();
    return storage_.query_range(scc_.run_id(), "0", "18446744073709551615");
}

std::vector<TelemetryRecord> PipelineRuntime::query_run(const std::string& run_id,
                                                       const std::string& start_time_ns,
                                                       const std::string& end_time_ns) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    storage_.flush();
    return storage_.query_range(run_id, start_time_ns, end_time_ns);
}

std::string PipelineRuntime::health_json() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const auto health = storage_.health();
    std::ostringstream out;
    out << "{\"run_state\":\"" << to_string(scc_.run_state()) << "\","
        << "\"node_state\":\"" << to_string(scc_.node_state()) << "\","
        << "\"storage_available\":" << (health.available ? "true" : "false") << "}";
    return out.str();
}

std::string PipelineRuntime::snapshot_json() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const auto plant = laboratory_.plant().read_snapshot();
    const auto& ecu = laboratory_.ecu();
    const auto health = storage_.health();
    std::ostringstream out;
    out << '{'
        << "\"schema_version\":1,"
        << "\"provenance\":\"simulated\","
        << "\"run_id\":\"" << json_escape(scc_.run_id()) << "\","
        << "\"run_state\":\"" << to_string(scc_.run_state()) << "\","
        << "\"node_state\":\"" << to_string(scc_.node_state()) << "\","
        << "\"simulation_time_ns\":\"" << laboratory_.clock().now_ns() << "\","
        << "\"plant\":{"
        << "\"engine_rpm\":" << plant.engine_rpm << ','
        << "\"coolant_temperature_c\":" << plant.coolant_temperature_c << ','
        << "\"engine_load_percent\":" << plant.engine_load_percent << ','
        << "\"vehicle_speed_kph\":" << plant.vehicle_speed_kph << ','
        << "\"fuel_level_percent\":" << plant.fuel_level_percent << ','
        << "\"battery_voltage_v\":" << plant.battery_voltage_v << ','
        << "\"hydraulic_pressure_bar\":" << plant.hydraulic_pressure_bar << ','
        << "\"engine_running\":" << (plant.engine_running ? "true" : "false") << ','
        << "\"cooling_loss\":" << (plant.cooling_loss ? "true" : "false")
        << "},"
        << "\"engine_ecu\":{"
        << "\"state\":\"" << state_name(ecu.state()) << "\","
        << "\"fault\":\"" << fault_name(ecu.fault()) << "\","
        << "\"fault_latched\":" << (ecu.fault_latched() ? "true" : "false") << ','
        << "\"sequence\":" << ecu.sequence() << ','
        << "\"control_steps\":" << ecu.control_steps() << ','
        << "\"task_model\":\"cooperative-simulation\""
        << "},"
        << "\"tasks\":["
        << "{\"name\":\"Engine Control\",\"period_ms\":10,\"model\":\"cooperative\"},"
        << "{\"name\":\"Sensor Read\",\"period_ms\":20,\"model\":\"cooperative\"},"
        << "{\"name\":\"CAN Tx\",\"period_ms\":100,\"model\":\"cooperative\"},"
        << "{\"name\":\"Diagnostics\",\"period_ms\":1000,\"model\":\"cooperative\"}"
        << "],"
        << "\"storage\":{"
        << "\"available\":" << (health.available ? "true" : "false") << ','
        << "\"backend\":\"" << json_escape(health.backend) << "\","
        << "\"queued\":" << health.queued << ','
        << "\"dropped\":" << health.dropped
        << "},"
        << "\"ingest\":{"
        << "\"accepted\":" << ingest_.accepted() << ','
        << "\"rejected\":" << ingest_.rejected() << ','
        << "\"dropped\":" << ingest_.dropped() << ','
        << "\"queue_depth\":" << ingest_.queue_depth()
        << "},"
        << "\"frames\":[";
    for (std::size_t i = 0; i < recent_frames_.size(); ++i) {
        const auto decoded = decode_engine_ecu_frame(recent_frames_[i]);
        if (i != 0) {
            out << ',';
        }
        out << '{'
            << "\"id\":\"0x100\","
            << "\"payload_hex\":\"" << hex_payload(recent_frames_[i]) << "\","
            << "\"quality\":\"" << (decoded.quality == DecodeQuality::Good ? "good" : "invalid") << "\","
            << "\"rpm\":" << decoded.signals.rpm << ','
            << "\"coolant_temperature_c\":"
            << (static_cast<double>(decoded.signals.temperature_centi_deg_c) / 100.0) << ','
            << "\"sequence\":" << decoded.signals.sequence << ','
            << "\"state\":\"" << state_name(decoded.signals.state) << "\""
            << '}';
    }
    out << "]}";
    return out.str();
}

}  // namespace vtel
