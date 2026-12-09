#include "poll_worker.h"

#include <future>

namespace wdbm {

namespace {

std::uint64_t NowMs() {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

}  // namespace

PollWorker::PollWorker(PollFunction poll, unsigned interval_ms, unsigned timeout_ms)
    : poll_(std::move(poll)), interval_ms_(interval_ms), timeout_ms_(timeout_ms) {}

PollWorker::~PollWorker() {
    Stop();
}

void PollWorker::Start() {
    if (worker_.joinable()) return;
    stop_.store(false);
    worker_ = std::thread(&PollWorker::Run, this);
}

void PollWorker::Stop() {
    if (!worker_.joinable()) return;
    stop_.store(true);
    wake_.notify_all();
    worker_.join();
}

Snapshot PollWorker::Latest() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return latest_;
}

void PollWorker::RequestPoll() {
    poll_requested_.store(true);
    wake_.notify_all();
}

unsigned PollWorker::PollCount() const {
    return poll_count_.load();
}

void PollWorker::Publish(const std::vector<DeviceReading>& devices, bool timed_out) {
    std::lock_guard<std::mutex> lock(mutex_);
    latest_.tick = NowMs();
    latest_.published_at = std::chrono::system_clock::now();
    latest_.devices = devices;
    latest_.timed_out = timed_out;
    latest_.has_reading = !timed_out;
}

void PollWorker::PublishTimeout() {
    // The poll did not answer in time: the devices stay bound, but their level is unknown.
    std::lock_guard<std::mutex> lock(mutex_);
    latest_.tick = NowMs();
    latest_.published_at = std::chrono::system_clock::now();
    latest_.timed_out = true;
    for (DeviceReading& d : latest_.devices) {
        d.percent = -1;
        d.charging = false;
    }
}

void PollWorker::Run() {
    while (!stop_.load()) {
        ++poll_count_;

        std::promise<std::vector<DeviceReading>> promise;
        std::future<std::vector<DeviceReading>> future = promise.get_future();
        std::thread helper([this, &promise]() {
            std::vector<DeviceReading> result;
            try {
                if (poll_) result = poll_();
            } catch (...) {
                result.clear();
            }
            promise.set_value(std::move(result));
        });

        bool finished = false;
        std::vector<DeviceReading> result;
        if (future.wait_for(std::chrono::milliseconds(timeout_ms_)) == std::future_status::ready) {
            result = future.get();
            finished = true;
        } else {
            // The deadline passed: publish "read nothing" right away, so the host sees the
            // "?" form instead of an old value, then wait for the abandoned poll to return.
            PublishTimeout();
        }
        helper.join();
        if (finished) Publish(result, false);

        std::unique_lock<std::mutex> lock(mutex_);
        wake_.wait_for(lock, std::chrono::milliseconds(interval_ms_),
                       [this]() { return stop_.load() || poll_requested_.load(); });
        poll_requested_.store(false);
    }
}

}  // namespace wdbm
