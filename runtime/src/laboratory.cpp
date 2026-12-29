#include "vtel/laboratory.hpp"

namespace vtel {

Laboratory::Laboratory()
    : ecu_(engine_hal_),
      transmission_(transmission_hal_),
      hydraulic_(hydraulic_hal_),
      vcu_(vcu_hal_) {
    reset(1);
}

void Laboratory::attach_hardware() {
    engine_hal_.attach_bus(nullptr);
    transmission_hal_.attach_bus(nullptr);
    hydraulic_hal_.attach_bus(nullptr);
    vcu_hal_.attach_bus(nullptr);
    engine_hal_.reset_local_state();
    transmission_hal_.reset_local_state();
    hydraulic_hal_.reset_local_state();
    vcu_hal_.reset_local_state();
    engine_hal_.attach_bus(&bus_, std::nullopt);
    transmission_hal_.attach_bus(&bus_, kTransmissionEcuFrameId);
    hydraulic_hal_.attach_bus(&bus_, kHydraulicEcuFrameId);
    vcu_hal_.attach_bus(&bus_, std::nullopt);
}

void Laboratory::reset(std::uint64_t seed) {
    paused_ = false;
    pending_engine_start_ = false;
    pending_engine_stop_ = false;
    pending_cooling_loss_ = false;
    pending_cooling_restore_ = false;
    pending_load_percent_.reset();
    clock_.reset();
    plant_.reset(seed);
    bus_ = VirtualCanBus{};
    attach_hardware();
    ecu_.reset();
    transmission_.reset();
    hydraulic_.reset();
    vcu_.reset();
    isobus_.reset();
    FreertosEngineTarget::instance().bind(&ecu_);
    analyzer_connected_ = false;
    analyzer_id_ = 0;
    pipeline_connected_ = false;
    pipeline_id_ = 0;
    subscribe_analyzer();
    subscribe_pipeline();
    bus_.send(encode_address_claim(kJ1939EngineAddress, educational_engine_name()));
    bus_.send(isobus_.claim_frame());
    isobus_.mark_claimed();
    trace_.clear();
    record_trace();
}

void Laboratory::pause() {
    paused_ = true;
}

void Laboratory::resume() {
    paused_ = false;
}

void Laboratory::engine_start() {
    pending_engine_start_ = true;
    ecu_.queue_command(EcuCommand::Start);
}

void Laboratory::engine_stop() {
    pending_engine_stop_ = true;
    ecu_.queue_command(EcuCommand::Stop);
}

void Laboratory::set_throttle_percent(double throttle_percent) {
    ecu_.set_throttle_percent(throttle_percent);
}

void Laboratory::set_load_percent(double load_percent) {
    pending_load_percent_ = load_percent;
}

void Laboratory::inject_cooling_loss() {
    pending_cooling_loss_ = true;
}

void Laboratory::clear_cooling_loss() {
    pending_cooling_restore_ = true;
}

void Laboratory::clear_ecu_fault() {
    ecu_.queue_command(EcuCommand::ClearFault);
}

void Laboratory::reset_ecu() {
    ecu_.queue_command(EcuCommand::Reset);
}

bool Laboratory::inject_diagnostic_request(const CanFrame& request) {
    return bus_.send(request);
}

VirtualCanBus::SubscriberId Laboratory::subscribe_pipeline() {
    if (pipeline_connected_) {
        bus_.unsubscribe(pipeline_id_);
    }
    pipeline_id_ = bus_.subscribe(std::nullopt);
    pipeline_connected_ = true;
    return pipeline_id_;
}

std::optional<CanFrame> Laboratory::receive_pipeline() {
    if (!pipeline_connected_) {
        return std::nullopt;
    }
    return bus_.receive(pipeline_id_);
}

VirtualCanBus::SubscriberId Laboratory::subscribe_analyzer() {
    if (analyzer_connected_) {
        bus_.unsubscribe(analyzer_id_);
    }
    analyzer_id_ = bus_.subscribe(kEngineEcuFrameId);
    analyzer_connected_ = true;
    return analyzer_id_;
}

void Laboratory::disconnect_analyzer() {
    if (analyzer_connected_) {
        bus_.unsubscribe(analyzer_id_);
        analyzer_connected_ = false;
    }
}

std::optional<CanFrame> Laboratory::receive_analyzer() {
    if (!analyzer_connected_) {
        return std::nullopt;
    }
    return bus_.receive(analyzer_id_);
}

std::uint64_t Laboratory::analyzer_drops() const {
    return analyzer_connected_ ? bus_.drop_count(analyzer_id_) : 0;
}

std::size_t Laboratory::analyzer_queue_depth() const {
    return analyzer_connected_ ? bus_.queue_depth(analyzer_id_) : 0;
}

void Laboratory::latch_pending_inputs() {
    if (pending_engine_start_) {
        plant_.set_engine_running(true);
        pending_engine_start_ = false;
    }
    if (pending_engine_stop_) {
        plant_.set_engine_running(false);
        pending_engine_stop_ = false;
    }
    if (pending_load_percent_.has_value()) {
        plant_.set_load_percent(pending_load_percent_.value());
        pending_load_percent_.reset();
    }
    if (pending_cooling_loss_) {
        plant_.inject_fault(PlantFault::CoolingLoss);
        pending_cooling_loss_ = false;
    }
    if (pending_cooling_restore_) {
        plant_.clear_fault(PlantFault::CoolingLoss);
        pending_cooling_restore_ = false;
    }
}

void Laboratory::sample_sensors(const PlantSnapshot& snapshot) {
    engine_hal_.sample_temperature(snapshot.coolant_temperature_c);
    engine_hal_.sample_rpm(snapshot.engine_rpm);
    transmission_hal_.sample_rpm(snapshot.engine_rpm);
    transmission_hal_.sample_speed(snapshot.vehicle_speed_kph);
    hydraulic_hal_.sample_pressure(snapshot.hydraulic_pressure_bar);
    hydraulic_hal_.sample_engine_running(snapshot.engine_running);
    vcu_hal_.sample_rpm(snapshot.engine_rpm);
    vcu_hal_.sample_engine_running(snapshot.engine_running);
}

void Laboratory::latch_actuators() {
    plant_.apply_actuators(engine_hal_.cooling_pwm_permille(), engine_hal_.throttle_pwm_permille());
    plant_.apply_transmission_gear(transmission_hal_.commanded_gear());
    plant_.apply_hydraulic_valve(hydraulic_hal_.valve_pwm_permille());
    engine_hal_.flush_tx();
    transmission_hal_.flush_tx();
    hydraulic_hal_.flush_tx();
    vcu_hal_.flush_tx();
}

void Laboratory::record_trace() {
    LaboratoryTraceSample sample;
    sample.simulation_time_ns = clock_.now_ns();
    sample.plant = plant_.read_snapshot();
    sample.ecu_state = ecu_.state();
    sample.ecu_fault = ecu_.fault();
    sample.control_steps = ecu_.control_steps();
    trace_.push_back(sample);
}

std::vector<FirmwareTaskObservation> Laboratory::firmware_tasks() const {
    auto tasks = FreertosEngineTarget::instance().observations();
    FirmwareTaskObservation transmission;
    transmission.name = "Transmission Control";
    transmission.ecu = "transmission-ecu";
    transmission.period_ms = 20;
    transmission.priority = 0;
    transmission.run_count = transmission_.control_steps();
    transmission.state = "Ready";
    transmission.model = "cooperative-simulation";
    tasks.push_back(transmission);

    FirmwareTaskObservation hydraulic;
    hydraulic.name = "Hydraulic Control";
    hydraulic.ecu = "hydraulic-ecu";
    hydraulic.period_ms = 20;
    hydraulic.priority = 0;
    hydraulic.run_count = hydraulic_.control_steps();
    hydraulic.state = "Ready";
    hydraulic.model = "cooperative-simulation";
    tasks.push_back(hydraulic);

    FirmwareTaskObservation vcu;
    vcu.name = "VCU Coordination";
    vcu.ecu = "vehicle-control-unit";
    vcu.period_ms = 50;
    vcu.priority = 0;
    vcu.run_count = vcu_.control_steps();
    vcu.state = "Ready";
    vcu.model = "cooperative-simulation";
    tasks.push_back(vcu);
    return tasks;
}

std::vector<HostTaskTrace> Laboratory::firmware_host_traces() const {
    return FreertosEngineTarget::instance().host_traces();
}

void Laboratory::step() {
    if (paused_) {
        return;
    }

    latch_pending_inputs();
    plant_.step(clock_.step_ns());

    const PlantSnapshot snapshot = plant_.read_snapshot();
    sample_sensors(snapshot);

    FreertosEngineTarget::instance().bind(&ecu_);
    FreertosEngineTarget::instance().run_due_tasks(clock_.task_due(EngineEcu::kAcquirePeriodNs),
                                                   clock_.task_due(EngineEcu::kControlPeriodNs),
                                                   clock_.task_due(EngineEcu::kCanPeriodNs),
                                                   clock_.task_due(EngineEcu::kDiagnosticsPeriodNs));

    if (clock_.task_due(TransmissionEcu::kControlPeriodNs)) {
        transmission_.run_control();
    }
    if (clock_.task_due(HydraulicEcu::kControlPeriodNs)) {
        hydraulic_.run_control();
    }
    if (clock_.task_due(VehicleControlUnit::kControlPeriodNs)) {
        vcu_.run_control();
    }
    if (clock_.task_due(TransmissionEcu::kCanPeriodNs)) {
        transmission_.publish_can();
    }
    if (clock_.task_due(HydraulicEcu::kCanPeriodNs)) {
        hydraulic_.publish_can();
    }
    if (clock_.task_due(VehicleControlUnit::kCanPeriodNs)) {
        vcu_.publish_can();
        bus_.send(isobus_.publish_status(snapshot.engine_running, snapshot.hydraulic_pressure_bar,
                                         snapshot.vehicle_speed_kph));
    }

    ecu_.poll_diagnostic_requests();
    latch_actuators();
    clock_.advance();
    record_trace();
}

void Laboratory::step_n(int count) {
    for (int i = 0; i < count; ++i) {
        step();
    }
}

}  // namespace vtel
