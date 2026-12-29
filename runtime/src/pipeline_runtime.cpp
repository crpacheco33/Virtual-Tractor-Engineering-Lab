#include "vtel/pipeline_runtime.hpp"

#include "vtel/can_frame.hpp"
#include "vtel/isobus.hpp"
#include "vtel/j1939.hpp"
#include "vtel/json_util.hpp"
#include "vtel/node_supervisor.hpp"
#include "vtel/protocol_frames.hpp"
#include "vtel/spdk_capability.hpp"
#include "vtel/realtime_lab.hpp"
#include "vtel/socketcan_adapter.hpp"
#include "vtel/uds.hpp"

#include <chrono>
#include <mutex>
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

std::string hex_id(std::uint32_t frame_id, FrameFormat format) {
    static constexpr char kHex[] = "0123456789abcdef";
    const int digits = format == FrameFormat::Extended ? 8 : 3;
    std::string out = "0x";
    out.append(static_cast<std::size_t>(digits), '0');
    for (int i = 0; i < digits; ++i) {
        const auto shift = static_cast<unsigned>((digits - 1 - i) * 4);
        out[static_cast<std::size_t>(i) + 2] = kHex[(frame_id >> shift) & 0x0Fu];
    }
    return out;
}

NodeState node_state_from_text(const std::string& text) {
    if (text == "STARTING") {
        return NodeState::Starting;
    }
    if (text == "READY") {
        return NodeState::Ready;
    }
    if (text == "RUNNING") {
        return NodeState::Running;
    }
    if (text == "DEGRADED") {
        return NodeState::Degraded;
    }
    if (text == "STOPPING") {
        return NodeState::Stopping;
    }
    if (text == "STOPPED") {
        return NodeState::Stopped;
    }
    if (text == "FAILED") {
        return NodeState::Failed;
    }
    return NodeState::Created;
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

PipelineRuntime::~PipelineRuntime() {
    stop_distributed();
    realtime_controller_.shutdown();
}

bool PipelineRuntime::open() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return storage_.open();
}

bool PipelineRuntime::start_distributed() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    stop_distributed();
    supervisor_ = std::make_unique<NodeSupervisor>();
    supervisor_->set_benchmark_json(run_sqlite_benchmark_json());
    if (!supervisor_->start(storage_.path())) {
        supervisor_.reset();
        distributed_ = false;
        return false;
    }
    storage_.close();
    distributed_ = true;
    return true;
}

void PipelineRuntime::stop_distributed() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (supervisor_) {
        supervisor_->stop();
        supervisor_.reset();
    }
    if (distributed_) {
        storage_.open();
    }
    distributed_ = false;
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
        if (distributed_ && supervisor_) {
            supervisor_->offer_frame(scc_.run_id(),
                                     laboratory_frame_source_id(*frame),
                                     *frame,
                                     laboratory_.clock().now_ns(),
                                     host_monotonic_ns());
            continue;
        }
        ingest_.ingest(*frame,
                       scc_.run_id(),
                       laboratory_frame_source_id(*frame),
                       laboratory_.clock().now_ns(),
                       host_monotonic_ns());
    }
    if (distributed_ && supervisor_) {
        distribution_ = supervisor_->snapshot();
        bool degraded = !distribution_.storage.available;
        for (const auto& node : distribution_.nodes) {
            scc_.observe_node(node.id,
                              node_state_from_text(node.state),
                              node.heartbeat_age_ms,
                              node.restart_count);
            if (node.state == "FAILED" || node.state == "DEGRADED") {
                degraded = true;
            }
        }
        scc_.set_degraded(degraded);
        return;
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
    if (distributed_ && supervisor_) {
        supervisor_->flush_storage();
    } else {
        storage_.flush();
    }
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

CommandAck PipelineRuntime::diagnostic_read_dtc(const std::string& request_id) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!laboratory_.inject_diagnostic_request(make_uds_read_dtc_request())) {
        return CommandAck{request_id, false, "diagnostic request rejected"};
    }
    return CommandAck{request_id, true, "read dtc requested"};
}

CommandAck PipelineRuntime::diagnostic_read_rpm(const std::string& request_id) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!laboratory_.inject_diagnostic_request(make_uds_read_did_request(kUdsDidEngineRpm))) {
        return CommandAck{request_id, false, "diagnostic request rejected"};
    }
    return CommandAck{request_id, true, "read rpm requested"};
}

CommandAck PipelineRuntime::diagnostic_clear(const std::string& request_id) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!laboratory_.inject_diagnostic_request(make_uds_clear_dtc_request())) {
        return CommandAck{request_id, false, "diagnostic request rejected"};
    }
    return CommandAck{request_id, true, "clear dtc requested"};
}

