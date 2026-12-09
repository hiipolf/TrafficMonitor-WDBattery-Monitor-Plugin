// The background poller.
//
// Every device read happens here, on a worker thread. The host only ever sees the latest
// snapshot, so a slow or unreachable device can never block the host (ADR 0001).
#pragma once

#include "slot_model.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace wdbm {

// The latest poll result.
struct Snapshot {
    std::uint64_t tick = 0;          // monotonic tick the snapshot was published at
    std::chrono::system_clock::time_point published_at{};  // the wall clock time of that poll
    std::vector<DeviceReading> devices;
    bool timed_out = false;          // the last poll did not finish within its deadline
    bool has_reading = false;        // at least one poll finished
};

// Reads every device. Blocking: it runs on the worker thread, never on a host thread.
using PollFunction = std::function<std::vector<DeviceReading>()>;

class PollWorker {
public:
    PollWorker(PollFunction poll, unsigned interval_ms, unsigned timeout_ms);
    ~PollWorker();
    PollWorker(const PollWorker&) = delete;
    PollWorker& operator=(const PollWorker&) = delete;

    void Start();
    void Stop();

    // The latest snapshot; a copy, so the caller never sees a half-written one.
    Snapshot Latest() const;

    // Asks for a poll right away instead of waiting for the interval.
    void RequestPoll();

    // How many polls were started (the tests use it to prove that the host triggers none).
    unsigned PollCount() const;

private:
    void Run();
    void Publish(const std::vector<DeviceReading>& devices, bool timed_out);
    void PublishTimeout();

    PollFunction poll_;
    unsigned interval_ms_;
    unsigned timeout_ms_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::thread worker_;
    std::atomic<bool> stop_{ false };
    std::atomic<bool> poll_requested_{ false };
    std::atomic<unsigned> poll_count_{ 0 };
    Snapshot latest_;
};

}  // namespace wdbm
