#include "options_dialog.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace wdbm {
namespace {

constexpr wchar_t kWindowClass[] = L"WDBatteryOptionsDialog";
constexpr UINT_PTR kRefreshTimer = 1;
constexpr int kTimerIntervalMs = 500;
constexpr int kRefreshButtonId = 1001;

struct DialogState {
    OptionsDialogContext context;
    OptionsDialogResult result;
    std::array<HWND, kSlotCount> combos{};
    HWND status = nullptr;
    std::vector<DeviceReading> devices;
    std::vector<std::wstring> keys;  // the key of every combo item; "" is the unbound entry
};

DialogState* State(HWND hwnd) {
    return reinterpret_cast<DialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

void SetControlFont(HWND control) {
    if (control) SendMessageW(control, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
}

std::wstring DeviceLabel(const DeviceReading& device) {
    SlotState state;
    state.bound = true;
    state.percent = device.percent;
    state.charging = device.charging;
    std::wstring label = device.name.empty() ? std::wstring(L"(未命名设备)") : device.name;
    label += L"  ·  ";
    label += SourceText(device.source);
    label += L"  ·  ";
    label += CategoryText(device.category);
    label += L"  ·  ";
    label += SlotValueText(state);
    return label;
}

// Puts the devices into the combos, keeping the selection of every slot.
void RebuildCombos(DialogState* state) {
    std::array<std::wstring, kSlotCount> selected{};
    for (int i = 0; i < kSlotCount; ++i) {
        const int selection = static_cast<int>(SendMessageW(state->combos[i], CB_GETCURSEL, 0, 0));
        selected[i] = (selection >= 0 && selection < static_cast<int>(state->keys.size()))
                          ? state->keys[selection]
                          : std::wstring();
    }

    state->keys.clear();
    state->keys.push_back(L"");  // the unbound entry
    for (const DeviceReading& device : state->devices) state->keys.push_back(device.key);

    for (int i = 0; i < kSlotCount; ++i) {
        SendMessageW(state->combos[i], CB_RESETCONTENT, 0, 0);
        SendMessageW(state->combos[i], CB_ADDSTRING, 0, (LPARAM)L"（未绑定）");
        for (const DeviceReading& device : state->devices) {
            const std::wstring label = DeviceLabel(device);
            SendMessageW(state->combos[i], CB_ADDSTRING, 0, (LPARAM)label.c_str());
        }
        int selection = 0;
        for (size_t k = 0; k < state->keys.size(); ++k) {
            if (state->keys[k] == selected[i]) {
                selection = static_cast<int>(k);
                break;
            }
        }
        SendMessageW(state->combos[i], CB_SETCURSEL, selection, 0);
    }
}

// Reads the devices of the latest snapshot and updates the combos when they changed.
void RefreshDevices(DialogState* state) {
    const std::vector<DeviceReading> devices =
        state->context.get_devices ? state->context.get_devices() : std::vector<DeviceReading>();

    std::vector<std::wstring> labels;
    labels.reserve(devices.size());
    for (const DeviceReading& device : devices) labels.push_back(DeviceLabel(device));

    bool changed = labels.size() != state->devices.size();
    if (!changed) {
        for (size_t i = 0; i < labels.size(); ++i) {
            if (labels[i] != DeviceLabel(state->devices[i])) {
                changed = true;
                break;
            }
        }
    }
    state->devices = devices;
    if (changed) RebuildCombos(state);

    const std::wstring status = L"已发现 " + std::to_wstring(devices.size()) + L" 个设备";
    if (state->status) SetWindowTextW(state->status, status.c_str());
}

// Reads the combos and hands the choices back to the shell.
void Apply(DialogState* state) {
    std::array<std::wstring, kSlotCount> wanted{};
    std::array<bool, kSlotCount> touched{};
    for (int i = 0; i < kSlotCount; ++i) {
        const int selection = static_cast<int>(SendMessageW(state->combos[i], CB_GETCURSEL, 0, 0));
        wanted[i] = (selection >= 0 && selection < static_cast<int>(state->keys.size()))
                        ? state->keys[selection]
                        : std::wstring();
        touched[i] = wanted[i] != state->context.initial_bindings[i].device_key;
    }
    state->result.accepted = true;
    state->result.bindings = ApplySlotChoices(state->context.initial_bindings, wanted, touched);
}

LRESULT CALLBACK DialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)create->lpCreateParams);
        return TRUE;
    }
    DialogState* state = State(hwnd);
    if (!state) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
        case WM_CREATE: {
            HINSTANCE inst = GetModuleHandleW(nullptr);
            const int dpi = GetDpiForWindow(hwnd);
            auto scale = [dpi](int value) { return MulDiv(value, dpi, 96); };

            HWND title = CreateWindowExW(0, L"STATIC", L"把设备指派给槽位：",
                                        WS_CHILD | WS_VISIBLE, scale(16), scale(14), scale(200), scale(20),
                                        hwnd, nullptr, inst, nullptr);
            SetControlFont(title);

            for (int i = 0; i < kSlotCount; ++i) {
                const int y = scale(44 + i * 28);
                const std::wstring label = L"槽位 " + std::to_wstring(i + 1);
                HWND text = CreateWindowExW(0, L"STATIC", label.c_str(),
                                            WS_CHILD | WS_VISIBLE, scale(16), y, scale(70), scale(20),
                                            hwnd, nullptr, inst, nullptr);
                SetControlFont(text);
                HWND combo = CreateWindowExW(0, L"COMBOBOX", L"",
                                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
                                            scale(92), y - scale(3), scale(390), scale(240),
                                            hwnd, (HMENU)(INT_PTR)(200 + i), inst, nullptr);
                SetControlFont(combo);
                state->combos[i] = combo;
            }

            state->status = CreateWindowExW(0, L"STATIC", L"",
                                            WS_CHILD | WS_VISIBLE, scale(16), scale(276), scale(300), scale(20),
                                            hwnd, nullptr, inst, nullptr);
            SetControlFont(state->status);

            HWND refresh = CreateWindowExW(0, L"BUTTON", L"刷新设备",
                                           WS_CHILD | WS_VISIBLE | WS_TABSTOP, scale(16), scale(306), scale(90), scale(28),
                                           hwnd, (HMENU)(INT_PTR)kRefreshButtonId, inst, nullptr);
            HWND ok = CreateWindowExW(0, L"BUTTON", L"确定",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                      scale(276), scale(306), scale(90), scale(28),
                                      hwnd, (HMENU)(INT_PTR)IDOK, inst, nullptr);
            HWND cancel = CreateWindowExW(0, L"BUTTON", L"取消",
                                          WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                          scale(376), scale(306), scale(90), scale(28),
                                          hwnd, (HMENU)(INT_PTR)IDCANCEL, inst, nullptr);
            SetControlFont(refresh);
            SetControlFont(ok);
            SetControlFont(cancel);

            SetTimer(hwnd, kRefreshTimer, kTimerIntervalMs, nullptr);
            RefreshDevices(state);
            return 0;
        }
        case WM_TIMER:
            if (wp == kRefreshTimer) {
                RefreshDevices(state);
                return 0;
            }
            break;
        case WM_COMMAND: {
            const int id = LOWORD(wp);
            if (id == IDOK) {
                Apply(state);
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == IDCANCEL) {
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == kRefreshButtonId) {
                if (state->context.request_poll) state->context.request_poll();
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, kRefreshTimer);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

OptionsDialogResult ShowOptionsDialogWindow(void* hParent, const OptionsDialogContext& context) {
    HWND owner = static_cast<HWND>(hParent);
    HINSTANCE inst = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.hInstance = inst;
    wc.lpfnWndProc = DialogProc;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return {};

    const int dpi = owner ? GetDpiForWindow(owner) : 96;
    const int width = MulDiv(500, dpi, 96);
    const int height = MulDiv(360, dpi, 96);
    POINT cursor{};
    GetCursorPos(&cursor);
    HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{ sizeof(info) };
    RECT area{};
    if (GetMonitorInfoW(monitor, &info)) area = info.rcWork;
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    int x = area.left + ((area.right - area.left - width) / 2);
    int y = area.top + ((area.bottom - area.top - height) / 2);
    x = std::max(x, static_cast<int>(area.left));
    y = std::max(y, static_cast<int>(area.top));

    DialogState state;
    state.context = context;
    HWND dialog = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOOLWINDOW, kWindowClass,
                                  L"WDBattery 无线设备电量 · 选项", WS_CAPTION | WS_SYSMENU | WS_POPUP,
                                  x, y, width, height, owner, nullptr, inst, &state);
    if (!dialog) return {};

    const bool owner_enabled = owner && IsWindowEnabled(owner);
    if (owner_enabled) EnableWindow(owner, FALSE);
    ShowWindow(dialog, SW_SHOW);
    UpdateWindow(dialog);
    SetForegroundWindow(dialog);

    MSG msg{};
    while (IsWindow(dialog)) {
        BOOL code = GetMessageW(&msg, nullptr, 0, 0);
        if (code <= 0) {
            if (code == 0) PostQuitMessage(static_cast<int>(msg.wParam));
            break;
        }
        if (!IsDialogMessageW(dialog, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (IsWindow(dialog)) DestroyWindow(dialog);
    if (owner_enabled) EnableWindow(owner, TRUE);
    return state.result;
}

}  // namespace wdbm