CommandAck PipelineRuntime::run_realtime_experiment(const std::string& request_id) {
    return run_realtime_experiment(request_id, ExperimentRequest{});
}

CommandAck PipelineRuntime::run_realtime_experiment(const std::string& request_id, const ExperimentRequest& request) {
    std::string error;
    if (!realtime_controller_.start(request, error)) {
        return CommandAck{request_id, false, error};
    }
    return CommandAck{request_id, true, "realtime experiment started"};
}

std::string PipelineRuntime::realtime_export_json() {
    return vtel::realtime_export_json(realtime_controller_.report());
}

void PipelineRuntime::set_storage_available(bool available) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (distributed_ && supervisor_) {
        supervisor_->set_storage_available(available);
    } else {
        storage_.set_available(available);
    }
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
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (distributed_ && supervisor_) {
        NodeSupervisor* supervisor = supervisor_.get();
        const std::string run_id = scc_.run_id();
        lock.unlock();
        supervisor->flush_storage();
        return supervisor->query_run(run_id, "0", "18446744073709551615");
    }
    storage_.flush();
    return storage_.query_range(scc_.run_id(), "0", "18446744073709551615");
}

std::vector<TelemetryRecord> PipelineRuntime::query_run(const std::string& run_id,
                                                       const std::string& start_time_ns,
                                                       const std::string& end_time_ns,
                                                       std::size_t limit) {
    std::unique_lock<std::recursive_mutex> lock(mutex_);
    if (distributed_ && supervisor_) {
        NodeSupervisor* supervisor = supervisor_.get();
        lock.unlock();
        supervisor->flush_storage();
        return supervisor->query_run(run_id, start_time_ns, end_time_ns, limit);
    }
    storage_.flush();
    return storage_.query_range(run_id, start_time_ns, end_time_ns, limit);
}

std::string PipelineRuntime::health_json() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    StorageHealth health = storage_.health();
    if (distributed_ && supervisor_) {
        distribution_ = supervisor_->snapshot();
        health = distribution_.storage;
    }
    std::ostringstream out;
    out << "{\"run_state\":\"" << to_string(scc_.run_state()) << "\","
        << "\"node_state\":\"" << to_string(scc_.node_state()) << "\","
        << "\"storage_available\":" << (health.available ? "true" : "false") << ","
        << "\"pipeline_mode\":\"" << (distributed_ ? "supervised-processes" : "in-process") << "\"}";
    return out.str();
}

