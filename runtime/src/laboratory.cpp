#include "vtel/laboratory.hpp"

namespace vtel {

Laboratory::Laboratory() : ecu_(hal_) {
    reset(1);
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
    hal_.attach_bus(nullptr);
    bus_ = VirtualCanBus{};
    hal_.reset_local_state();
    hal_.attach_bus(&bus_);
    ecu_.reset();
    analyzer_connected_ = false;
    analyzer_id_ = 0;
    pipeline_connected_ = false;
    pipeline_id_ = 0;
    subscribe_analyzer();
    subscribe_pipeline();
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

VirtualCanBus::SubscriberId Laboratory::subscribe_pipeline() {
    if (pipeline_connected_) {
        bus_.unsubscribe(pipeline_id_);
    }
    pipeline_id_ = bus_.subscribe(kEngineEcuFrameId);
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

void Laboratory::record_trace() {
    LaboratoryTraceSample sample;
    sample.simulation_time_ns = clock_.now_ns();
    sample.plant = plant_.read_snapshot();
    sample.ecu_state = ecu_.state();
    sample.ecu_fault = ecu_.fault();
    sample.control_steps = ecu_.control_steps();
    trace_.push_back(sample);
}

void Laboratory::step() {
    if (paused_) {
        return;
    }

    latch_pending_inputs();
    plant_.step(clock_.step_ns());

    const PlantSnapshot snapshot = plant_.read_snapshot();
    hal_.sample_temperature(snapshot.coolant_temperature_c);
    hal_.sample_rpm(snapshot.engine_rpm);

    if (clock_.task_due(EngineEcu::kAcquirePeriodNs)) {
        ecu_.acquire_sensors();
    }
    if (clock_.task_due(EngineEcu::kControlPeriodNs)) {
        ecu_.run_control();
    }
    if (clock_.task_due(EngineEcu::kCanPeriodNs)) {
        ecu_.publish_can();
    }
    if (clock_.task_due(EngineEcu::kDiagnosticsPeriodNs)) {
        ecu_.run_diagnostics();
    }

    plant_.apply_actuators(hal_.cooling_pwm_permille(), hal_.throttle_pwm_permille());
    hal_.flush_tx();
    clock_.advance();
    record_trace();
}

void Laboratory::step_n(int count) {
    for (int i = 0; i < count; ++i) {
        step();
    }
}

}  // namespace vtel
