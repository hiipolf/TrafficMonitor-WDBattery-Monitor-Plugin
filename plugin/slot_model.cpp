#include "slot_model.h"

namespace wdbm {

const wchar_t* SlotId(int index) {
    static const wchar_t* kIds[kSlotCount] = {
        L"wdbm_slot_1", L"wdbm_slot_2", L"wdbm_slot_3", L"wdbm_slot_4",
        L"wdbm_slot_5", L"wdbm_slot_6", L"wdbm_slot_7", L"wdbm_slot_8",
    };
    if (index < 0 || index >= kSlotCount) return nullptr;
    return kIds[index];
}

std::wstring SlotValueText(const SlotState& state) {
    if (!state.bound) return L"\u2014";      // em dash: the slot has no device yet
    if (state.percent < 0 || state.percent > 100) return L"?";
    if (state.charging) return L"\u26a1" + std::to_wstring(state.percent) + L"%";
    return std::to_wstring(state.percent) + L"%";
}

std::wstring SlotLabelText(const SlotState& state, int index) {
    if (state.bound && !state.name.empty()) return state.name;
    return L"Slot " + std::to_wstring(index + 1);
}

const wchar_t* SlotValueSampleText() {
    return L"100%";
}

}  // namespace wdbm
