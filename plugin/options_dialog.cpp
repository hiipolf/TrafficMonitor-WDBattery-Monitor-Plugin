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
constexpr int kFastPairButtonId = 1002;
constexpr int kDeviceListId = 101;
constexpr int kAliasEditId = 102;
constexpr int kIgnoreCheckId = 103;
constexpr int kFirstSlotComboId = 200;

struct DeviceRow {
    DeviceReading device;
    std::wstring alias;
    bool ignored = false;
    bool connected = true;
};

struct DialogState {
    OptionsDialogContext context;
    OptionsDialogResult result;
    std::vector<DeviceRow> rows;
    std::array<HWND, kSlotCount> combos{};
    HWND device_list = nullptr;
    HWND alias_edit = nullptr;
    HWND ignore_check = nullptr;
    HWND status = nullptr;
    int selected = -1;
    bool updating = false;
    std::vector<std::wstring> keys;  // the key of every combo item; "" is the unbound entry
    std::vector<FastPairBinding> fast_pair;  // the names the user gave the broadcast groups
};

DialogState* State(HWND hwnd) {
    return reinterpret_cast<DialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

void SetControlFont(HWND control) {
    if (control) SendMessageW(control, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
}

// The title of a device in the list: the name the user gave it, otherwise the name the
// driver reported.
std::wstring RowTitle(const DeviceRow& row) {
    std::wstring title = row.alias.empty() ? row.device.name : row.alias;
    if (title.empty()) title = L"(未命名设备)";
    if (row.ignored) title += L"  (已忽略)";
    if (!row.connected) title += L"  (未连接)";
    return title;
}

// The row of a device key, or -1.
int FindRow(const DialogState& state, const std::wstring& key) {
    for (size_t i = 0; i < state.rows.size(); ++i) {
        if (state.rows[i].device.key == key) return static_cast<int>(i);
    }
    return -1;
}

// Puts the devices into the list, keeping the selection on the same device.
void RebuildDeviceList(DialogState* state) {
    std::wstring selected_key;
    if (state->selected >= 0 && state->selected < static_cast<int>(state->rows.size())) {
        selected_key = state->rows[state->selected].device.key;
    }
    state->updating = true;
    SendMessageW(state->device_list, LB_RESETCONTENT, 0, 0);
    for (const DeviceRow& row : state->rows) {
        const std::wstring title = RowTitle(row);
        SendMessageW(state->device_list, LB_ADDSTRING, 0, (LPARAM)title.c_str());
    }
    int selection = selected_key.empty() ? -1 : FindRow(*state, selected_key);
    if (selection < 0 && !state->rows.empty()) selection = 0;
    if (selection >= 0) {
        SendMessageW(state->device_list, LB_SETCURSEL, selection, 0);
        state->selected = selection;
    } else {
        state->selected = -1;
    }
    state->updating = false;
}

// Puts the selected device into the alias field and the ignore switch.
void ShowSelectedRow(DialogState* state) {
    state->updating = true;
    if (state->selected < 0 || state->selected >= static_cast<int>(state->rows.size())) {
        SetWindowTextW(state->alias_edit, L"");
        SendMessageW(state->ignore_check, BM_SETCHECK, BST_UNCHECKED, 0);
        state->updating = false;
        return;
    }
    const DeviceRow& row = state->rows[state->selected];
    SetWindowTextW(state->alias_edit, row.alias.c_str());
    SendMessageW(state->ignore_check, BM_SETCHECK, row.ignored ? BST_CHECKED : BST_UNCHECKED, 0);
    state->updating = false;
}

// Puts the devices into the slot pickers, keeping the choice of every slot. A device the
// user ignores is not offered.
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
    for (const DeviceRow& row : state->rows) {
        if (row.ignored) continue;
        state->keys.push_back(row.device.key);
    }

    for (int i = 0; i < kSlotCount; ++i) {
        SendMessageW(state->combos[i], CB_RESETCONTENT, 0, 0);
        SendMessageW(state->combos[i], CB_ADDSTRING, 0, (LPARAM)L"（未绑定）");
        for (const DeviceRow& row : state->rows) {
            if (row.ignored) continue;
            std::wstring title = row.alias.empty() ? row.device.name : row.alias;
            if (title.empty()) title = L"(未命名设备)";
            title += L"  ·  ";
            title += SourceText(row.device.source);
            title += L"  ·  ";
            title += CategoryText(row.device.category);
            SendMessageW(state->combos[i], CB_ADDSTRING, 0, (LPARAM)title.c_str());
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

// Reads the devices of the latest snapshot and updates the list when they changed.
void RefreshDevices(DialogState* state) {
    const std::vector<DeviceReading> devices =
        state->context.get_devices ? state->context.get_devices() : std::vector<DeviceReading>();

    bool changed = false;
    for (const DeviceReading& device : devices) {
        const int index = FindRow(*state, device.key);
        if (index < 0) {
            DeviceRow row;
            row.device = device;
            const auto alias = state->context.initial_preferences.aliases.find(device.key);
            if (alias != state->context.initial_preferences.aliases.end()) row.alias = alias->second;
            row.ignored = IsIgnored(state->context.initial_preferences, device.key);
            row.connected = true;
            state->rows.push_back(row);
            changed = true;
        } else {
            DeviceRow& row = state->rows[index];
            if (row.device.name != device.name || row.device.source != device.source ||
                row.device.category != device.category || !row.connected) {
                changed = true;
            }
            row.device = device;
            row.connected = true;
        }
    }
    // A device that is not in the snapshot any more stays in the list, without a level.
    for (DeviceRow& row : state->rows) {
        if (FindRow(*state, row.device.key) < 0) continue;
    }
    for (DeviceRow& row : state->rows) {
        bool present = false;
        for (const DeviceReading& device : devices) {
            if (device.key == row.device.key) {
                present = true;
                break;
            }
        }
        if (!present && row.connected) {
            row.connected = false;
            changed = true;
        }
    }

    if (changed) {
        RebuildDeviceList(state);
        RebuildCombos(state);
        ShowSelectedRow(state);
    }

    const std::wstring status = L"已发现 " + std::to_wstring(devices.size()) + L" 个设备";
    if (state->status) SetWindowTextW(state->status, status.c_str());
}

// Reads the pickers and the device list and hands the choices back to the shell.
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

    DevicePreferences preferences;
    for (const DeviceRow& row : state->rows) {
        const std::wstring alias = aliases::Trim(row.alias);
        if (!alias.empty() && aliases::ValidName(alias)) {
            preferences.aliases[row.device.key] = alias;
        }
        if (row.ignored) preferences.ignored.push_back(row.device.key);
    }
    std::sort(preferences.ignored.begin(), preferences.ignored.end());
    preferences.ignored.erase(std::unique(preferences.ignored.begin(), preferences.ignored.end()),
                              preferences.ignored.end());

    state->result.accepted = true;
    state->result.bindings = ApplySlotChoices(state->context.base_bindings, wanted, touched);
    state->result.preferences = preferences;
    state->result.fast_pair = state->fast_pair;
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

            HWND devices_title = CreateWindowExW(0, L"STATIC", L"设备",
                                                 WS_CHILD | WS_VISIBLE, scale(16), scale(10), scale(120), scale(18),
                                                 hwnd, nullptr, inst, nullptr);
            SetControlFont(devices_title);
            state->device_list = CreateWindowExW(0, L"LISTBOX", L"",
                                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY,
                                                 scale(16), scale(32), scale(250), scale(268),
                                                 hwnd, (HMENU)(INT_PTR)kDeviceListId, inst, nullptr);
            SetControlFont(state->device_list);

            HWND alias_title = CreateWindowExW(0, L"STATIC", L"别名（留空表示用设备原名）",
                                               WS_CHILD | WS_VISIBLE, scale(282), scale(10), scale(240), scale(18),
                                               hwnd, nullptr, inst, nullptr);
            SetControlFont(alias_title);
            state->alias_edit = CreateWindowExW(0, L"EDIT", L"",
                                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                                scale(282), scale(32), scale(330), scale(22),
                                                hwnd, (HMENU)(INT_PTR)kAliasEditId, inst, nullptr);
            SetControlFont(state->alias_edit);
            state->ignore_check = CreateWindowExW(0, L"BUTTON", L"忽略该设备（不占用任何槽位）",
                                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                                  scale(282), scale(62), scale(300), scale(22),
                                                  hwnd, (HMENU)(INT_PTR)kIgnoreCheckId, inst, nullptr);
            SetControlFont(state->ignore_check);

            HWND slots_title = CreateWindowExW(0, L"STATIC", L"槽位",
                                                WS_CHILD | WS_VISIBLE, scale(282), scale(94), scale(120), scale(18),
                                                hwnd, nullptr, inst, nullptr);
            SetControlFont(slots_title);

            for (int i = 0; i < kSlotCount; ++i) {
                const int y = scale(116 + i * 28);
                const std::wstring label = L"槽位 " + std::to_wstring(i + 1);
                HWND text = CreateWindowExW(0, L"STATIC", label.c_str(),
                                            WS_CHILD | WS_VISIBLE, scale(282), y, scale(64), scale(20),
                                            hwnd, nullptr, inst, nullptr);
                SetControlFont(text);
                HWND combo = CreateWindowExW(0, L"COMBOBOX", L"",
                                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
                                            scale(350), y - scale(3), scale(262), scale(220),
                                            hwnd, (HMENU)(INT_PTR)(kFirstSlotComboId + i), inst, nullptr);
                SetControlFont(combo);
                state->combos[i] = combo;
            }

            state->status = CreateWindowExW(0, L"STATIC", L"",
                                            WS_CHILD | WS_VISIBLE, scale(16), scale(308), scale(300), scale(18),
                                            hwnd, nullptr, inst, nullptr);
            SetControlFont(state->status);

            HWND refresh = CreateWindowExW(0, L"BUTTON", L"刷新设备",
                                           WS_CHILD | WS_VISIBLE | WS_TABSTOP, scale(16), scale(334), scale(90), scale(26),
                                           hwnd, (HMENU)(INT_PTR)kRefreshButtonId, inst, nullptr);
            HWND fast_pair = CreateWindowExW(0, L"BUTTON", L"Fast Pair 广播…",
                                             WS_CHILD | WS_VISIBLE | WS_TABSTOP, scale(116), scale(334), scale(140), scale(26),
                                             hwnd, (HMENU)(INT_PTR)kFastPairButtonId, inst, nullptr);
            HWND ok = CreateWindowExW(0, L"BUTTON", L"确定",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                      scale(396), scale(334), scale(90), scale(26),
                                      hwnd, (HMENU)(INT_PTR)IDOK, inst, nullptr);
            HWND cancel = CreateWindowExW(0, L"BUTTON", L"取消",
                                          WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                          scale(496), scale(334), scale(90), scale(26),
                                          hwnd, (HMENU)(INT_PTR)IDCANCEL, inst, nullptr);
            SetControlFont(refresh);
            SetControlFont(fast_pair);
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
            const int notification = HIWORD(wp);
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
            if (id == kFastPairButtonId) {
                if (state->context.open_fast_pair) {
                    state->fast_pair = state->context.open_fast_pair(hwnd, state->fast_pair);
                }
                return 0;
            }
            if (id == kDeviceListId && notification == LBN_SELCHANGE) {
                const int selection = static_cast<int>(SendMessageW(state->device_list, LB_GETCURSEL, 0, 0));
                if (selection != state->selected) {
                    state->selected = selection;
                    ShowSelectedRow(state);
                }
                return 0;
            }
            if (id == kAliasEditId && notification == EN_CHANGE) {
                if (!state->updating && state->selected >= 0 &&
                    state->selected < static_cast<int>(state->rows.size())) {
                    wchar_t buffer[256]{};
                    GetWindowTextW(state->alias_edit, buffer, 256);
                    state->rows[state->selected].alias = buffer;
                    RebuildDeviceList(state);
                }
                return 0;
            }
            if (id == kIgnoreCheckId && notification == BN_CLICKED) {
                if (!state->updating && state->selected >= 0 &&
                    state->selected < static_cast<int>(state->rows.size())) {
                    const LRESULT checked = SendMessageW(state->ignore_check, BM_GETCHECK, 0, 0);
                    state->rows[state->selected].ignored = (checked == BST_CHECKED);
                    RebuildDeviceList(state);
                    RebuildCombos(state);
                }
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
    const int width = MulDiv(640, dpi, 96);
    const int height = MulDiv(400, dpi, 96);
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
    state.fast_pair = context.initial_fast_pair;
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
