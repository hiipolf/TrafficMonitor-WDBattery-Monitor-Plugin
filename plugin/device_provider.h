// Access to the upstream device layer.
//
// Poll() is blocking (one or two seconds), so it must only be called from a background
// thread; the host calls the item getters on its own thread and those must never poll
// (ADR 0001).
#pragma once

#include <vector>

#include "devices.h"

namespace wdbm {

struct DeviceProvider {
    // Number of times the upstream poll entry point was entered (see upstream_seam.h).
    static int UpstreamPollCallCount();

    // Wraps the upstream poll. Blocking: call from a worker thread only.
    static std::vector<DeviceStatus> Poll();
};

}  // namespace wdbm
