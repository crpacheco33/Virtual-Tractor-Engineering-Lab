#include "vtel/realtime_lab.hpp"

#include <cerrno>
#include <cstring>
#include <fstream>
#include <sched.h>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

namespace vtel {
namespace {

std::string errno_reason(const char* prefix, int error) {
    return std::string(prefix) + ": " + std::strerror(error);
}

std::string read_loadavg() {
    std::ifstream load("/proc/loadavg");
    std::string line;
    if (load && std::getline(load, line)) {
        return line;
    }
    return {};
}

}  // namespace

RtCapability probe_rt_capability() {
    RtCapability capability;
    capability.probe_mode = "read_only";
    capability.cpu_count = static_cast<int>(sysconf(_SC_NPROCESSORS_ONLN));
    capability.loadavg = read_loadavg();

    timespec resolution{};
    if (clock_getres(CLOCK_MONOTONIC, &resolution) == 0) {
        capability.clock_monotonic = true;
    }

    utsname name{};
    if (uname(&name) == 0) {
        capability.kernel = std::string(name.sysname) + " " + name.release + " " + name.version;
    }

    rlimit limit{};
    if (getrlimit(RLIMIT_RTPRIO, &limit) == 0) {
        capability.rtprio_limit = static_cast<int>(limit.rlim_cur);
    }

    cpu_set_t current{};
    if (sched_getaffinity(0, sizeof(current), &current) == 0 && capability.cpu_count >= 1) {
        capability.affinity = CPU_ISSET(0, &current) || capability.cpu_count > 0;
        capability.affinity_reason = "available for experiment-time verification";
    } else {
        capability.affinity = false;
        capability.affinity_reason = errno_reason("CPU affinity unavailable", errno);
    }

    if (capability.rtprio_limit > 0) {
        capability.sched_fifo = true;
        capability.sched_rr = true;
        capability.fifo_reason = "RLIMIT_RTPRIO allows a later experiment-time SCHED_FIFO attempt";
        capability.rr_reason = "RLIMIT_RTPRIO allows a later experiment-time SCHED_RR attempt";
    } else {
        capability.sched_fifo = false;
        capability.sched_rr = false;
        capability.fifo_reason = "SCHED_FIFO unavailable: RLIMIT_RTPRIO is 0 for this unprivileged account";
        capability.rr_reason = "SCHED_RR unavailable: RLIMIT_RTPRIO is 0 for this unprivileged account";
    }

    std::ifstream realtime("/sys/kernel/realtime");
    int flag = 0;
    if (realtime && (realtime >> flag) && flag == 1) {
        capability.preempt_rt = true;
        capability.preempt_rt_reason = "available";
    } else {
        capability.preempt_rt = false;
        capability.preempt_rt_reason = "PREEMPT_RT is not active on this kernel";
    }
    return capability;
}

}  // namespace vtel
