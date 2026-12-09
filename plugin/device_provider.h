// Access to the upstream device layer.
//
// Poll() is blocking (one or two seconds, longer when a Bluetooth device is unreachable),
// so it must only be called from the worker thread; the host calls the item getters on its
// own thread and those must never poll (ADR 0001).
#pragma once

#include "slot_model.h"

#include <vector>

namespace wdbm {

// Reads every device through the upstream device layer and returns the readings.
std::vector<DeviceReading> PollDevices();

// The number of times the upstream poll path was entered. Upstream calls
// battery_history::KeysAtStartup() exactly once per poll, so this counter observes the
// upstream poll path itself (see upstream_seam.h).
int UpstreamPollCallCount();

}  // namespace wdbm
