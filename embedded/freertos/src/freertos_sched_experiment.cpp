#include "vtel/freertos_sched_experiment.hpp"

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"
#include "timers.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

namespace vtel {
namespace {

constexpr int kMaxEvents = 128;

struct Event {
    std::uint64_t time_ns = 0;
    char task[20]{};
    char state[20]{};
    unsigned priority = 0;
};

Event g_events[kMaxEvents];
std::atomic<int> g_event_count{0};
std::atomic<std::uint64_t> g_overruns{0};
std::atomic<std::uint64_t> g_wait_none{0};
std::atomic<std::uint64_t> g_wait_inherit{0};
std::atomic<bool> g_timer_fired{false};
std::atomic<bool> g_done{false};
QueueHandle_t g_queue = nullptr;
SemaphoreHandle_t g_binary = nullptr;
SemaphoreHandle_t g_mutex = nullptr;
TaskHandle_t g_notify_target = nullptr;
pthread_t g_scheduler_thread{};

std::uint64_t host_ns() {
    timespec ts{};
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1000000000ull + static_cast<std::uint64_t>(ts.tv_nsec);
}

void record(const char* task, const char* state, unsigned priority) {
    const int index = g_event_count.fetch_add(1);
    if (index < 0 || index >= kMaxEvents) {
        return;
    }
    g_events[index].time_ns = host_ns();
    std::snprintf(g_events[index].task, sizeof(g_events[index].task), "%s", task);
    std::snprintf(g_events[index].state, sizeof(g_events[index].state), "%s", state);
    g_events[index].priority = priority;
}

void high_task(void*) {
    record("High", "Ready", 4);
    const TickType_t period = pdMS_TO_TICKS(20);
    TickType_t last = xTaskGetTickCount();
    for (int i = 0; i < 4; ++i) {
        record("High", "Running", 4);
        const TickType_t start = xTaskGetTickCount();
        volatile std::uint32_t sink = 0;
        for (std::uint32_t n = 0; n < 20000u; ++n) {
            sink = sink + n;
        }
        (void)sink;
        if ((xTaskGetTickCount() - start) > period) {
            g_overruns.fetch_add(1);
            record("High", "DeadlineMiss", 4);
        }
        record("High", "Complete", 4);
        vTaskDelayUntil(&last, period);
        record("High", "Ready", 4);
    }
    vTaskDelete(nullptr);
}

void medium_task(void*) {
    record("Medium", "Ready", 2);
    for (int i = 0; i < 3; ++i) {
        record("Medium", "Running", 2);
        vTaskDelay(pdMS_TO_TICKS(8));
        record("Medium", "Complete", 2);
    }
    vTaskDelete(nullptr);
}

void low_task(void*) {
    record("Low", "Ready", 1);
    record("Low", "Running", 1);
    if (g_mutex != nullptr && xSemaphoreTake(g_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        record("Low", "MutexAcquire", 1);
        vTaskDelay(pdMS_TO_TICKS(15));
        xSemaphoreGive(g_mutex);
        record("Low", "MutexRelease", 1);
    }
    record("Low", "Complete", 1);
    vTaskDelete(nullptr);
}

void waiter_task(void* arg) {
    const bool inherit_pass = arg != nullptr;
    vTaskDelay(pdMS_TO_TICKS(3));
    record(inherit_pass ? "WaitInherit" : "WaitNone", "Blocked", 3);
    const std::uint64_t start = host_ns();
    if (g_mutex != nullptr && xSemaphoreTake(g_mutex, pdMS_TO_TICKS(80)) == pdTRUE) {
        const std::uint64_t wait = host_ns() - start;
        if (inherit_pass) {
            g_wait_inherit.store(wait);
        } else {
            g_wait_none.store(wait);
        }
        record(inherit_pass ? "WaitInherit" : "WaitNone", "MutexAcquire", 3);
        xSemaphoreGive(g_mutex);
    }
    vTaskDelete(nullptr);
}

void queue_task(void*) {
    const std::uint32_t value = 7;
    if (g_queue != nullptr) {
        xQueueSend(g_queue, &value, pdMS_TO_TICKS(20));
        record("QueueTx", "Complete", 2);
    }
    vTaskDelete(nullptr);
}

void queue_rx_task(void*) {
    std::uint32_t value = 0;
    if (g_queue != nullptr && xQueueReceive(g_queue, &value, pdMS_TO_TICKS(40)) == pdTRUE) {
        record("QueueRx", value == 7 ? "Complete" : "Failed", 2);
    }
    vTaskDelete(nullptr);
}

void notify_task(void*) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50));
    record("NotifyRx", "Complete", 2);
    vTaskDelete(nullptr);
}

