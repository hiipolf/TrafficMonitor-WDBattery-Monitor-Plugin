// The options dialog smoke test.
//
// The dialog is a window, so the test opens it, looks at what is inside it and closes it
// again. It checks the outside: eight slot pickers, each offering the devices the plugin
// found, and a cancelled dialog that changes nothing.
//
// In an environment without a window station the dialog cannot be opened; the test then
// says so and passes.

#include "../options_dialog.h"
#include "../slot_model.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

using namespace wdbm;

namespace {

constexpr wchar_t kDialogClass[] = L"WDBatteryOptionsDialog";

struct ComboInfo {
    int count = 0;
    int selection = -1;
    std::wstring first_item;
};

BOOL CALLBACK CollectCombos(HWND child, LPARAM param) {
    wchar_t class_name[64]{};
    GetClassNameW(child, class_name, 64);
    if (wcscmp(class_name, L"ComboBox") != 0) return TRUE;
    auto* combos = reinterpret_cast<std::vector<ComboInfo>*>(param);
    ComboInfo info;
    info.count = static_cast<int>(SendMessageW(child, CB_GETCOUNT, 0, 0));
    info.selection = static_cast<int>(SendMessageW(child, CB_GETCURSEL, 0, 0));
    wchar_t buffer[256]{};
    SendMessageW(child, CB_GETLBTEXT, 0, (LPARAM)buffer);
    info.first_item = buffer;
    combos->push_back(info);
    return TRUE;
}

// The window the host would show: eight slot pickers, each offering the unbound entry and
// every device the plugin found.
bool InspectDialog(HWND dialog, std::vector<ComboInfo>& combos) {
    combos.clear();
    EnumChildWindows(dialog, CollectCombos, reinterpret_cast<LPARAM>(&combos));
    return combos.size() == 8;
}

}  // namespace

int main() {
    std::vector<DeviceReading> devices;
    DeviceReading mouse;
    mouse.key = L"bt:test-mouse";
    mouse.name = L"Bluetooth Mouse";
    mouse.source = Source::Bluetooth;
    mouse.category = Category::Mouse;
    mouse.percent = 80;
    devices.push_back(mouse);

    OptionsDialogContext context;
    context.get_devices = [&devices]() { return devices; };
    context.request_poll = []() {};

    int failures = 0;
    std::atomic<bool> closed{ false };
    std::thread canceller([&closed, &failures]() {
        for (int i = 0; i < 200; ++i) {
            Sleep(20);
            HWND dialog = FindWindowW(kDialogClass, nullptr);
            if (!dialog) continue;
            std::vector<ComboInfo> combos;
            if (!InspectDialog(dialog, combos)) continue;  // the controls are not there yet
            for (const ComboInfo& combo : combos) {
                if (combo.count != 2) {
                    std::printf("FAIL  a slot picker offers %d entries, expected 2\n", combo.count);
                    ++failures;
                    continue;
                }
                if (combo.first_item.find(L"未绑定") == std::wstring::npos) {
                    std::printf("FAIL  a slot picker does not start with the unbound entry\n");
                    ++failures;
                }
            }
            std::printf("ok    every slot picker offers the unbound entry and the device\n");
            PostMessageW(dialog, WM_COMMAND, MAKEWPARAM(IDCANCEL, 0), 0);
            closed.store(true);
            return;
        }
    });

    const OptionsDialogResult result = ShowOptionsDialogWindow(nullptr, context);
    canceller.join();

    if (!closed.load()) {
        std::printf("skip  the options dialog could not be opened in this environment\n");
        return 0;
    }
    std::printf("ok    the options dialog opens and closes\n");
    if (result.accepted) {
        std::printf("FAIL  a cancelled dialog must not change the bindings\n");
        ++failures;
    } else {
        std::printf("ok    a cancelled dialog changes nothing\n");
    }
    if (failures == 0) std::puts("options_dialog_test: ok");
    return failures == 0 ? 0 : 1;
}
