#include "fast_pair_dialog.h"

#include <windows.h>

#include <algorithm>
#include <string>
#include <vector>

namespace wdbm {
namespace {

constexpr wchar_t kWindowClass[] = L"WDBatteryFastPairDialog";
constexpr UINT_PTR kRefreshTimer = 1;
constexpr int kTimerIntervalMs = 500;
constexpr int kSourceListId = 101;
constexpr int kNameEditId = 102;
constexpr int kSaveButtonId = 103;
constexpr int kUnbindButtonId = 104;

// The message that ends the loop of this dialog. It is a thread message, so it does not
// end the loop of the options dialog this one is opened from.
constexpr UINT kQuitMessage = WM_APP + 1;

struct DialogState {
    std::vector<FastPairSource> sources;
    std::vector<FastPairBinding> bindings;
    std::vector<FastPairBinding> initial;
    FastPairDialogResult result;
    HWND list = nullptr;
    HWND name_edit = nullptr;
    HWND status = nullptr;
    int selected = -1;
    bool updating = false;
};

DialogState* State(HWND hwnd) {
    return reinterpret_cast<DialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

void SetControlFont(HWND control) {
    if (control) SendMessageW(control, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
}

// The level of one part, as the user reads it.
std::wstring LevelText(int percent, bool charging) {
    if (percent < 0) return L"?";
    std::wstring text = std::to_wstring(percent) + L"%";
    if (charging) text += L" \u26a1";
    return text;
}

// The name the user gave a group.
std::wstring BindingName(const std::vector<FastPairBinding>& bindings, const std::wstring& id) {
    for (const FastPairBinding& binding : bindings) {
        if (binding.id == id) return binding.name;
    }
    return std::wstring();
}

// The row of a group: its name, the levels of its three parts and where it came from.
std::wstring SourceTitle(const FastPairSource& source, const std::vector<FastPairBinding>& bindings) {
    const std::wstring name = BindingName(bindings, source.id);
    std::wstring title = name.empty() ? std::wstring(L"\uff08\u672a\u547d\u540d\uff09") : name;
    title += L"  \u00b7  ID " + source.id;
    title += L"  \u00b7  \u5de6 " + LevelText(source.levels.left, source.levels.left_charging);
    title += L"  \u00b7  \u53f3 " + LevelText(source.levels.right, source.levels.right_charging);
    title += L"  \u00b7  \u76d2 " + LevelText(source.levels.box, source.levels.box_charging);
    title += L"  \u00b7  " + source.address;
    title += L"  \u00b7  " + std::to_wstring(source.addresses) + L" \u4e2a\u5730\u5740";
    return title;
}

// Puts the name of the selected group into the name field.
void ShowSelected(DialogState* state) {
    state->updating = true;
    if (state->selected < 0 || state->selected >= static_cast<int>(state->sources.size())) {
        SetWindowTextW(state->name_edit, L"");
        state->updating = false;
        return;
    }
    const std::wstring name = BindingName(state->bindings, state->sources[state->selected].id);
    SetWindowTextW(state->name_edit, name.c_str());
    state->updating = false;
}

// Puts the groups into the list, keeping the selection on the same group.
void RebuildList(DialogState* state) {
    std::wstring selected_id;
    if (state->selected >= 0 && state->selected < static_cast<int>(state->sources.size())) {
        selected_id = state->sources[state->selected].id;
    }
    state->updating = true;
    SendMessageW(state->list, LB_RESETCONTENT, 0, 0);
    for (const FastPairSource& source : state->sources) {
        const std::wstring title = SourceTitle(source, state->bindings);
        SendMessageW(state->list, LB_ADDSTRING, 0, (LPARAM)title.c_str());
    }
    int selection = -1;
    for (size_t i = 0; i < state->sources.size(); ++i) {
        if (state->sources[i].id == selected_id) {
            selection = static_cast<int>(i);
            break;
        }
    }
    if (selection < 0 && !state->sources.empty()) selection = 0;
    if (selection >= 0) {
        SendMessageW(state->list, LB_SETCURSEL, selection, 0);
        state->selected = selection;
    } else {
        state->selected = -1;
    }
    state->updating = false;
    ShowSelected(state);
}

// Reads the groups the plugin has seen and updates the list.
void Refresh(DialogState* state) {
    state->sources = FastPairSources();
    RebuildList(state);
    const std::wstring status = L"\u5df2\u770b\u5230 " + std::to_wstring(state->sources.size()) +
                                L" \u4e2a\u5e7f\u64ad\u7ec4";
    if (state->status) SetWindowTextW(state->status, status.c_str());
}

// Saves the name of the selected group.
void SaveName(DialogState* state) {
    if (state->selected < 0 || state->selected >= static_cast<int>(state->sources.size())) return;
    wchar_t buffer[256]{};
    GetWindowTextW(state->name_edit, buffer, 256);
    std::wstring name = buffer;
    while (!name.empty() && (name.back() == L' ' || name.back() == L'\t')) name.pop_back();
    if (name.empty()) return;
    const std::wstring id = state->sources[state->selected].id;
    bool found = false;
    for (FastPairBinding& binding : state->bindings) {
        if (binding.id == id) {
            binding.name = name;
            found = true;
            break;
        }
    }
    if (!found) state->bindings.push_back(FastPairBinding{ id, name });
    RebuildList(state);
}

// Takes the name of the selected group away again.
void Unbind(DialogState* state) {
    if (state->selected < 0 || state->selected >= static_cast<int>(state->sources.size())) return;
    const std::wstring id = state->sources[state->selected].id;
    state->bindings.erase(std::remove_if(state->bindings.begin(), state->bindings.end(),
                                         [&id](const FastPairBinding& binding) {
                                             return binding.id == id;
                                         }),
                          state->bindings.end());
    RebuildList(state);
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

            HWND title = CreateWindowExW(0, L"STATIC", L"Fast Pair \u5e7f\u64ad\u7ec4",
                                         WS_CHILD | WS_VISIBLE, scale(16), scale(10), scale(400), scale(18),
                                         hwnd, nullptr, inst, nullptr);
            SetControlFont(title);
            HWND hint = CreateWindowExW(0, L"STATIC",
                                         L"\u628a\u6bcf\u4e2a\u7ec4\u547d\u540d\u6210\u5b83\u5bf9\u5e94\u7684\u8bbe\u5907\uff1a\u5b83\u7684\u5de6\u8033 / \u53f3\u8033 / \u5145\u7535\u76d2\u4f1a\u4f5c\u4e3a\u4e09\u4e2a\u8bbe\u5907\u51fa\u73b0\u5728\u9009\u9879\u7a97\u53e3\u7684\u8bbe\u5907\u5217\u8868\u91cc\u3002",
                                         WS_CHILD | WS_VISIBLE, scale(16), scale(30), scale(520), scale(18),
                                         hwnd, nullptr, inst, nullptr);
            SetControlFont(hint);
            state->list = CreateWindowExW(0, L"LISTBOX", L"",
                                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY,
                                          scale(16), scale(54), scale(528), scale(190),
                                          hwnd, (HMENU)(INT_PTR)kSourceListId, inst, nullptr);
            SetControlFont(state->list);

            HWND name_title = CreateWindowExW(0, L"STATIC", L"\u540d\u79f0",
                                               WS_CHILD | WS_VISIBLE, scale(16), scale(254), scale(60), scale(18),
                                               hwnd, nullptr, inst, nullptr);
            SetControlFont(name_title);
            state->name_edit = CreateWindowExW(0, L"EDIT", L"",
                                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                                scale(80), scale(252), scale(260), scale(22),
                                                hwnd, (HMENU)(INT_PTR)kNameEditId, inst, nullptr);
            SetControlFont(state->name_edit);
            HWND save = CreateWindowExW(0, L"BUTTON", L"\u4fdd\u5b58\u540d\u79f0",
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                        scale(352), scale(252), scale(90), scale(24),
                                        hwnd, (HMENU)(INT_PTR)kSaveButtonId, inst, nullptr);
            HWND unbind = CreateWindowExW(0, L"BUTTON", L"\u53d6\u6d88\u7ed1\u5b9a",
                                          WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                          scale(450), scale(252), scale(94), scale(24),
                                          hwnd, (HMENU)(INT_PTR)kUnbindButtonId, inst, nullptr);
            SetControlFont(save);
            SetControlFont(unbind);

            state->status = CreateWindowExW(0, L"STATIC", L"",
                                             WS_CHILD | WS_VISIBLE, scale(16), scale(286), scale(400), scale(18),
                                             hwnd, nullptr, inst, nullptr);
            SetControlFont(state->status);

            HWND ok = CreateWindowExW(0, L"BUTTON", L"\u786e\u5b9a",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                      scale(356), scale(314), scale(90), scale(26),
                                      hwnd, (HMENU)(INT_PTR)IDOK, inst, nullptr);
            HWND cancel = CreateWindowExW(0, L"BUTTON", L"\u53d6\u6d88",
                                          WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                          scale(456), scale(314), scale(90), scale(26),
                                          hwnd, (HMENU)(INT_PTR)IDCANCEL, inst, nullptr);
            SetControlFont(ok);
            SetControlFont(cancel);

            SetTimer(hwnd, kRefreshTimer, kTimerIntervalMs, nullptr);
            Refresh(state);
            return 0;
        }
        case WM_TIMER:
            if (wp == kRefreshTimer) {
                Refresh(state);
                return 0;
            }
            break;
        case WM_COMMAND: {
            const int id = LOWORD(wp);
            const int notification = HIWORD(wp);
            if (id == IDOK) {
                state->result.accepted = true;
                state->result.bindings = state->bindings;
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == IDCANCEL) {
                state->result.bindings = state->initial;
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == kSaveButtonId) {
                SaveName(state);
                return 0;
            }
            if (id == kUnbindButtonId) {
                Unbind(state);
                return 0;
            }
            if (id == kSourceListId && notification == LBN_SELCHANGE) {
                state->selected = static_cast<int>(SendMessageW(state->list, LB_GETCURSEL, 0, 0));
                ShowSelected(state);
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            state->result.bindings = state->initial;
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, kRefreshTimer);
            // The message ends the loop of this dialog only: it is a thread message, so
            // the loop of the options dialog this one was opened from keeps running.
            PostThreadMessageW(GetCurrentThreadId(), kQuitMessage, 0, 0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

FastPairDialogResult ShowFastPairDialogWindow(void* hParent,
                                               const std::vector<FastPairBinding>& initial) {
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
    const int width = MulDiv(560, dpi, 96);
    const int height = MulDiv(350, dpi, 96);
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
    state.bindings = initial;
    state.initial = initial;
    HWND dialog = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOOLWINDOW, kWindowClass,
                                  L"WDBattery \u00b7 Fast Pair \u5e7f\u64ad\u7ec4", WS_CAPTION | WS_SYSMENU | WS_POPUP,
                                  x, y, width, height, owner, nullptr, inst, &state);
    if (!dialog) return {};

    const bool owner_enabled = owner && IsWindowEnabled(owner);
    if (owner_enabled) EnableWindow(owner, FALSE);
    ShowWindow(dialog, SW_SHOW);
    UpdateWindow(dialog);
    SetForegroundWindow(dialog);

    MSG msg{};
    while (true) {
        BOOL code = GetMessageW(&msg, nullptr, 0, 0);
        if (code <= 0) break;
        if (msg.message == kQuitMessage) break;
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