void sem_task(void*) {
    vTaskDelay(pdMS_TO_TICKS(2));
    if (g_binary != nullptr) {
        xSemaphoreGive(g_binary);
        record("SemGive", "Complete", 2);
    }
    if (g_notify_target != nullptr) {
        xTaskNotifyGive(g_notify_target);
        record("NotifyTx", "Complete", 2);
    }
    vTaskDelete(nullptr);
}

void sem_wait_task(void*) {
    if (g_binary != nullptr && xSemaphoreTake(g_binary, pdMS_TO_TICKS(40)) == pdTRUE) {
        record("SemTake", "Complete", 2);
    }
    vTaskDelete(nullptr);
}

void timer_callback(TimerHandle_t) {
    g_timer_fired.store(true);
    record("Timer", "Complete", 6);
}

void supervisor_task(void*) {
    g_mutex = xSemaphoreCreateMutex();
    g_binary = xSemaphoreCreateBinary();
    g_queue = xQueueCreate(4, sizeof(std::uint32_t));
    TimerHandle_t timer = xTimerCreate("lab-timer", pdMS_TO_TICKS(25), pdFALSE, nullptr, timer_callback);
    if (timer != nullptr) {
        xTimerStart(timer, pdMS_TO_TICKS(10));
    }

    xTaskCreate(low_task, "Low", 2048, nullptr, 1, nullptr);
    xTaskCreate(waiter_task, "WaitNone", 2048, nullptr, 3, nullptr);
    xTaskCreate(medium_task, "Medium", 2048, nullptr, 2, nullptr);
    xTaskCreate(high_task, "High", 2048, nullptr, 4, nullptr);
    xTaskCreate(queue_task, "QueueTx", 2048, nullptr, 2, nullptr);
    xTaskCreate(queue_rx_task, "QueueRx", 2048, nullptr, 2, nullptr);
    xTaskCreate(sem_wait_task, "SemTake", 2048, nullptr, 2, nullptr);
    xTaskCreate(notify_task, "NotifyRx", 2048, nullptr, 2, &g_notify_target);
    xTaskCreate(sem_task, "SemGive", 2048, nullptr, 2, nullptr);

    vTaskDelay(pdMS_TO_TICKS(120));

    const int count = g_event_count.load();
    const int limited = count < kMaxEvents ? count : kMaxEvents;
    std::printf("FREERTOS_HOST_BEGIN\n");
    std::printf("OVERRUNS %llu\n", static_cast<unsigned long long>(g_overruns.load()));
    std::printf("WAIT_NONE %llu\n", static_cast<unsigned long long>(g_wait_none.load()));
    std::printf("WAIT_INHERIT %llu\n", static_cast<unsigned long long>(g_wait_inherit.load()));
    std::printf("TIMER %d\n", g_timer_fired.load() ? 1 : 0);
    for (int i = 0; i < limited; ++i) {
        std::printf("EVENT %llu %s %s %u\n",
                    static_cast<unsigned long long>(g_events[i].time_ns),
                    g_events[i].task,
                    g_events[i].state,
                    g_events[i].priority);
    }
    std::printf("FREERTOS_HOST_END\n");
    std::fflush(stdout);
    g_done.store(true);
    _exit(0);
}

void* scheduler_main(void*) {
    vTaskStartScheduler();
    return nullptr;
}

}  // namespace

int run_freertos_sched_experiment() {
    if (xTaskCreate(supervisor_task, "Supervisor", 4096, nullptr, 5, nullptr) != pdPASS) {
        return 1;
    }
    if (pthread_create(&g_scheduler_thread, nullptr, scheduler_main, nullptr) != 0) {
        return 1;
    }
    for (int i = 0; i < 400 && !g_done.load(); ++i) {
        timespec pause{};
        pause.tv_nsec = 5000000;
        nanosleep(&pause, nullptr);
    }
    return g_done.load() ? 0 : 1;
}

}  // namespace vtel
