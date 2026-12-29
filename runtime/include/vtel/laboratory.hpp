#pragma once

#include "vtel/engine_ecu.hpp"
#include "vtel/freertos_engine_target.hpp"
#include "vtel/hal_context.hpp"
#include "vtel/hydraulic_ecu.hpp"
#include "vtel/isobus.hpp"
#include "vtel/plant.hpp"
#include "vtel/simulation_clock.hpp"
#include "vtel/transmission_ecu.hpp"
#include "vtel/uds.hpp"
#include "vtel/vehicle_control_unit.hpp"
#include "vtel/virtual_can_bus.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace vtel {

struct LaboratoryTraceSample {
    std::uint64_t simulation_time_ns = 0;
    PlantSnapshot plant{};
    EngineStateId ecu_state = EngineStateId::Initializing;
    EngineFaultCode ecu_fault = EngineFaultCode::None;
    std::uint64_t control_steps = 0;
};

class Laboratory {
public:
    Laboratory();

    void reset(std::uint64_t seed);
    void pause();
    void resume();
    bool paused() const { return paused_; }

    void engine_start();
    void engine_stop();
    void set_throttle_percent(double throttle_percent);
    void set_load_percent(double load_percent);
    void inject_cooling_loss();
    void clear_cooling_loss();
    void clear_ecu_fault();
    void reset_ecu();
    bool inject_diagnostic_request(const CanFrame& request);

    void step();
    void step_n(int count);

    const SimulationClock& clock() const { return clock_; }
    const Plant& plant() const { return plant_; }
    const EngineEcu& ecu() const { return ecu_; }
    const TransmissionEcu& transmission() const { return transmission_; }
    const HydraulicEcu& hydraulic() const { return hydraulic_; }
    const VehicleControlUnit& vcu() const { return vcu_; }
    const IsobusLearningNode& isobus() const { return isobus_; }
    VirtualCanBus& bus() { return bus_; }
    HalContext& hal() { return engine_hal_; }
    std::vector<FirmwareTaskObservation> firmware_tasks() const;
    std::vector<HostTaskTrace> firmware_host_traces() const;

    VirtualCanBus::SubscriberId subscribe_analyzer();
    VirtualCanBus::SubscriberId subscribe_pipeline();
    void disconnect_analyzer();
    std::optional<CanFrame> receive_analyzer();
    std::optional<CanFrame> receive_pipeline();
    std::uint64_t analyzer_drops() const;
    std::size_t analyzer_queue_depth() const;
    bool analyzer_connected() const { return analyzer_connected_; }

    const std::vector<LaboratoryTraceSample>& trace() const { return trace_; }

private:
    void record_trace();
    void latch_pending_inputs();
    void attach_hardware();
    void sample_sensors(const PlantSnapshot& snapshot);
    void latch_actuators();

    SimulationClock clock_{};
    Plant plant_{};
    VirtualCanBus bus_{};
    HalContext engine_hal_{HalProfile::Engine};
    HalContext transmission_hal_{HalProfile::Transmission};
    HalContext hydraulic_hal_{HalProfile::Hydraulic};
    HalContext vcu_hal_{HalProfile::VehicleControl};
    EngineEcu ecu_;
    TransmissionEcu transmission_;
    HydraulicEcu hydraulic_;
    VehicleControlUnit vcu_;
    IsobusLearningNode isobus_;
    VirtualCanBus::SubscriberId analyzer_id_ = 0;
    VirtualCanBus::SubscriberId pipeline_id_ = 0;
    bool analyzer_connected_ = false;
    bool pipeline_connected_ = false;
    bool paused_ = false;
    bool pending_engine_start_ = false;
    bool pending_engine_stop_ = false;
    bool pending_cooling_loss_ = false;
    bool pending_cooling_restore_ = false;
    std::optional<double> pending_load_percent_;
    std::vector<LaboratoryTraceSample> trace_;
};

}  // namespace vtel
