#include "vtel/realtime_lab.hpp"

#include "vtel/json_util.hpp"

#include <sstream>

namespace vtel {
namespace {

void append_native(std::ostringstream& out, const NativeExperimentReport& report) {
    out << '{'
        << "\"ran\":" << (report.ran ? "true" : "false") << ','
        << "\"skipped\":" << (report.skipped ? "true" : "false") << ','
        << "\"skip_reason\":\"" << json_escape(report.skip_reason) << "\","
        << "\"policy\":\"" << json_escape(report.policy) << "\","
        << "\"provenance\":\"" << json_escape(report.provenance) << "\","
        << "\"clock_domain\":\"" << json_escape(report.clock_domain) << "\","
        << "\"affinity_pinned\":" << (report.affinity_pinned ? "true" : "false") << ','
        << "\"cpu\":" << report.cpu << ','
        << "\"period_us\":" << report.period_us << ','
        << "\"cycles\":" << report.cycles << ','
        << "\"min_latency_ns\":" << report.min_latency_ns << ','
        << "\"avg_latency_ns\":" << report.avg_latency_ns << ','
        << "\"max_latency_ns\":" << report.max_latency_ns << ','
        << "\"jitter_ns\":" << report.jitter_ns << ','
        << "\"max_execution_ns\":" << report.max_execution_ns << ','
        << "\"deadline_misses\":" << report.deadline_misses << ','
        << "\"wcet_claimed\":false,"
        << "\"notes\":\"" << json_escape(report.notes) << "\""
        << '}';
}

void append_inversion(std::ostringstream& out, const InversionReport& report) {
    out << '{'
        << "\"ran\":" << (report.ran ? "true" : "false") << ','
        << "\"skipped\":" << (report.skipped ? "true" : "false") << ','
        << "\"skip_reason\":\"" << json_escape(report.skip_reason) << "\","
        << "\"provenance\":\"" << json_escape(report.provenance) << "\","
        << "\"clock_domain\":\"" << json_escape(report.clock_domain) << "\","
        << "\"high_wait_without_inherit_ns\":" << report.high_wait_without_inherit_ns << ','
        << "\"high_wait_with_inherit_ns\":" << report.high_wait_with_inherit_ns << ','
        << "\"inheritance_reduced_wait\":" << (report.inheritance_reduced_wait ? "true" : "false") << ','
        << "\"notes\":\"" << json_escape(report.notes) << "\""
        << '}';
}

}  // namespace

std::string realtime_report_json(const RealtimeLabReport& report) {
    std::ostringstream out;
    out << '{'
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
        << "\"kernel\":\"" << json_escape(report.capability.kernel) << "\""
        << "},"
        << "\"model\":{"
        << "\"provenance\":\"" << json_escape(report.model.provenance) << "\","
        << "\"clock_domain\":\"" << json_escape(report.model.clock_domain) << "\","
        << "\"deadline_misses\":" << report.model.deadline_misses << ','
        << "\"notes\":\"" << json_escape(report.model.notes) << "\","
        << "\"events\":[";
    const std::size_t event_limit = report.model.events.size() < 24 ? report.model.events.size() : 24;
    for (std::size_t i = 0; i < event_limit; ++i) {
        if (i != 0) {
            out << ',';
        }
        const auto& event = report.model.events[i];
        out << "{\"simulation_time_ns\":\"" << event.simulation_time_ns << "\","
            << "\"task\":\"" << json_escape(event.task) << "\","
            << "\"state\":\"" << json_escape(event.state) << "\","
            << "\"priority\":" << event.priority << '}';
    }
    out << "]},\"normal\":";
    append_native(out, report.normal);
    out << ",\"affinity\":";
    append_native(out, report.affinity);
    out << ",\"fifo\":";
    append_native(out, report.fifo);
    out << ",\"rr\":";
    append_native(out, report.rr);
    out << ",\"modeled_inversion\":";
    append_inversion(out, report.modeled_inversion);
    out << ",\"native_inversion\":";
    append_inversion(out, report.native_inversion);
    out << '}';
    return out.str();
}

}  // namespace vtel
