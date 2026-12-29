#include "vtel/freertos_engine_target.hpp"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <pthread.h>
#include <stdexcept>
#include <thread>
#include <time.h>
#include <vector>

namespace vtel {
namespace {

enum class EngineJob : std::uint8_t {
    Acquire = 0,
    Control = 1,
    Can = 2,
    Diagnostics = 3
};

struct EngineTaskSlot {
    const char* name = "";
    UBaseType_t priority = 1;
    std::uint32_t period_ms = 0;
    SemaphoreHandle_t wake = nullptr;
    SemaphoreHandle_t done = nullptr;
    TaskHandle_t handle = nullptr;
};

EngineEcu* g_ecu = nullptr;
EngineTaskSlot g_slots[4];
std::atomic<std::uint64_t> g_run_counts[4];
std::atomic<int> g_task_states[4];
std::atomic<bool> g_scheduler_started{false};
std::atomic<int> g_request{0};
std::atomic<int> g_completed{0};
std::atomic<std::uint32_t> g_due_mask{0};
pthread_t g_scheduler_thread{};
std::mutex g_trace_mutex;
std::vector<HostTaskTrace> g_traces;

std::uint64_t host_monotonic_ns() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<std::uint64_t>(ts.tv_sec) * 1000000000ull + static_cast<std::uint64_t>(ts.tv_nsec);
}

void record_trace(const char* name, std::uint32_t period_ms, std::uint64_t start_ns, std::uint64_t complete_ns) {
    HostTaskTrace trace;
    trace.name = name;
    trace.host_start_ns = start_ns;
    trace.host_complete_ns = complete_ns;
    trace.duration_ns = complete_ns - start_ns;
    trace.period_ms = period_ms;
    trace.host_period_overrun = trace.duration_ns > static_cast<std::uint64_t>(period_ms) * 1000000ull;
    std::lock_guard<std::mutex> lock(g_trace_mutex);
    g_traces.push_back(trace);
    if (g_traces.size() > 32) {
        g_traces.erase(g_traces.begin());
    }
}

const char* task_state_name(eTaskState state) {
    switch (state) {
        case eRunning:
            return "Running";
        case eReady:
            return "Ready";
        case eBlocked:
            return "Blocked";
        case eSuspended:
            return "Suspended";
        case eDeleted:
            return "Deleted";
        case eInvalid:
        default:
            return "Invalid";
    }
}

void engine_task(void* arg) {
    const auto index = static_cast<std::uintptr_t>(reinterpret_cast<std::uintptr_t>(arg));
    EngineTaskSlot& slot = g_slots[index];
    for (;;) {
        xSemaphoreTake(slot.wake, portMAX_DELAY);
        g_task_states[index].store(static_cast<int>(eRunning));
        if (g_ecu != nullptr) {
            if (index == static_cast<std::uintptr_t>(EngineJob::Acquire)) {
                g_ecu->acquire_sensors();
            } else if (index == static_cast<std::uintptr_t>(EngineJob::Control)) {
                g_ecu->run_control();
            } else if (index == static_cast<std::uintptr_t>(EngineJob::Can)) {
                g_ecu->publish_can();
            } else {
                g_ecu->run_diagnostics();
            }
        }
        g_run_counts[index].fetch_add(1);
        g_task_states[index].store(static_cast<int>(eBlocked));
        xSemaphoreGive(slot.done);
    }
}

void release_job(EngineJob job) {
    EngineTaskSlot& slot = g_slots[static_cast<std::size_t>(job)];
    xSemaphoreGive(slot.wake);
    if (xSemaphoreTake(slot.done, pdMS_TO_TICKS(1000)) != pdTRUE) {
        abort();
    }
}

void orchestrator_task(void*) {
    g_scheduler_started.store(true);
    for (;;) {
        if (g_request.exchange(0) == 1) {
            const std::uint32_t due = g_due_mask.load();
            if ((due & 0x1u) != 0) {
                const std::uint64_t start_ns = host_monotonic_ns();
                release_job(EngineJob::Acquire);
                record_trace("Sensor Read", 20, start_ns, host_monotonic_ns());
            }
            if ((due & 0x2u) != 0) {
                const std::uint64_t start_ns = host_monotonic_ns();
                release_job(EngineJob::Control);
                record_trace("Engine Control", 10, start_ns, host_monotonic_ns());
            }
            if ((due & 0x4u) != 0) {
                const std::uint64_t start_ns = host_monotonic_ns();
                release_job(EngineJob::Can);
                record_trace("CAN Tx", 100, start_ns, host_monotonic_ns());
            }
            if ((due & 0x8u) != 0) {
                const std::uint64_t start_ns = host_monotonic_ns();
                release_job(EngineJob::Diagnostics);
                record_trace("Diagnostics", 1000, start_ns, host_monotonic_ns());
            }
            g_completed.store(1);
        } else {
            vTaskDelay(1);
        }
    }
}

void* scheduler_main(void*) {
    vTaskStartScheduler();
    return nullptr;
}

}  // namespace

