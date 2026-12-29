#include "vtel/realtime_lab.hpp"

#include "rt_internal.hpp"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

namespace vtel {
namespace {

FreertosExperimentReport skipped(const std::string& reason) {
    FreertosExperimentReport report;
    report.skipped = true;
    report.skip_reason = reason;
    report.notes = "FreeRTOS host experiment was not fabricated.";
    return report;
}

}  // namespace

FreertosExperimentReport run_freertos_host_experiment() {
    const std::string binary = find_helper_binary("p6_freertos_experiment");
    if (binary.empty() || access(binary.c_str(), X_OK) != 0) {
        return skipped("p6_freertos_experiment binary is not available");
    }

    int pipefd[2] = {-1, -1};
    if (pipe(pipefd) != 0) {
        return skipped(std::string("unable to create experiment pipe: ") + std::strerror(errno));
    }

    const pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        return skipped(std::string("unable to start FreeRTOS experiment process: ") + std::strerror(errno));
    }
    if (pid == 0) {
        close(pipefd[0]);
        if (dup2(pipefd[1], STDOUT_FILENO) < 0) {
            _exit(127);
        }
        close(pipefd[1]);
        execl(binary.c_str(), binary.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }

    close(pipefd[1]);
    const int flags = fcntl(pipefd[0], F_GETFL, 0);
    if (flags >= 0) {
        fcntl(pipefd[0], F_SETFL, flags | O_NONBLOCK);
    }

    std::string output;
    char buffer[512];
    int waited_ms = 0;
    int status = 0;
    bool child_done = false;
    while (waited_ms < 2000) {
        const ssize_t n = read(pipefd[0], buffer, sizeof(buffer));
        if (n > 0) {
            output.append(buffer, static_cast<std::size_t>(n));
        }
        const pid_t waited = waitpid(pid, &status, WNOHANG);
        if (waited == pid) {
            child_done = true;
            while (true) {
                const ssize_t more = read(pipefd[0], buffer, sizeof(buffer));
                if (more <= 0) {
                    break;
                }
                output.append(buffer, static_cast<std::size_t>(more));
            }
            break;
        }
        timespec pause{};
        pause.tv_nsec = 10000000;
        nanosleep(&pause, nullptr);
        waited_ms += 10;
    }
    close(pipefd[0]);
    if (!child_done) {
        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
        return skipped("FreeRTOS experiment process timed out");
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        return skipped("FreeRTOS experiment process failed");
    }

    FreertosExperimentReport report;
    report.notes =
        "FreeRTOS POSIX host observations from an independent child process. "
        "These are not Engine lockstep traces, not simulation time, and not Cortex-M timing.";
    std::size_t cursor = 0;
    while (cursor < output.size()) {
        const auto end = output.find('\n', cursor);
        const std::string line = output.substr(cursor, end == std::string::npos ? std::string::npos : end - cursor);
        cursor = end == std::string::npos ? output.size() : end + 1;
        unsigned long long a = 0;
        unsigned priority = 0;
        char task[32]{};
        char state[32]{};
        if (std::sscanf(line.c_str(), "OVERRUNS %llu", &a) == 1) {
            report.deadline_overruns = a;
        } else if (std::sscanf(line.c_str(), "WAIT_NONE %llu", &a) == 1) {
            report.high_wait_without_inherit_ns = a;
        } else if (std::sscanf(line.c_str(), "WAIT_INHERIT %llu", &a) == 1) {
            report.high_wait_with_inherit_ns = a;
        } else if (std::sscanf(line.c_str(), "EVENT %llu %31s %31s %u", &a, task, state, &priority) == 4) {
            if (report.events.size() < kMaxSchedulerEvents) {
                SchedulerEvent event;
                event.simulation_time_ns = a;
                event.task = task;
                event.state = state;
                event.priority = priority;
                event.effective_priority = priority;
                report.events.push_back(event);
            }
        }
    }
    if (report.events.empty()) {
        return skipped("FreeRTOS experiment produced no events");
    }
    report.ran = true;
    return report;
}

}  // namespace vtel
