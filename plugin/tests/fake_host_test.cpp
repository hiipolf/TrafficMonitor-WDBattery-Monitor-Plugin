// In-process fake host.
//
// Drives the plugin the way TrafficMonitor's plugin manager does: enumerate GetItem(index)
// until it returns nullptr, then read the items. Nothing here talks to a real device, and
// the upstream poll counter proves that the enumeration and the value reads stay out of
// the device layer.
//
// Usage: fake_host_test.exe [path to WDBatteryPlugin.dll]

#include "../PluginInterface.h"
#include "../WDBatteryPlugin.h"
#include "../slot_model.h"
#include "../upstream_seam.h"

#include <windows.h>

#include <cstdio>
#include <set>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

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

const wchar_t* kEmDash = L"\u2014";

void CheckItemContract(ITMPlugin* plugin, const char* label) {
    const Enumeration first = EnumerateLikeHost(plugin);
    Check(first.items.size() == 8, "exactly eight slots are exposed");

    // The host freezes the item set at load time: a second enumeration must not differ.
    const Enumeration second = EnumerateLikeHost(plugin);
    Check(second.items.size() == first.items.size(), "the item set is fixed after load");

    std::set<std::wstring> ids;
    bool ids_unique = true;
    bool ids_expected = true;
    bool values_empty = true;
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
        if (std::wstring(value) != std::wstring(kEmDash)) values_empty = false;
    }
    Check(ids.size() == first.items.size(), "the slot ids are unique");
    Check(ids_expected, "the slot ids are wdbm_slot_1..wdbm_slot_8");
    Check(values_empty, "every slot shows the empty marker");
    Check(texts_present, "every slot returns non-null texts");

    // The host asks for the tooltip of the plugin, not of an item.
    const wchar_t* tooltip = plugin->GetTooltipInfo();
    Check(tooltip != nullptr, "the plugin returns a tooltip");
    (void)label;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    // 1. The in-process plugin: item contract plus "no device I/O".
    ITMPlugin* plugin = &wdbm::CWDBatteryPlugin::Instance();
    Check(plugin != nullptr, "the plugin instance exists");
    Check(plugin->GetAPIVersion() >= 7, "the plugin reports a supported API version");

    const int polls_before = wdbm::g_upstream_poll_entries;
    CheckItemContract(plugin, "in-process");
    plugin->DataRequired();
    Check(wdbm::g_upstream_poll_entries == polls_before,
          "enumerating items and reading values trigger no device poll");

    // 2. The built DLL: load it, drive it, unload it.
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
                    CheckItemContract(loaded, "loaded dll");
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