FreertosEngineTarget& FreertosEngineTarget::instance() {
    static FreertosEngineTarget target;
    return target;
}

void FreertosEngineTarget::bind(EngineEcu* ecu) {
    ensure_started();
    g_ecu = ecu;
    ecu_ = ecu;
}

void FreertosEngineTarget::ensure_started() {
    if (started_) {
        return;
    }

    g_slots[0] = EngineTaskSlot{"Sensor Read", 3, 20, xSemaphoreCreateBinary(), xSemaphoreCreateBinary(), nullptr};
    g_slots[1] = EngineTaskSlot{"Engine Control", 4, 10, xSemaphoreCreateBinary(), xSemaphoreCreateBinary(), nullptr};
    g_slots[2] = EngineTaskSlot{"CAN Tx", 2, 100, xSemaphoreCreateBinary(), xSemaphoreCreateBinary(), nullptr};
    g_slots[3] = EngineTaskSlot{"Diagnostics", 1, 1000, xSemaphoreCreateBinary(), xSemaphoreCreateBinary(), nullptr};
    for (int i = 0; i < 4; ++i) {
        g_run_counts[i].store(0);
        g_task_states[i].store(static_cast<int>(eBlocked));
    }

    const uint32_t stack = 8192u;
    for (std::uintptr_t i = 0; i < 4; ++i) {
        if (g_slots[i].wake == nullptr || g_slots[i].done == nullptr) {
            throw std::runtime_error("FreeRTOS semaphore allocation failed");
        }
        if (xTaskCreate(engine_task,
                        g_slots[i].name,
                        stack,
                        reinterpret_cast<void*>(i),
                        g_slots[i].priority,
                        &g_slots[i].handle) != pdPASS) {
            throw std::runtime_error("FreeRTOS engine task creation failed");
        }
    }
    if (xTaskCreate(orchestrator_task, "Lab Orchestrator", stack, nullptr, 5, nullptr) != pdPASS) {
        throw std::runtime_error("FreeRTOS orchestrator creation failed");
    }
    if (pthread_create(&g_scheduler_thread, nullptr, scheduler_main, nullptr) != 0) {
        throw std::runtime_error("FreeRTOS scheduler thread creation failed");
    }

    for (int i = 0; i < 200 && !g_scheduler_started.load(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (!g_scheduler_started.load()) {
        throw std::runtime_error("FreeRTOS scheduler did not start");
    }
    started_ = true;
}

void FreertosEngineTarget::run_due_tasks(bool acquire_due, bool control_due, bool can_due, bool diagnostics_due) {
    ensure_started();
    std::uint32_t mask = 0;
    if (acquire_due) {
        mask |= 0x1u;
    }
    if (control_due) {
        mask |= 0x2u;
    }
    if (can_due) {
        mask |= 0x4u;
    }
    if (diagnostics_due) {
        mask |= 0x8u;
    }
    g_due_mask.store(mask);
    g_completed.store(0);
    g_request.store(1);
    for (int i = 0; i < 2000 && g_completed.load() == 0; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (g_completed.load() != 1) {
        throw std::runtime_error("FreeRTOS engine tasks did not complete a laboratory step");
    }
}

std::vector<FirmwareTaskObservation> FreertosEngineTarget::observations() const {
    std::vector<FirmwareTaskObservation> out;
    if (!started_) {
        return out;
    }
    for (std::size_t i = 0; i < 4; ++i) {
        const EngineTaskSlot& slot = g_slots[i];
        FirmwareTaskObservation observation;
        observation.name = slot.name;
        observation.ecu = "engine-ecu";
        observation.period_ms = slot.period_ms;
        observation.priority = static_cast<std::uint32_t>(slot.priority);
        observation.run_count = g_run_counts[i].load();
        observation.model = "freertos-posix-host";
        observation.state = task_state_name(static_cast<eTaskState>(g_task_states[i].load()));
        out.push_back(observation);
    }
    return out;
}

std::vector<HostTaskTrace> FreertosEngineTarget::host_traces() const {
    std::lock_guard<std::mutex> lock(g_trace_mutex);
    return g_traces;
}

}  // namespace vtel
