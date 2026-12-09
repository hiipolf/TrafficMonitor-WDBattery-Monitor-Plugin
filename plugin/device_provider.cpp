#include "device_provider.h"
#include "source_map.h"
#include "upstream_seam.h"

#include "devices.h"
#include "drivers/ble_adverts.h"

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

std::vector<DeviceReading> PollDevices(const std::vector<FastPairBinding>& fast_pair) {
    // The upstream watcher is the one that receives the Bluetooth advertisements, and it
    // is started here as well: a device that reports its level only in the Fast Pair
    // advertisement may never be enumerated as a headset, and without the watcher its
    // levels never arrive.
    EnsureBleWatcher();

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

    // The Fast Pair groups the user named: every group adds the three parts of the
    // device, so each of them can fill a slot of its own.
    for (const FastPairPartReading& part : FastPairPartReadings(fast_pair, FastPairSources())) {
        DeviceReading r;
        r.key = part.key;
        r.name = part.name;
        r.source = Source::FastPair;
        r.category = Category::Headset;
        r.percent = part.percent;
        r.charging = part.charging;
        r.connected = part.connected;
        r.asleep = false;
        readings.push_back(std::move(r));
    }
    return readings;
}

}  // namespace wdbm
