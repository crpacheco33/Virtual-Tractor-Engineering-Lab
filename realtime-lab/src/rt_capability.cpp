#include "vtel/realtime_lab.hpp"

#include <cerrno>
#include <cstring>
#include <fstream>
#include <pthread.h>
#include <sched.h>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <unistd.h>

namespace vtel {
namespace {

std::string errno_reason(const char* prefix, int error) {
    return std::string(prefix) + ": " + std::strerror(error);
}

bool try_policy(int policy, std::string& reason) {
    sched_param param{};
    param.sched_priority = 1;
    const int rc = pthread_setschedparam(pthread_self(), policy, &param);
    if (rc != 0) {
        reason = errno_reason("scheduler policy unavailable", rc);
        return false;
    }
    sched_param restore{};
    restore.sched_priority = 0;
    pthread_setschedparam(pthread_self(), SCHED_OTHER, &restore);
    reason = "available";
    return true;
}

}  // namespace

RtCapability probe_rt_capability() {
    RtCapability capability;
    capability.clock_monotonic = true;
    capability.cpu_count = static_cast<int>(sysconf(_SC_NPROCESSORS_ONLN));

    utsname name{};
    if (uname(&name) == 0) {
        capability.kernel = std::string(name.sysname) + " " + name.release + " " + name.version;
    }

    rlimit limit{};
    if (getrlimit(RLIMIT_RTPRIO, &limit) == 0) {
        capability.rtprio_limit = static_cast<int>(limit.rlim_cur);
    }

    cpu_set_t original{};
    cpu_set_t pinned{};
    CPU_ZERO(&pinned);
    CPU_SET(0, &pinned);
    if (sched_getaffinity(0, sizeof(original), &original) == 0 &&
        sched_setaffinity(0, sizeof(pinned), &pinned) == 0) {
        capability.affinity = true;
        capability.affinity_reason = "available";
        sched_setaffinity(0, sizeof(original), &original);
    } else {
        capability.affinity = false;
        capability.affinity_reason = errno_reason("CPU affinity unavailable", errno);
    }

    capability.sched_fifo = try_policy(SCHED_FIFO, capability.fifo_reason);
    capability.sched_rr = try_policy(SCHED_RR, capability.rr_reason);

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
