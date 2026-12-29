#include "vtel/realtime_lab.hpp"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    const vtel::RtCapability capability = vtel::probe_rt_capability();
    const std::string mode = argc > 1 ? argv[1] : "";

    if (mode == "--fifo") {
        if (!capability.sched_fifo) {
            std::cout << "SKIP sched-fifo: " << capability.fifo_reason << '\n';
            return 77;
        }
        const auto report = vtel::run_native_experiment("SCHED_FIFO", false);
        std::cout << "sched_fifo_ran=" << (report.ran ? "true" : "false") << '\n';
        return report.ran ? 0 : 1;
    }
    if (mode == "--preempt-rt") {
        if (!capability.preempt_rt) {
            std::cout << "SKIP preempt-rt: " << capability.preempt_rt_reason << '\n';
            return 77;
        }
        std::cout << "preempt_rt=available\n";
        return 0;
    }

    const auto report = vtel::run_realtime_lab();
    std::cout << vtel::realtime_report_json(report) << '\n';
    return 0;
}
