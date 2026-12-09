// Loads the built plugin DLL the way the host does and looks at the driver set.
//
// Two things are checked:
//  - the host contract: the DLL loads, the export is there, the items are the eight
//    slots, and a poll over the real drivers does not crash;
//  - the driver set: the binary holds the keys and the channel texts of the four
//    vendor drivers (Logitech, SteelSeries, Razer, Corsair) and of the generic HID
//    driver, so the 2.4 GHz drivers really are in the product.
//
// Usage: dll_load_test.exe [path to WDBatteryPlugin.dll]

#include "../PluginInterface.h"

#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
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

// The binary as bytes, so a wide string can be looked for in it.
std::vector<char> ReadFile(const std::wstring& path) {
    std::vector<char> bytes;
    std::ifstream file(path, std::ios::binary);
    if (!file) return bytes;
    file.seekg(0, std::ios::end);
    const std::streamoff size = file.tellg();
    file.seekg(0, std::ios::beg);
    if (size <= 0) return bytes;
    bytes.resize(static_cast<size_t>(size));
    file.read(bytes.data(), size);
    if (!file) bytes.clear();
    return bytes;
}

// A wide string is in the binary when its UTF-16 bytes are.
bool ContainsWide(const std::vector<char>& bytes, const wchar_t* text) {
    if (bytes.empty()) return false;
    const std::string needle(reinterpret_cast<const char*>(text),
                             wcslen(text) * sizeof(wchar_t));
    const std::string haystack(bytes.begin(), bytes.end());
    return haystack.find(needle) != std::string::npos;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    std::wstring dll_path = L"build_plugin\\WDBatteryPlugin.dll";
    if (argc > 1) dll_path = argv[1];

    // The driver set: the keys and the channel texts of the drivers that are not
    // reachable on this machine, so the 2.4 GHz paths are in the product.
    const std::vector<char> bytes = ReadFile(dll_path);
    Check(!bytes.empty(), "the plugin DLL can be read");
    Check(ContainsWide(bytes, L"logi:"), "the Logitech driver is in the DLL");
    Check(ContainsWide(bytes, L"steelseries:"), "the SteelSeries driver is in the DLL");
    Check(ContainsWide(bytes, L"razer:"), "the Razer driver is in the DLL");
    Check(ContainsWide(bytes, L"corsair:"), "the Corsair driver is in the DLL");
    Check(ContainsWide(bytes, L"hid:"), "the generic HID driver is in the DLL");
    Check(ContainsWide(bytes, L"Logitech receiver"), "the Logitech channel text is in the DLL");
    Check(ContainsWide(bytes, L"Razer receiver"), "the Razer channel text is in the DLL");
    Check(ContainsWide(bytes, L"UWB base station"), "the SteelSeries base station text is in the DLL");

    // The host contract: load the DLL, find the export, use the plugin.
    HMODULE module = LoadLibraryW(dll_path.c_str());
    Check(module != nullptr, "the host can load the plugin DLL");
    if (module == nullptr) {
        std::printf("%d checks, %d failures\n", g_checks, g_failures);
        return 1;
    }

    using GetInstance = ITMPlugin* (*)();
    GetInstance get_instance =
        reinterpret_cast<GetInstance>(GetProcAddress(module, "TMPluginGetInstance"));
    Check(get_instance != nullptr, "the DLL exports TMPluginGetInstance");
    if (get_instance == nullptr) {
        std::printf("%d checks, %d failures\n", g_checks, g_failures);
        return 1;
    }

    ITMPlugin* plugin = get_instance();
    Check(plugin != nullptr, "the plugin instance is there");
    Check(plugin->GetAPIVersion() >= 7, "the plugin reports a supported API version");
    const wchar_t* name = plugin->GetInfo(ITMPlugin::TMI_NAME);
    Check(name != nullptr && name[0] != L'\0', "the plugin has a name");

    int items = 0;
    for (int index = 0;; ++index) {
        IPluginItem* item = plugin->GetItem(index);
        if (item == nullptr) break;
        ++items;
        if (items > 64) break;
        Check(item->GetItemId() != nullptr && item->GetItemValueText() != nullptr,
              "every item has an id and a value");
    }
    Check(items == 8, "the plugin exposes exactly eight slots");

    // The real drivers run: the poller reads the devices of this machine in the
    // background. A crash here is a crash of the driver set.
    plugin->OnInitialize(nullptr);
    Sleep(4000);
    plugin->DataRequired();
    Check(plugin->GetTooltipInfo() != nullptr, "the plugin returns a tooltip after a poll");

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    // The worker thread is still polling the devices, so the DLL is not unloaded here:
    // the process exit cleans up.
    return g_failures == 0 ? 0 : 1;
}
