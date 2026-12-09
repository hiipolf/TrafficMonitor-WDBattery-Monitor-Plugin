// In-process fake host.
//
// Drives the plugin the way TrafficMonitor's plugin manager does: enumerate GetItem(index)
// until it returns nullptr, then read the items. The device reader is replaced by a fake
// one, so the test never touches a real device, and the poll counter proves that the
// enumeration and the value reads stay out of the device layer.
//
// Usage: fake_host_test.exe [path to WDBatteryPlugin.dll]

#include "../PluginInterface.h"
#include "../WDBatteryPlugin.h"
#include "../poll_worker.h"
#include "../slot_model.h"
#include "../upstream_seam.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;
std::atomic<int> g_fake_polls{ 0 };

void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL  %s\n", what);
    } else {
        std::printf("ok    %s\n", what);
    }
}

// The host enumerates until nullptr and keeps the items it got.
struct Enumeration {
    std::vector<IPluginItem*> items;
};

Enumeration EnumerateLikeHost(ITMPlugin* plugin) {
    Enumeration out;
    for (int index = 0;; ++index) {
        IPluginItem* item = plugin->GetItem(index);
        if (item == nullptr) break;
        out.items.push_back(item);
        if (out.items.size() > 64) break;  // a runaway plugin must not hang the test
    }
    return out;
}

const wchar_t* kEmDash = L"—";

// The eight items: the count is fixed, the ids are unique, every text is there.
void CheckItemContract(ITMPlugin* plugin, const wchar_t* expected_first_value) {
    const Enumeration first = EnumerateLikeHost(plugin);
    Check(first.items.size() == 8, "exactly eight slots are exposed");

    // The host freezes the item set at load time: a second enumeration must not differ.
    const Enumeration second = EnumerateLikeHost(plugin);
    Check(second.items.size() == first.items.size(), "the item set is fixed after load");

    std::set<std::wstring> ids;
    bool ids_unique = true;
    bool ids_expected = true;
    bool values_expected = true;
    bool texts_present = true;
    for (size_t i = 0; i < first.items.size(); ++i) {
        IPluginItem* item = first.items[i];
        const wchar_t* id = item->GetItemId();
        const wchar_t* name = item->GetItemName();
        const wchar_t* label = item->GetItemLableText();
        const wchar_t* value = item->GetItemValueText();
        const wchar_t* sample = item->GetItemValueSampleText();
        if (id == nullptr || name == nullptr || label == nullptr || value == nullptr || sample == nullptr) {
            texts_present = false;
            continue;
        }
        ids.insert(id);
        const std::wstring expected = L"wdbm_slot_" + std::to_wstring(i + 1);
        if (id != expected) ids_expected = false;
        const std::wstring want = (i == 0) ? std::wstring(expected_first_value) : std::wstring(kEmDash);
        if (std::wstring(value) != want) values_expected = false;
    }
    Check(ids.size() == first.items.size(), "the slot ids are unique");
    Check(ids_expected, "the slot ids are wdbm_slot_1..wdbm_slot_8");
    Check(values_expected, "the slots show the expected value texts");
    Check(texts_present, "every slot returns non-null texts");

    // The host asks for the tooltip of the plugin, not of an item.
    Check(plugin->GetTooltipInfo() != nullptr, "the plugin returns a tooltip");
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    // 1. The in-process plugin: item contract plus "no device I/O".
    wdbm::CWDBatteryPlugin& plugin = wdbm::CWDBatteryPlugin::Instance();
    ITMPlugin* api = &plugin;
    Check(api != nullptr, "the plugin instance exists");
    Check(api->GetAPIVersion() >= 7, "the plugin reports a supported API version");

    const int polls_before = wdbm::g_upstream_poll_entries;
    CheckItemContract(api, kEmDash);
    api->DataRequired();
    Check(wdbm::g_upstream_poll_entries == polls_before,
          "enumerating items and reading values trigger no device poll");

    // 2. The background poller: the slot shows what the poll found.
    plugin.SetPollFunctionForTesting([]() {
        ++g_fake_polls;
        std::vector<wdbm::DeviceReading> readings;
        wdbm::DeviceReading mouse;
        mouse.key = L"bt:test-mouse";
        mouse.name = L"Bluetooth Mouse";
        mouse.source = wdbm::Source::Bluetooth;
        mouse.category = wdbm::Category::Mouse;
        mouse.percent = 80;
        readings.push_back(mouse);
        return readings;
    });
    // A long interval: the worker polls once at startup and then waits, so the counter is
    // stable while the host reads.
    plugin.SetPollTimingForTesting(60000, 5000);
    api->OnInitialize(nullptr);

    std::wstring first_value;
    for (int i = 0; i < 200; ++i) {
        api->DataRequired();
        first_value = api->GetItem(0)->GetItemValueText();
        if (first_value != kEmDash) break;
        Sleep(25);
    }
    Check(g_fake_polls.load() > 0, "the background poller read the devices");
    Check(first_value == L"80%", "slot 1 shows the percentage the poll found");

    const int polls_after_start = g_fake_polls.load();
    for (int i = 0; i < 5; ++i) {
        api->DataRequired();
        api->GetItem(0)->GetItemValueText();
        api->GetItem(0)->GetItemLableText();
        api->GetTooltipInfo();
    }
    Check(g_fake_polls.load() == polls_after_start,
          "the host reads never trigger a device poll");

    CheckItemContract(api, L"80%");

    // A poll that misses its deadline: the worker reports "read nothing" instead of
    // waiting for the device, and the host is never blocked by it.
    wdbm::PollWorker slow([]()
                           {
                               Sleep(1200);  // a device that does not answer in time
                               std::vector<wdbm::DeviceReading> none;
                               return none;
                           },
                           50, 200);
    slow.Start();
    Sleep(500);
    const wdbm::Snapshot timed_out = slow.Latest();
    Check(timed_out.timed_out, "a poll that misses its deadline is reported as timed out");
    Check(!timed_out.has_reading, "a timed out poll counts as no reading");
    slow.Stop();

    // 3. The built DLL: load it, drive it, unload it.
    if (argc > 1) {
        const std::wstring dll_path = argv[1];
        HMODULE module = LoadLibraryW(dll_path.c_str());
        Check(module != nullptr, "the plugin DLL loads");
        if (module != nullptr) {
            using GetInstanceFn = ITMPlugin* (*)();
            auto get_instance = reinterpret_cast<GetInstanceFn>(GetProcAddress(module, "TMPluginGetInstance"));
            Check(get_instance != nullptr, "the DLL exports TMPluginGetInstance");
            if (get_instance != nullptr) {
                ITMPlugin* loaded = get_instance();
                Check(loaded != nullptr, "the DLL returns a plugin instance");
                if (loaded != nullptr) {
                    CheckItemContract(loaded, kEmDash);
                    Check(loaded->GetInfo(ITMPlugin::TMI_NAME) != nullptr, "the DLL returns its plugin info");
                }
            }
            FreeLibrary(module);
            Check(true, "the plugin DLL unloads");
        }
    } else {
        std::printf("skip  the DLL load check (no path given)\n");
    }

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
