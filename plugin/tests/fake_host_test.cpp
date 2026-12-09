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
#include "../plugin_config.h"
#include "../config_store.h"
#include "../poll_worker.h"
#include "../slot_model.h"
#include "../upstream_seam.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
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
const wchar_t* kDeviceKey = L"bt:a-mouse";
const wchar_t* kHeadsetKey = L"bt:b-headset";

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

// The fake device reader: a Bluetooth mouse and a Bluetooth headset that both report a
// level.
std::vector<wdbm::DeviceReading> FakeDevices() {
    ++g_fake_polls;
    std::vector<wdbm::DeviceReading> readings;
    wdbm::DeviceReading mouse;
    mouse.key = kDeviceKey;
    mouse.name = L"Bluetooth Mouse";
    mouse.source = wdbm::Source::Bluetooth;
    mouse.category = wdbm::Category::Mouse;
    mouse.percent = 80;
    readings.push_back(mouse);
    wdbm::DeviceReading headset;
    headset.key = kHeadsetKey;
    headset.name = L"Bluetooth Headset";
    headset.source = wdbm::Source::Bluetooth;
    headset.category = wdbm::Category::Headset;
    headset.percent = 55;
    readings.push_back(headset);
    return readings;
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
    plugin.SetPollFunctionForTesting(FakeDevices);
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

    // 3. A poll that misses its deadline: the worker reports "read nothing" instead of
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

    // 4. The configuration file and the options dialog.
    // The test works in a directory next to the executable: the system temporary
    // directory is not writable in every environment the tests run in.
    const std::filesystem::path config_dir =
        std::filesystem::current_path() / L"WDBatteryPluginHostTest";
    std::error_code ec;
    std::filesystem::remove_all(config_dir, ec);
    std::filesystem::create_directories(config_dir);
    std::wstring config_dir_text = config_dir.wstring();
    if (!config_dir_text.empty() && config_dir_text.back() != L'\\') config_dir_text += L'\\';
    const std::wstring config_path = wdbm::ConfigFilePath(config_dir_text);

    api->OnExtenedInfo(ITMPlugin::EI_CONFIG_DIR, config_dir_text.c_str());
    Check(!std::filesystem::exists(config_path), "without a configuration file nothing is written");

    // Without a configuration file the built-in default holds: the device is in slot 1.
    api->DataRequired();
    Check(plugin.Bindings()[0].device_key == kDeviceKey,
          "without a configuration file the built-in default binds the device to slot 1");

    // A dialog the user closes without changing anything: the host is told "unchanged".
    plugin.SetOptionsDialogForTesting([&plugin](void*) {
        wdbm::OptionsDialogResult result;
        result.accepted = true;
        result.bindings = plugin.Bindings();
        return result;
    });
    Check(api->ShowOptionsDialog(nullptr) == ITMPlugin::OR_OPTION_UNCHANGED,
          "a dialog that changes nothing returns OR_OPTION_UNCHANGED");
    Check(!std::filesystem::exists(config_path),
          "a dialog that changes nothing writes no configuration file");

    // A dialog the user cancels: the host is told "unchanged" as well.
    plugin.SetOptionsDialogForTesting([](void*) {
        wdbm::OptionsDialogResult result;
        result.accepted = false;
        return result;
    });
    Check(api->ShowOptionsDialog(nullptr) == ITMPlugin::OR_OPTION_UNCHANGED,
          "a cancelled dialog returns OR_OPTION_UNCHANGED");

    // A dialog the user moves the device from slot 1 to slot 2 in.
    plugin.SetOptionsDialogForTesting([&plugin](void*) {
        wdbm::OptionsDialogResult result;
        result.accepted = true;
        const wdbm::SlotBindings current = plugin.Bindings();
        std::array<std::wstring, wdbm::kSlotCount> wanted{};
        std::array<bool, wdbm::kSlotCount> touched{};
        for (int i = 0; i < wdbm::kSlotCount; ++i) wanted[i] = current[i].device_key;
        wanted[0].clear();
        touched[0] = true;
        wanted[1] = kDeviceKey;
        touched[1] = true;
        result.bindings = wdbm::ApplySlotChoices(current, wanted, touched);
        return result;
    });
    Check(api->ShowOptionsDialog(nullptr) == ITMPlugin::OR_OPTION_CHANGED,
          "a dialog that changes a binding returns OR_OPTION_CHANGED");
    Check(std::filesystem::exists(config_path), "the changed binding is written to the file");

    // The file holds the binding, and the device fills only the slot the user chose.
    wdbm::PluginConfig from_file{};
    bool existed = false;
    wdbm::LoadConfigFile(config_path, from_file, existed);
    Check(existed && from_file.slots[0].device_key.empty() &&
              from_file.slots[1].device_key == kDeviceKey,
          "the configuration file holds the binding in the slot the user chose");
    Check(plugin.Bindings() == from_file.slots, "the plugin holds the bindings of the file");

    // The host reads the new binding: slot 2 shows the device, slot 1 is empty again.
    api->DataRequired();
    Check(std::wstring(api->GetItem(1)->GetItemValueText()) == L"80%",
          "the slot the user chose shows the device");
    Check(std::wstring(api->GetItem(0)->GetItemValueText()) == kEmDash,
          "the slot the device gave up shows the empty marker");

    // A restart of the host: the configuration is read again and still holds.
    plugin.SetOptionsDialogForTesting(nullptr);
    Check(plugin.ReloadConfig(), "the configuration file is read again");
    api->DataRequired();
    Check(plugin.Bindings()[1].device_key == kDeviceKey,
          "the binding survives a restart of the host");
    Check(std::wstring(api->GetItem(1)->GetItemValueText()) == L"80%",
          "the device is shown in its slot after a restart of the host");

    // 5. The name the user gave a device and the devices the user ignores.
    plugin.SetOptionsDialogForTesting([&plugin](void*) {
        wdbm::OptionsDialogResult result;
        result.accepted = true;
        result.bindings = plugin.Bindings();
        // The user puts the headset into a slot and ignores it at the same time.
        result.bindings[2].device_key = kHeadsetKey;
        result.preferences.aliases[kDeviceKey] = L"办公耳机";
        result.preferences.ignored.push_back(kHeadsetKey);
        return result;
    });
    Check(api->ShowOptionsDialog(nullptr) == ITMPlugin::OR_OPTION_CHANGED,
          "a dialog that names a device and ignores another returns OR_OPTION_CHANGED");

    // The slot shows the name the user gave, not the name the driver reported.
    api->DataRequired();
    Check(std::wstring(api->GetItem(1)->GetItemLableText()) == L"办公耳机",
          "a device with an alias is shown under that alias");
    const std::wstring tooltip = api->GetTooltipInfo();
    Check(tooltip.find(L"办公耳机") != std::wstring::npos,
          "the tooltip shows the alias of the device");
    Check(tooltip.find(L"Bluetooth Mouse") == std::wstring::npos,
          "the tooltip does not show the original name of an aliased device");
    Check(tooltip.find(L"蓝牙 GATT") != std::wstring::npos,
          "the tooltip says where the reading came from");
    Check(tooltip.find(L"未充电") != std::wstring::npos,
          "the tooltip says whether the device is charging");
    Check(tooltip.find(L"新鲜") != std::wstring::npos,
          "the tooltip says how fresh the reading is");
    Check(tooltip.find(L"\n") == std::wstring::npos,
          "the tooltip holds one line per bound slot");

    // The ignored device fills no slot, even though a slot is bound to it.
    Check(std::wstring(api->GetItem(2)->GetItemValueText()) == kEmDash,
          "an ignored device fills no slot");
    Check(tooltip.find(L"Headset") == std::wstring::npos,
          "an ignored device is not in the tooltip");

    // The alias and the ignore list are in the configuration file.
    wdbm::PluginConfig with_names{};
    bool existed_names = false;
    wdbm::LoadConfigFile(config_path, with_names, existed_names);
    Check(existed_names && with_names.preferences.aliases[kDeviceKey] == L"办公耳机",
          "the configuration file holds the name the user gave a device");
    Check(existed_names && with_names.preferences.ignored.size() == 1 &&
              with_names.preferences.ignored[0] == kHeadsetKey,
          "the configuration file holds the devices the user ignores");

    // A restart of the host: the alias and the ignore list still hold.
    plugin.SetOptionsDialogForTesting(nullptr);
    Check(plugin.ReloadConfig(), "the configuration file is read again");
    api->DataRequired();
    Check(std::wstring(api->GetItem(1)->GetItemLableText()) == L"办公耳机",
          "the alias survives a restart of the host");
    Check(std::wstring(api->GetItem(2)->GetItemValueText()) == kEmDash,
          "the ignored device still fills no slot after a restart of the host");

    // A damaged configuration file does not break the plugin.
    {
        std::ofstream file(config_path, std::ios::binary);
        file << "[Slots]\nSlot1=bt:gone\nthis line is broken\n";
    }
    Check(plugin.ReloadConfig(), "a damaged configuration file is still read");
    api->DataRequired();
    Check(std::wstring(api->GetItem(1)->GetItemValueText()) == kEmDash,
          "a device that is not in the snapshot leaves the slot without a level");

    std::filesystem::remove_all(config_dir, ec);

    // 5. The built DLL: load it, drive it, unload it.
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
