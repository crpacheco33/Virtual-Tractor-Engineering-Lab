#include "vtel/realtime_lab.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace vtel {
namespace {

struct SimTask {
    SchedulerTaskConfig config;
    std::uint32_t remaining_ms = 0;
    std::uint64_t next_release_ms = 0;
    std::uint64_t deadline_ms = 0;
    std::uint32_t job_id = 0;
    std::uint32_t effective_priority = 0;
    bool released = false;
    bool ready = false;
    bool blocked = false;
    bool holds_mutex = false;
    bool job_active = false;
    bool missed_this_job = false;
};

bool better_task(const SimTask& left, const SimTask& right) {
    if (left.effective_priority != right.effective_priority) {
        return left.effective_priority > right.effective_priority;
    }
    if (left.config.name != right.config.name) {
        return left.config.name < right.config.name;
    }
    return left.config.id < right.config.id;
}

void emit(SchedulerModelReport& report,
          std::uint64_t time_ms,
          const SimTask& task,
          const char* state,
          const std::string& mutex_owner) {
    if (report.events.size() >= kMaxSchedulerEvents) {
        report.events_truncated = true;
        return;
    }
    SchedulerEvent event;
    event.simulation_time_ns = time_ms * 1000000ull;
    event.task = task.config.name;
    event.state = state;
    event.priority = task.config.priority;
    event.effective_priority = task.effective_priority;
    event.mutex_owner = mutex_owner;
    event.job_id = task.job_id;
    report.events.push_back(event);
}

void record_miss(SchedulerModelReport& report, SimTask& task, std::uint64_t time_ms, const std::string& owner) {
    if (task.missed_this_job) {
        return;
    }
    task.missed_this_job = true;
    ++report.deadline_misses;
    emit(report, time_ms, task, "DeadlineMiss", owner);
}

bool runnable(const SimTask& task) {
    return task.job_active && task.ready && !task.blocked && task.remaining_ms > 0;
}

int find_owner(const std::vector<SimTask>& tasks) {
    for (std::size_t i = 0; i < tasks.size(); ++i) {
        if (tasks[i].holds_mutex) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::string owner_name(const std::vector<SimTask>& tasks) {
    const int owner = find_owner(tasks);
    return owner < 0 ? std::string{} : tasks[static_cast<std::size_t>(owner)].config.name;
}

void restore_priority(SimTask& task) {
    task.effective_priority = task.config.priority;
}

void apply_inheritance(std::vector<SimTask>& tasks, bool inherit) {
    const int owner = find_owner(tasks);
    if (owner < 0) {
        return;
    }
    SimTask& holder = tasks[static_cast<std::size_t>(owner)];
    restore_priority(holder);
    if (!inherit) {
        return;
    }
    for (const auto& task : tasks) {
        if (task.blocked && task.effective_priority > holder.effective_priority) {
            holder.effective_priority = task.effective_priority;
        }
    }
}

SchedulerConfig scenario_config(const std::string& scenario) {
    SchedulerConfig config;
    config.scenario = scenario;
    config.horizon_ms = 40;
    if (scenario == "overload") {
        config.tasks = {
            {"HighControl", 1, 3, 10, 10, 6, false, 0, true},
            {"MediumSense", 2, 2, 20, 20, 12, false, 0, true},
            {"LowLog", 3, 1, 40, 40, 20, false, 0, true},
        };
        return config;
    }
    if (scenario == "equal_priority") {
        config.tasks = {
            {"Alpha", 1, 2, 10, 10, 2, false, 0, true},
            {"Beta", 2, 2, 10, 10, 2, false, 0, true},
        };
        return config;
    }
    if (scenario == "inversion_none" || scenario == "inversion_inherit") {
        config.horizon_ms = 30;
        config.priority_inheritance = scenario == "inversion_inherit";
        config.tasks = {
            {"LowHolder", 1, 1, 30, 30, 8, true, 0, false},
            {"HighWaiter", 2, 3, 30, 20, 2, true, 4, false},
            {"MediumCpu", 3, 2, 30, 20, 6, false, 5, false},
        };
        return config;
    }
    config.scenario = "feasible";
    config.tasks = {
        {"HighControl", 1, 3, 10, 10, 2, false, 0, true},
        {"MediumSense", 2, 2, 20, 20, 4, false, 0, true},
        {"LowLog", 3, 1, 40, 40, 6, false, 0, true},
    };
    return config;
}

}  // namespace

SchedulerConfig default_scheduler_config(const std::string& scenario) {
    return scenario_config(scenario.empty() ? "feasible" : scenario);
}

SchedulerModelReport run_scheduler_model() {
    return run_scheduler_model(default_scheduler_config("feasible"));
}

SchedulerModelReport run_scheduler_model(const SchedulerConfig& input) {
    SchedulerConfig config = input.tasks.empty() ? scenario_config(input.scenario) : input;
    if (config.horizon_ms == 0 || config.horizon_ms > kMaxHorizonMs) {
        config.horizon_ms = 40;
    }
    if (config.tasks.size() > kMaxSchedulerTasks) {
        config.tasks.resize(kMaxSchedulerTasks);
    }

    SchedulerModelReport report;
    report.scenario = config.scenario;
    report.tasks = config.tasks;
    report.notes =
        "Deterministic fixed-priority preemptive model on the simulation clock. This is not a host measurement.";

    std::vector<SimTask> tasks;
    tasks.reserve(config.tasks.size());
    for (std::size_t i = 0; i < config.tasks.size(); ++i) {
        SimTask task;
        task.config = config.tasks[i];
        if (task.config.id == 0) {
            task.config.id = static_cast<std::uint32_t>(i + 1);
        }
        if (task.config.deadline_ms == 0) {
            task.config.deadline_ms = task.config.period_ms;
        }
        task.next_release_ms = task.config.first_release_ms;
        task.effective_priority = task.config.priority;
        tasks.push_back(task);
    }

    std::string running;
    for (std::uint64_t time_ms = 0; time_ms < config.horizon_ms; ++time_ms) {
        const std::string owner_before = owner_name(tasks);
        for (auto& task : tasks) {
            if (task.job_active && task.remaining_ms > 0 && time_ms >= task.deadline_ms) {
                record_miss(report, task, time_ms, owner_before);
            }
        }

        std::vector<std::size_t> due;
        for (std::size_t i = 0; i < tasks.size(); ++i) {
            if (time_ms == tasks[i].next_release_ms) {
                due.push_back(i);
            }
        }
        std::sort(due.begin(), due.end(), [&](std::size_t left, std::size_t right) {
            return better_task(tasks[left], tasks[right]);
        });
        for (const std::size_t index : due) {
            SimTask& task = tasks[index];
            if (task.job_active && task.remaining_ms > 0) {
                record_miss(report, task, time_ms, owner_name(tasks));
                if (task.holds_mutex) {
                    task.holds_mutex = false;
                    emit(report, time_ms, task, "MutexRelease", owner_name(tasks));
                    apply_inheritance(tasks, config.priority_inheritance);
                }
            }
            task.remaining_ms = task.config.execution_ms;
            task.job_active = task.remaining_ms > 0;
            task.ready = task.job_active;
            task.blocked = false;
            task.holds_mutex = false;
            task.missed_this_job = false;
            task.effective_priority = task.config.priority;
            ++task.job_id;
            task.deadline_ms = time_ms + task.config.deadline_ms;
            if (task.config.periodic && task.config.period_ms > 0) {
                task.next_release_ms = time_ms + task.config.period_ms;
            } else {
                task.next_release_ms = config.horizon_ms + 1;
            }
            task.released = true;
            if (task.job_active) {
                emit(report, time_ms, task, "Ready", owner_name(tasks));
            }
        }

        bool progressed = false;
        for (int guard = 0; guard < 16; ++guard) {
            SimTask* selected = nullptr;
            for (auto& task : tasks) {
                if (!runnable(task)) {
                    continue;
                }
                if (selected == nullptr || better_task(task, *selected)) {
                    selected = &task;
                }
            }
            if (selected == nullptr) {
                if (!running.empty()) {
                    running.clear();
                }
                break;
            }

            if (selected->config.uses_mutex && !selected->holds_mutex) {
                const int owner = find_owner(tasks);
                if (owner >= 0 && tasks[static_cast<std::size_t>(owner)].config.name != selected->config.name) {
                    selected->blocked = true;
                    selected->ready = false;
                    emit(report, time_ms, *selected, "MutexWait", owner_name(tasks));
                    emit(report, time_ms, *selected, "Blocked", owner_name(tasks));
                    SimTask& holder = tasks[static_cast<std::size_t>(owner)];
                    const std::uint32_t previous = holder.effective_priority;
                    apply_inheritance(tasks, config.priority_inheritance);
                    if (config.priority_inheritance && holder.effective_priority != previous) {
                        emit(report, time_ms, holder, "PriorityInherit", owner_name(tasks));
                    }
                    if (running == selected->config.name) {
                        running.clear();
                    }
                    continue;
                }
                selected->holds_mutex = true;
                emit(report, time_ms, *selected, "MutexAcquire", selected->config.name);
            }

            if (running != selected->config.name) {
                if (!running.empty()) {
                    for (auto& task : tasks) {
                        if (task.config.name == running && task.remaining_ms > 0 && !task.blocked) {
                            emit(report, time_ms, task, "Preempted", owner_name(tasks));
                            emit(report, time_ms, task, "Ready", owner_name(tasks));
                        }
                    }
                }
                emit(report, time_ms, *selected, "Running", owner_name(tasks));
                running = selected->config.name;
            }

            --selected->remaining_ms;
            progressed = true;
            if (selected->remaining_ms == 0) {
                selected->ready = false;
                selected->job_active = false;
                if (time_ms + 1 > selected->deadline_ms) {
                    record_miss(report, *selected, time_ms + 1, owner_name(tasks));
                }
                if (selected->holds_mutex) {
                    selected->holds_mutex = false;
                    emit(report, time_ms + 1, *selected, "MutexRelease", std::string{});
                    restore_priority(*selected);
                    emit(report, time_ms + 1, *selected, "PriorityRestore", std::string{});
                    for (auto& waiter : tasks) {
                        if (waiter.blocked) {
                            waiter.blocked = false;
                            waiter.ready = true;
                            emit(report, time_ms + 1, waiter, "Ready", std::string{});
                        }
                    }
                    apply_inheritance(tasks, config.priority_inheritance);
                }
                emit(report, time_ms + 1, *selected, "Complete", owner_name(tasks));
                running.clear();
            }
            break;
        }
        (void)progressed;
    }
    return report;
}

}  // namespace vtel
