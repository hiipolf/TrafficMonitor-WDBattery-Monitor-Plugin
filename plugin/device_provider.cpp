#include "device_provider.h"
#include "source_map.h"
#include "upstream_seam.h"

#include "devices.h"

#include <string>

namespace wdbm {

namespace {

Category CategoryFromKind(DeviceKind kind) {
    switch (kind) {
    case DeviceKind::Mouse: return Category::Mouse;
    case DeviceKind::Headset: return Category::Headset;
    case DeviceKind::Keyboard: return Category::Keyboard;
    case DeviceKind::Gamepad: return Category::Gamepad;
    case DeviceKind::Phone: return Category::Phone;
    case DeviceKind::Microphone: return Category::Microphone;
    case DeviceKind::Speaker: return Category::Speaker;
    default: return Category::Other;
    }
}

}  // namespace

int UpstreamPollCallCount() {
    return g_upstream_poll_entries;
}

std::vector<DeviceReading> PollDevices() {
    const std::vector<DeviceStatus> statuses = PollAllDevices();
    std::vector<DeviceReading> readings;
    readings.reserve(statuses.size());
    for (const DeviceStatus& s : statuses) {
        DeviceReading r;
        r.key = s.key;
        r.name = s.name;
        r.source = SourceFromVia(s.via);
        r.category = CategoryFromKind(s.kind);
        r.percent = s.percent;
        r.charging = s.charging;
        r.connected = s.connected;
        r.asleep = s.asleep;
        readings.push_back(std::move(r));
    }
    return readings;
}

}  // namespace wdbm
