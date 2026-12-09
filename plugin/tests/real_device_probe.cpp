// Real-device probe.
//
// Reads the devices once through the upstream device layer and prints what it found. It is
// a development tool: it answers "does this machine have a device the plugin can read?"
// without a host in the way. The README's "already tested" column is based on its output.
//
//   real_device_probe.exe            list the devices the plugin can read
//   real_device_probe.exe --plugin   drive the plugin itself and print what slot 1 shows

#include <windows.h>

#include "../WDBatteryPlugin.h"
#include "../device_provider.h"
#include "../slot_model.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {

void ListDevices() {
    const std::vector<wdbm::DeviceReading> readings = wdbm::PollDevices();
    std::printf("upstream poll entries: %d\n", wdbm::UpstreamPollCallCount());
    std::printf("devices: %zu\n", readings.size());
    for (const wdbm::DeviceReading& d : readings) {
        std::wprintf(L"%s | %s | %s | %s | %d%% | charging=%d | connected=%d\n", d.key.c_str(),
                     d.name.c_str(), wdbm::SourceText(d.source).c_str(),
                     wdbm::CategoryText(d.category).c_str(), d.percent, d.charging ? 1 : 0,
                     d.connected ? 1 : 0);
    }
}

// Drives the plugin the way the host does: start it, wait for the first poll, read the
// slots. The value texts come from the snapshot, never from a device read.
void DrivePlugin() {
    wdbm::CWDBatteryPlugin& plugin = wdbm::CWDBatteryPlugin::Instance();
    ITMPlugin* api = &plugin;
    plugin.SetPollTimingForTesting(60000, 20000);
    api->OnInitialize(nullptr);

    std::wstring first;
    for (int i = 0; i < 240; ++i) {
        api->DataRequired();
        first = api->GetItem(0)->GetItemValueText();
        if (first != L"—") break;
        Sleep(50);
    }
    std::wprintf(L"slot 1 value: %s\n", first.c_str());
    for (int i = 0; i < wdbm::kSlotCount; ++i) {
        const std::wstring value = api->GetItem(i)->GetItemValueText();
        std::wprintf(L"slot %d: id=%s value=%s label=%s first=U+%04X\n", i + 1, api->GetItem(i)->GetItemId(),
                     value.c_str(), api->GetItem(i)->GetItemLableText(),
                     value.empty() ? 0u : (unsigned)value[0]);
    }
    std::wprintf(L"tooltip: %s\n", api->GetTooltipInfo());
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc > 1 && wcscmp(argv[1], L"--plugin") == 0) {
        DrivePlugin();
        return 0;
    }
    ListDevices();
    return 0;
}