std::string PipelineRuntime::snapshot_json() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const auto plant = laboratory_.plant().read_snapshot();
    const auto& ecu = laboratory_.ecu();
    StorageHealth health = storage_.health();
    std::uint64_t ingest_accepted = ingest_.accepted();
    std::uint64_t ingest_rejected = ingest_.rejected();
    std::uint64_t ingest_dropped = ingest_.dropped();
    std::size_t ingest_depth = ingest_.queue_depth();
    DistributionSnapshot distribution;
    distribution.capability = probe_spdk_capability();
    distribution.mode = "in-process";
    if (distributed_ && supervisor_) {
        distribution = supervisor_->snapshot();
        health = distribution.storage;
        ingest_accepted = distribution.ingest_accepted;
        ingest_rejected = distribution.ingest_rejected;
        ingest_dropped = distribution.ingest_dropped;
        ingest_depth = static_cast<std::size_t>(distribution.ingest_queue_depth);
        distribution_ = distribution;
    }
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
        << "\"cooling_loss\":" << (plant.cooling_loss ? "true" : "false") << ','
        << "\"gear\":" << static_cast<unsigned>(plant.gear) << ','
        << "\"hydraulic_valve_permille\":" << plant.hydraulic_valve_permille
        << "},"
        << "\"engine_ecu\":{"
        << "\"state\":\"" << state_name(ecu.state()) << "\","
        << "\"fault\":\"" << fault_name(ecu.fault()) << "\","
        << "\"fault_latched\":" << (ecu.fault_latched() ? "true" : "false") << ','
        << "\"sequence\":" << ecu.sequence() << ','
        << "\"control_steps\":" << ecu.control_steps() << ','
        << "\"task_model\":\"freertos-posix-host\""
        << "},"
        << "\"transmission_ecu\":{"
        << "\"state\":\"" << state_name(laboratory_.transmission().state()) << "\","
        << "\"gear\":" << static_cast<unsigned>(laboratory_.transmission().gear()) << ','
        << "\"sequence\":" << laboratory_.transmission().sequence() << ','
        << "\"control_steps\":" << laboratory_.transmission().control_steps() << ','
        << "\"task_model\":\"cooperative-simulation\""
        << "},"
        << "\"hydraulic_ecu\":{"
        << "\"state\":\"" << state_name(laboratory_.hydraulic().state()) << "\","
        << "\"fault\":\"" << fault_name(laboratory_.hydraulic().fault()) << "\","
        << "\"valve_permille\":" << laboratory_.hydraulic().valve_permille() << ','
        << "\"sequence\":" << laboratory_.hydraulic().sequence() << ','
        << "\"control_steps\":" << laboratory_.hydraulic().control_steps() << ','
        << "\"task_model\":\"cooperative-simulation\""
        << "},"
        << "\"vehicle_control_unit\":{"
        << "\"state\":\"" << state_name(laboratory_.vcu().state()) << "\","
        << "\"engine_state\":\"" << state_name(laboratory_.vcu().engine_state()) << "\","
        << "\"gear\":" << static_cast<unsigned>(laboratory_.vcu().gear()) << ','
        << "\"sequence\":" << laboratory_.vcu().sequence() << ','
        << "\"control_steps\":" << laboratory_.vcu().control_steps() << ','
        << "\"task_model\":\"cooperative-simulation\""
        << "},"
        << "\"firmware\":{"
        << "\"engine_target\":\"" << FreertosEngineTarget::instance().target_name() << "\","
        << "\"qemu_cortex_m\":\"skipped\","
        << "\"qemu_reason\":\"qemu-system-arm and arm-none-eabi-gcc are not available on this host\""
        << "},";
    const SocketCanCapability socketcan = probe_socketcan("vcan0");
    out << "\"protocols\":{"
        << "\"educational_can\":\"active\","
        << "\"j1939_subset\":\"educational\","
        << "\"uds\":\"educational-single-frame\","
        << "\"isobus\":\"learning-scenario\","
        << "\"socketcan\":{"
        << "\"available\":" << (socketcan.available ? "true" : "false") << ','
        << "\"interface\":\"" << json_escape(socketcan.interface_name) << "\","
        << "\"reason\":\"" << json_escape(socketcan.reason) << "\""
        << "}},"
        << "\"diagnostics\":{"
        << "\"session\":" << static_cast<unsigned>(laboratory_.ecu().diagnostic_session()) << ','
        << "\"summary\":\"" << json_escape(laboratory_.ecu().last_diagnostic_summary()) << "\","
        << "\"isobus_claimed\":" << (laboratory_.isobus().claimed() ? "true" : "false")
        << "},";
    const RealtimeLabReport realtime = realtime_controller_.report();
    out << "\"realtime\":" << realtime_report_json(realtime) << ',';
    out << "\"freertos_host_traces\":[";
    const auto traces = laboratory_.firmware_host_traces();
    for (std::size_t i = 0; i < traces.size(); ++i) {
        if (i != 0) {
            out << ',';
        }
        out << "{\"name\":\"" << json_escape(traces[i].name) << "\","
            << "\"duration_ns\":" << traces[i].duration_ns << ','
            << "\"period_ms\":" << traces[i].period_ms << ','
            << "\"host_period_overrun\":" << (traces[i].host_period_overrun ? "true" : "false") << ','
            << "\"provenance\":\"native_observed\","
            << "\"clock_domain\":\"host_monotonic\"}";
    }
    out << "],";
    out << "\"tasks\":[";
    const auto tasks = laboratory_.firmware_tasks();
    for (std::size_t i = 0; i < tasks.size(); ++i) {
        if (i != 0) {
            out << ',';
        }
        out << "{\"name\":\"" << json_escape(tasks[i].name) << "\","
            << "\"ecu\":\"" << json_escape(tasks[i].ecu) << "\","
            << "\"period_ms\":" << tasks[i].period_ms << ','
            << "\"priority\":" << tasks[i].priority << ','
            << "\"run_count\":" << tasks[i].run_count << ','
            << "\"state\":\"" << json_escape(tasks[i].state) << "\","
            << "\"model\":\"" << json_escape(tasks[i].model) << "\"}";
    }
    out << "],"
        << "\"storage\":{"
        << "\"available\":" << (health.available ? "true" : "false") << ','
        << "\"backend\":\"" << json_escape(health.backend) << "\","
        << "\"queued\":" << health.queued << ','
        << "\"dropped\":" << health.dropped
        << "},"
        << "\"ingest\":{"
        << "\"accepted\":" << ingest_accepted << ','
        << "\"rejected\":" << ingest_rejected << ','
        << "\"dropped\":" << ingest_dropped << ','
        << "\"queue_depth\":" << ingest_depth
        << "},"
        << "\"distribution\":" << distribution_snapshot_json(distribution) << ','
        << "\"frames\":[";
    for (std::size_t i = 0; i < recent_frames_.size(); ++i) {
        const CanFrame& frame = recent_frames_[i];
        if (i != 0) {
            out << ',';
        }
        out << '{'
            << "\"id\":\"" << hex_id(frame.id, frame.format) << "\","
            << "\"format\":\"" << (frame.format == FrameFormat::Extended ? "extended" : "standard") << "\","
            << "\"payload_hex\":\"" << hex_payload(frame) << "\",";
        if (frame.id == kEngineEcuFrameId) {
            const auto decoded = decode_engine_ecu_frame(frame);
            out << "\"quality\":\"" << (decoded.quality == DecodeQuality::Good ? "good" : "invalid") << "\","
                << "\"rpm\":" << decoded.signals.rpm << ','
                << "\"coolant_temperature_c\":"
                << (static_cast<double>(decoded.signals.temperature_centi_deg_c) / 100.0) << ','
                << "\"sequence\":" << decoded.signals.sequence << ','
                << "\"state\":\"" << state_name(decoded.signals.state) << "\","
                << "\"summary\":\"engine rpm/temperature\"";
        } else if (frame.id == kTransmissionEcuFrameId) {
            const auto decoded = decode_transmission_ecu_frame(frame);
            out << "\"quality\":\"" << (decoded.quality == DecodeQuality::Good ? "good" : "invalid") << "\","
                << "\"rpm\":" << decoded.signals.rpm << ','
                << "\"coolant_temperature_c\":0,"
                << "\"sequence\":" << decoded.signals.sequence << ','
                << "\"state\":\"" << state_name(decoded.signals.state) << "\","
                << "\"summary\":\"gear " << static_cast<unsigned>(decoded.signals.gear) << "\"";
        } else if (frame.id == kHydraulicEcuFrameId) {
            const auto decoded = decode_hydraulic_ecu_frame(frame);
            out << "\"quality\":\"" << (decoded.quality == DecodeQuality::Good ? "good" : "invalid") << "\","
                << "\"rpm\":0,"
                << "\"coolant_temperature_c\":0,"
                << "\"sequence\":" << decoded.signals.sequence << ','
                << "\"state\":\"" << state_name(decoded.signals.state) << "\","
                << "\"summary\":\"pressure "
                << (static_cast<double>(decoded.signals.pressure_centi_bar) / 100.0) << " bar\"";
        } else if (frame.id == kVehicleControlFrameId) {
            const auto decoded = decode_vehicle_control_frame(frame);
            out << "\"quality\":\"" << (decoded.quality == DecodeQuality::Good ? "good" : "invalid") << "\","
                << "\"rpm\":0,"
                << "\"coolant_temperature_c\":0,"
                << "\"sequence\":" << decoded.signals.sequence << ','
                << "\"state\":\"" << state_name(decoded.signals.state) << "\","
                << "\"summary\":\"vcu gear " << static_cast<unsigned>(decoded.signals.gear) << "\"";
        } else if (j1939_frame_is_valid(frame)) {
            const auto decoded = decode_j1939_frame(frame);
            const unsigned rpm = decoded.id.pgn == kJ1939PgnEngineStatus
                                     ? decoded.engine.rpm
                                     : (decoded.id.pgn == kJ1939PgnTransmissionStatus ? decoded.transmission.rpm : 0);
            const double temperature =
                decoded.id.pgn == kJ1939PgnEngineStatus
                    ? static_cast<double>(decoded.engine.temperature_centi_deg_c) / 100.0
                    : 0.0;
            const unsigned sequence = decoded.id.pgn == kJ1939PgnEngineStatus
                                          ? decoded.engine.sequence
                                          : (decoded.id.pgn == kJ1939PgnTransmissionStatus
                                                 ? decoded.transmission.sequence
                                                 : (decoded.id.pgn == kJ1939PgnHydraulicStatus
                                                        ? decoded.hydraulic.sequence
                                                        : decoded.vehicle.sequence));
            out << "\"quality\":\"good\","
                << "\"rpm\":" << rpm << ','
                << "\"coolant_temperature_c\":" << temperature << ','
                << "\"sequence\":" << sequence << ','
                << "\"state\":\"J1939\","
                << "\"summary\":\"" << json_escape(describe_laboratory_frame(frame)) << "\"";
        } else {
            const bool accepted = laboratory_frame_is_accepted(frame);
            unsigned sequence = 0;
            if (isobus_frame_is_valid(frame)) {
                sequence = decode_isobus_frame(frame).implement.sequence;
            }
            out << "\"quality\":\"" << (accepted ? "good" : "invalid") << "\","
                << "\"rpm\":0,"
                << "\"coolant_temperature_c\":0,"
                << "\"sequence\":" << sequence << ','
                << "\"state\":\"" << (uds_frame_is_valid(frame) ? "UDS" : "ISOBUS") << "\","
                << "\"summary\":\"" << json_escape(describe_laboratory_frame(frame)) << "\"";
        }
        out << '}';
    }
    out << "]}";
    return out.str();
}

}  // namespace vtel
