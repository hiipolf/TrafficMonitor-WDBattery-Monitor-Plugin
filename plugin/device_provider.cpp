#include "device_provider.h"
#include "upstream_seam.h"

namespace wdbm {

int DeviceProvider::UpstreamPollCallCount() {
    return g_upstream_poll_entries;
}

std::vector<DeviceStatus> DeviceProvider::Poll() {
    return PollAllDevices();
}

}  // namespace wdbm
