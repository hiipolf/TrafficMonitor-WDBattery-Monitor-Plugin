#include "slot_model.h"

#include <algorithm>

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
    if (!state.bound) return L"—";                 // the slot has no device
    if (state.percent < 0 || state.percent > 100) return L"?";  // the device answered, the level did not
    if (state.charging) return L"⚡" + std::to_wstring(state.percent) + L"%";
    return std::to_wstring(state.percent) + L"%";
}

std::wstring SlotLabelText(const SlotState& state, int index) {
    if (state.bound && !state.name.empty()) return state.name;
    return L"Slot " + std::to_wstring(index + 1);
}

const wchar_t* SlotValueSampleText() {
    return L"100%";
}

std::array<SlotState, kSlotCount> BuildSlotStates(const std::vector<DeviceReading>& devices,
                                                   const std::array<SlotBinding, kSlotCount>& bindings) {
    std::array<SlotState, kSlotCount> states{};
    for (int index = 0; index < kSlotCount; ++index) {
        SlotState& state = states[index];
        const std::wstring& key = bindings[index].device_key;
        if (key.empty()) continue;  // unbound slot: it shows the empty marker
        state.bound = true;
        auto it = std::find_if(devices.begin(), devices.end(),
                               [&](const DeviceReading& d) { return d.key == key; });
        if (it == devices.end()) continue;  // bound, but this poll did not see it: no level
        state.name = it->name;
        state.source = it->source;
        state.category = it->category;
        state.percent = it->percent;
        state.charging = it->charging;
    }
    return states;
}

std::array<SlotBinding, kSlotCount> AutoBindings(const std::vector<DeviceReading>& devices) {
    std::array<SlotBinding, kSlotCount> bindings{};
    std::vector<const DeviceReading*> candidates;
    for (const DeviceReading& d : devices) {
        if (d.source == Source::Bluetooth && d.percent >= 0) candidates.push_back(&d);
    }
    if (candidates.empty()) return bindings;
    std::sort(candidates.begin(), candidates.end(),
              [](const DeviceReading* a, const DeviceReading* b) { return a->key < b->key; });
    bindings[0].device_key = candidates.front()->key;
    return bindings;
}

std::wstring SourceText(Source source) {
    switch (source) {
    case Source::Bluetooth: return L"Bluetooth";
    case Source::Receiver: return L"2.4 GHz receiver";
    case Source::Cable: return L"USB cable";
    case Source::FastPair: return L"Fast Pair broadcast";
    case Source::Hid: return L"USB HID";
    default: return L"Unknown";
    }
}

std::wstring CategoryText(Category category) {
    switch (category) {
    case Category::Mouse: return L"Mouse";
    case Category::Headset: return L"Headset";
    case Category::Keyboard: return L"Keyboard";
    case Category::Gamepad: return L"Gamepad";
    case Category::Phone: return L"Phone";
    case Category::Microphone: return L"Microphone";
    case Category::Speaker: return L"Speaker";
    default: return L"Other";
    }
}

}  // namespace wdbm
