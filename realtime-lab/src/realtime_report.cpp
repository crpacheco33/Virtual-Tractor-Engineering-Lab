#include "vtel/realtime_lab.hpp"

#include "vtel/json_util.hpp"

#include <sstream>

namespace vtel {
namespace {

void append_event(std::ostringstream& out, const SchedulerEvent& event) {
    out << "{\"simulation_time_ns\":\"" << event.simulation_time_ns << "\","
        << "\"task\":\"" << json_escape(event.task) << "\","
        << "\"state\":\"" << json_escape(event.state) << "\","
        << "\"priority\":" << event.priority << ','
        << "\"effective_priority\":" << event.effective_priority << ','
        << "\"mutex_owner\":\"" << json_escape(event.mutex_owner) << "\","
        << "\"job_id\":" << event.job_id << '}';
}

void append_events(std::ostringstream& out, const std::vector<SchedulerEvent>& events, std::size_t limit) {
    out << '[';
    const std::size_t count = events.size() < limit ? events.size() : limit;
    for (std::size_t i = 0; i < count; ++i) {
        if (i != 0) {
            out << ',';
        }
        append_event(out, events[i]);
    }
    out << ']';
}

void append_native(std::ostringstream& out, const NativeExperimentReport& report, bool include_samples) {
    out << '{'
        << "\"ran\":" << (report.ran ? "true" : "false") << ','
        << "\"skipped\":" << (report.skipped ? "true" : "false") << ','
        << "\"skip_reason\":\"" << json_escape(report.skip_reason) << "\","
        << "\"policy\":\"" << json_escape(report.policy) << "\","
        << "\"provenance\":\"" << json_escape(report.provenance) << "\","
        << "\"clock_domain\":\"" << json_escape(report.clock_domain) << "\","
        << "\"affinity_pinned\":" << (report.affinity_pinned ? "true" : "false") << ','
        << "\"affinity_verified\":" << (report.affinity_verified ? "true" : "false") << ','
        << "\"cpu\":" << report.cpu << ','
        << "\"period_us\":" << report.period_us << ','
        << "\"cycles\":" << report.cycles << ','
        << "\"repetitions\":" << report.repetitions << ','
        << "\"work_ns\":" << report.work_ns << ','
        << "\"min_latency_ns\":" << report.min_latency_ns << ','
        << "\"avg_latency_ns\":" << report.avg_latency_ns << ','
        << "\"median_latency_ns\":" << report.median_latency_ns << ','
        << "\"p95_latency_ns\":" << report.p95_latency_ns << ','
        << "\"p99_latency_ns\":" << report.p99_latency_ns << ','
        << "\"p999_latency_ns\":" << report.p999_latency_ns << ','
        << "\"max_latency_ns\":" << report.max_latency_ns << ','
        << "\"jitter_ns\":" << report.jitter_ns << ','
        << "\"jitter_range_ns\":" << report.jitter_range_ns << ','
        << "\"max_execution_ns\":" << report.max_execution_ns << ','
        << "\"deadline_misses\":" << report.deadline_misses << ','
        << "\"cpu_utilization\":" << report.cpu_utilization << ','
        << "\"wcet_claimed\":false,"
        << "\"notes\":\"" << json_escape(report.notes) << "\","
        << "\"latency_histogram\":[";
    for (std::size_t i = 0; i < report.latency_histogram.size(); ++i) {
        if (i != 0) {
            out << ',';
        }
        const auto& bin = report.latency_histogram[i];
        out << "{\"lower_ns\":" << bin.lower_ns << ",\"upper_ns\":" << bin.upper_ns << ",\"count\":" << bin.count << '}';
    }
    out << ']';
    if (include_samples) {
        out << ",\"samples\":[";
        for (std::size_t i = 0; i < report.samples.size(); ++i) {
            if (i != 0) {
                out << ',';
            }
            const auto& sample = report.samples[i];
            out << "{\"release_ns\":" << sample.release_ns << ",\"start_ns\":" << sample.start_ns
                << ",\"completion_ns\":" << sample.completion_ns << ",\"latency_ns\":" << sample.latency_ns
                << ",\"execution_ns\":" << sample.execution_ns
                << ",\"deadline_miss\":" << (sample.deadline_miss ? "true" : "false") << '}';
        }
        out << ']';
    }
    out << '}';
}

void append_inversion(std::ostringstream& out, const InversionReport& report, bool include_events) {
    out << '{'
        << "\"ran\":" << (report.ran ? "true" : "false") << ','
        << "\"skipped\":" << (report.skipped ? "true" : "false") << ','
        << "\"skip_reason\":\"" << json_escape(report.skip_reason) << "\","
        << "\"provenance\":\"" << json_escape(report.provenance) << "\","
        << "\"clock_domain\":\"" << json_escape(report.clock_domain) << "\","
        << "\"high_wait_without_inherit_ns\":" << report.high_wait_without_inherit_ns << ','
        << "\"high_wait_with_inherit_ns\":" << report.high_wait_with_inherit_ns << ','
        << "\"inheritance_reduced_wait\":" << (report.inheritance_reduced_wait ? "true" : "false") << ','
        << "\"notes\":\"" << json_escape(report.notes) << "\"";
    if (include_events) {
        out << ",\"without_inherit_events\":";
        append_events(out, report.without_inherit_events, kMaxSchedulerEvents);
        out << ",\"with_inherit_events\":";
        append_events(out, report.with_inherit_events, kMaxSchedulerEvents);
    }
    out << '}';
}

void append_model(std::ostringstream& out, const SchedulerModelReport& model, std::size_t limit) {
    out << '{'
        << "\"provenance\":\"" << json_escape(model.provenance) << "\","
        << "\"clock_domain\":\"" << json_escape(model.clock_domain) << "\","
        << "\"scenario\":\"" << json_escape(model.scenario) << "\","
        << "\"deadline_misses\":" << model.deadline_misses << ','
        << "\"events_truncated\":" << (model.events_truncated ? "true" : "false") << ','
        << "\"notes\":\"" << json_escape(model.notes) << "\","
        << "\"tasks\":[";
    for (std::size_t i = 0; i < model.tasks.size(); ++i) {
        if (i != 0) {
            out << ',';
        }
        const auto& task = model.tasks[i];
        out << "{\"name\":\"" << json_escape(task.name) << "\",\"id\":" << task.id << ",\"priority\":" << task.priority
            << ",\"period_ms\":" << task.period_ms << ",\"deadline_ms\":" << task.deadline_ms
            << ",\"execution_ms\":" << task.execution_ms << '}';
    }
    out << "],\"events\":";
    append_events(out, model.events, limit);
    out << '}';
}

std::string serialize(const RealtimeLabReport& report, bool export_mode) {
    const std::size_t event_limit = export_mode ? kMaxSchedulerEvents : 256;
    std::ostringstream out;
    out << '{'
        << "\"status\":{"
        << "\"state\":\"" << json_escape(report.status.state) << "\","
        << "\"progress_percent\":" << report.status.progress_percent << ','
        << "\"detail\":\"" << json_escape(report.status.detail) << "\","
        << "\"busy\":" << (report.status.busy ? "true" : "false")
        << "},"
        << "\"environment\":{"
        << "\"kernel\":\"" << json_escape(report.environment.kernel) << "\","
        << "\"cpu_count\":" << report.environment.cpu_count << ','
        << "\"loadavg\":\"" << json_escape(report.environment.loadavg) << "\","
        << "\"notes\":\"" << json_escape(report.environment.notes) << "\""
        << "},"
        << "\"capability\":{"
        << "\"clock_monotonic\":" << (report.capability.clock_monotonic ? "true" : "false") << ','
        << "\"affinity\":" << (report.capability.affinity ? "true" : "false") << ','
        << "\"sched_fifo\":" << (report.capability.sched_fifo ? "true" : "false") << ','
        << "\"sched_rr\":" << (report.capability.sched_rr ? "true" : "false") << ','
        << "\"preempt_rt\":" << (report.capability.preempt_rt ? "true" : "false") << ','
        << "\"cpu_count\":" << report.capability.cpu_count << ','
        << "\"rtprio_limit\":" << report.capability.rtprio_limit << ','
        << "\"fifo_reason\":\"" << json_escape(report.capability.fifo_reason) << "\","
        << "\"rr_reason\":\"" << json_escape(report.capability.rr_reason) << "\","
        << "\"affinity_reason\":\"" << json_escape(report.capability.affinity_reason) << "\","
        << "\"preempt_rt_reason\":\"" << json_escape(report.capability.preempt_rt_reason) << "\","
        << "\"kernel\":\"" << json_escape(report.capability.kernel) << "\","
        << "\"loadavg\":\"" << json_escape(report.capability.loadavg) << "\","
        << "\"probe_mode\":\"" << json_escape(report.capability.probe_mode) << "\""
        << "},"
        << "\"model\":";
    append_model(out, report.model, event_limit);
    out << ",\"overload_model\":";
    append_model(out, report.overload_model, event_limit);
    out << ",\"normal\":";
    append_native(out, report.normal, export_mode);
    out << ",\"affinity\":";
    append_native(out, report.affinity, export_mode);
    out << ",\"fifo\":";
    append_native(out, report.fifo, export_mode);
    out << ",\"rr\":";
    append_native(out, report.rr, export_mode);
    out << ",\"modeled_inversion\":";
    append_inversion(out, report.modeled_inversion, true);
    out << ",\"native_inversion\":";
    append_inversion(out, report.native_inversion, false);
    out << ",\"freertos_experiment\":{"
        << "\"ran\":" << (report.freertos_experiment.ran ? "true" : "false") << ','
        << "\"skipped\":" << (report.freertos_experiment.skipped ? "true" : "false") << ','
        << "\"skip_reason\":\"" << json_escape(report.freertos_experiment.skip_reason) << "\","
        << "\"provenance\":\"" << json_escape(report.freertos_experiment.provenance) << "\","
        << "\"clock_domain\":\"" << json_escape(report.freertos_experiment.clock_domain) << "\","
        << "\"deadline_overruns\":" << report.freertos_experiment.deadline_overruns << ','
        << "\"high_wait_without_inherit_ns\":" << report.freertos_experiment.high_wait_without_inherit_ns << ','
        << "\"high_wait_with_inherit_ns\":" << report.freertos_experiment.high_wait_with_inherit_ns << ','
        << "\"notes\":\"" << json_escape(report.freertos_experiment.notes) << "\","
        << "\"events\":";
    append_events(out, report.freertos_experiment.events, event_limit);
    out << "},\"comparison_notes\":\"" << json_escape(report.comparison_notes) << "\"}";
    return out.str();
}

}  // namespace

std::string realtime_report_json(const RealtimeLabReport& report) {
    return serialize(report, false);
}

std::string realtime_export_json(const RealtimeLabReport& report) {
    return serialize(report, true);
}

}  // namespace vtel
