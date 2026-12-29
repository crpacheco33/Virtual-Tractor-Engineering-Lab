#include "vtel/realtime_lab.hpp"

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

namespace vtel {

struct ExperimentController::Impl {
    mutable std::mutex mutex;
    ExperimentStatus status;
    RealtimeLabReport report;
    std::thread worker;
    std::atomic<bool> stop{false};
};

ExperimentController::ExperimentController() : impl_(new Impl) {
    impl_->report.capability = probe_rt_capability();
    impl_->report.model = run_scheduler_model();
    impl_->report.overload_model = run_scheduler_model(default_scheduler_config("overload"));
    impl_->report.modeled_inversion = run_modeled_priority_inversion();
    impl_->report.environment.kernel = impl_->report.capability.kernel;
    impl_->report.environment.cpu_count = impl_->report.capability.cpu_count;
    impl_->report.environment.loadavg = impl_->report.capability.loadavg;
    impl_->status = impl_->report.status;
}

ExperimentController::~ExperimentController() {
    shutdown();
    delete impl_;
}

bool ExperimentController::start(const ExperimentRequest& request, std::string& error) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->status.busy) {
        error = "a real-time experiment is already running";
        return false;
    }
    if (impl_->worker.joinable()) {
        impl_->worker.join();
    }
    impl_->stop.store(false);
    impl_->status.state = "running";
    impl_->status.progress_percent = 1;
    impl_->status.detail = "experiment started";
    impl_->status.busy = true;
    impl_->report.status = impl_->status;
    ExperimentController::Impl* impl = impl_;
    impl_->worker = std::thread([impl, request]() {
        {
            std::lock_guard<std::mutex> progress_lock(impl->mutex);
            impl->status.progress_percent = 10;
            impl->status.detail = "running deterministic models";
            impl->report.status = impl->status;
        }
        RealtimeLabReport result = run_realtime_lab(request);
        std::lock_guard<std::mutex> done_lock(impl->mutex);
        if (impl->stop.load()) {
            impl->status.state = "failed";
            impl->status.detail = "experiment stopped";
            impl->status.busy = false;
            impl->status.progress_percent = 100;
            impl->report.status = impl->status;
            return;
        }
        result.status.state = "completed";
        result.status.progress_percent = 100;
        result.status.detail = "experiment completed";
        result.status.busy = false;
        impl->report = std::move(result);
        impl->status = impl->report.status;
    });
    return true;
}

ExperimentStatus ExperimentController::status() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->status;
}

RealtimeLabReport ExperimentController::report() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    RealtimeLabReport copy = impl_->report;
    copy.status = impl_->status;
    if (!impl_->status.busy && copy.model.events.empty()) {
        copy.capability = probe_rt_capability();
        copy.model = run_scheduler_model();
        copy.overload_model = run_scheduler_model(default_scheduler_config("overload"));
        copy.modeled_inversion = run_modeled_priority_inversion();
    }
    return copy;
}

void ExperimentController::shutdown() {
    impl_->stop.store(true);
    if (impl_->worker.joinable()) {
        impl_->worker.join();
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->status.busy) {
        impl_->status.busy = false;
        impl_->status.state = "failed";
        impl_->status.detail = "experiment shut down";
    }
}

}  // namespace vtel
