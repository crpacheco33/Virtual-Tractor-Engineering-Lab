#include "vtel/realtime_lab.hpp"

namespace vtel {

RealtimeLabReport run_realtime_lab() {
    return run_realtime_lab(ExperimentRequest{});
}

RealtimeLabReport run_realtime_lab(const ExperimentRequest& request) {
    RealtimeLabReport report;
    report.capability = probe_rt_capability();
    report.environment.kernel = report.capability.kernel;
    report.environment.cpu_count = report.capability.cpu_count;
    report.environment.loadavg = report.capability.loadavg;
    report.environment.notes =
        "Load average is read from /proc/loadavg when available. Native comparisons use the same sample, period, and workload settings.";
    report.model = run_scheduler_model(default_scheduler_config(request.scenario.empty() ? "feasible" : request.scenario));
    report.overload_model = run_scheduler_model(default_scheduler_config("overload"));
    report.modeled_inversion = run_modeled_priority_inversion();

    NativeExperimentConfig native = request.native;
    if (native.samples == 0) {
        native.samples = 20;
    }
    if (request.run_native) {
        native.policy = "SCHED_OTHER";
        native.pin_affinity = false;
        report.normal = run_native_experiment(native);
        native.pin_affinity = true;
        report.affinity = run_native_experiment(native);
        native.pin_affinity = false;
        native.policy = "SCHED_FIFO";
        report.fifo = run_native_experiment(native);
        native.policy = "SCHED_RR";
        report.rr = run_native_experiment(native);
        report.native_inversion = run_native_priority_inversion();
    } else {
        report.normal.skipped = true;
        report.normal.skip_reason = "native experiments disabled for this request";
    }

    report.comparison_notes =
        "SCHED_OTHER unpinned and affinity runs use equivalent sample counts, periods, and workloads. "
        "FIFO and RR are skipped when the host does not grant them. Observed maxima are not WCET.";

    if (request.run_freertos) {
        report.freertos_experiment = run_freertos_host_experiment();
    } else {
        report.freertos_experiment.skipped = true;
        report.freertos_experiment.skip_reason = "FreeRTOS experiment disabled for this request";
    }

    report.status.state = "completed";
    report.status.progress_percent = 100;
    report.status.detail = "experiment completed";
    return report;
}

}  // namespace vtel
