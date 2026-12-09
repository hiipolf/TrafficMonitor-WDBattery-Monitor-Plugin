// Presentation core. See slot_model.h for what this layer promises.
//
// The freshness of a reading follows the upstream rule (reading_freshness.h): only a
// connected, awake reading with a level in range makes a device fresh again, and the
// thresholds grow with the poll interval.

#include "slot_model.h"

#include <algorithm>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace wdbm {

bool IsIgnored(const DevicePreferences& preferences, const std::wstring& device_key) {
    return std::find(preferences.ignored.begin(), preferences.ignored.end(), device_key) !=
           preferences.ignored.end();
}

std::wstring DisplayName(const DevicePreferences& preferences, const DeviceReading& device) {
    return aliases::DisplayName(preferences.aliases, device.key, device.name);
}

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

void AssignDeviceExclusive(SlotBindings& bindings, int slot, const std::wstring& device_key) {
    if (slot < 0 || slot >= kSlotCount) return;
    if (!device_key.empty()) {
        // A device fills one slot only: the slot it was in gives it up.
        for (int i = 0; i < kSlotCount; ++i) {
            if (i != slot && bindings[i].device_key == device_key) bindings[i].device_key.clear();
        }
    }
    bindings[slot].device_key = device_key;
}

SlotBindings ApplySlotChoices(const SlotBindings& current,
                               const std::array<std::wstring, kSlotCount>& wanted,
                               const std::array<bool, kSlotCount>& touched) {
    SlotBindings result = current;
    for (int i = 0; i < kSlotCount; ++i) {
        if (!touched[i]) continue;  // the user did not touch this slot: it keeps its device
        AssignDeviceExclusive(result, i, wanted[i]);
    }
    return result;
}

LastReadTimes AdvanceLastReadTimes(const LastReadTimes& current,
                                    const std::vector<DeviceReading>& devices,
                                    std::uint64_t now_tick,
                                    std::chrono::system_clock::time_point now) {
    LastReadTimes result = current;
    for (const DeviceReading& device : devices) {
        // Only a real reading refreshes the timestamp: a sleeping, disconnected or level-
        // less device keeps the time it was last read at, so what is shown about it ages.
        if (!reading_freshness::Confirmed(device.percent, device.connected, device.asleep)) continue;
        result[device.key] = LastRead{now_tick, now};
    }
    return result;
}

std::array<SlotState, kSlotCount> BuildSlotStates(const PresentationInput& input) {
    std::array<SlotState, kSlotCount> states{};
    for (int index = 0; index < kSlotCount; ++index) {
        SlotState& state = states[index];
        const std::wstring& key = input.bindings[index].device_key;
        if (key.empty()) continue;  // unbound slot: it shows the empty marker
        if (IsIgnored(input.preferences, key)) continue;  // an ignored device fills no slot
        state.bound = true;

        // The alias of a device is shown even while the device is not in the snapshot.
        const auto alias = input.preferences.aliases.find(key);
        if (alias != input.preferences.aliases.end()) state.name = alias->second;

        // When the device was last read, even if it is not in the snapshot any more.
        const auto read = input.last_read.find(key);
        if (read != input.last_read.end()) state.last_read = read->second;

        auto it = std::find_if(input.devices.begin(), input.devices.end(),
                               [&](const DeviceReading& d) { return d.key == key; });
        if (it != input.devices.end()) {
            if (state.name.empty()) state.name = it->name;
            state.source = it->source;
            state.category = it->category;
            state.percent = it->percent;
            state.charging = it->charging;
        }

        // The freshness of what is shown: it follows the time since the last read.
        state.freshness = reading_freshness::Classify(state.last_read.tick, input.now_tick,
                                                       input.poll_interval_ms);
    }
    return states;
}

std::wstring SlotTooltipText(const std::array<SlotState, kSlotCount>& states) {
    std::wstring tooltip;
    for (int i = 0; i < kSlotCount; ++i) {
        const SlotState& state = states[i];
        if (!state.bound) continue;  // an unbound slot is not in the tooltip
        if (!tooltip.empty()) tooltip += L"\n";
        tooltip += SlotLabelText(state, i);
        tooltip += L"  ";
        tooltip += CategoryText(state.category);
        tooltip += L"  ";
        tooltip += SourceText(state.source);
        tooltip += L"  ";
        tooltip += state.percent >= 0 && state.percent <= 100 ? std::to_wstring(state.percent) + L"%"
                                                             : L"?";
        tooltip += L"  ";
        tooltip += state.charging ? L"充电中"
                                  : (state.percent >= 0 && state.percent <= 100 ? L"未充电" : L"未知");
        tooltip += L"  ";
        tooltip += state.last_read.tick ? ClockTimeText(state.last_read.at) : L"—";
        tooltip += L"  ";
        tooltip += FreshnessText(state.freshness);
    }
    return tooltip;
}

SlotBindings AutoBindings(const std::vector<DeviceReading>& devices) {
    SlotBindings bindings{};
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
    case Source::Bluetooth: return L"蓝牙 GATT";
    case Source::Receiver: return L"2.4 GHz 接收器";
    case Source::Cable: return L"USB 线缆";
    case Source::FastPair: return L"Fast Pair 广播";
    case Source::Hid: return L"USB HID";
    default: return L"未知";
    }
}

std::wstring CategoryText(Category category) {
    switch (category) {
    case Category::Mouse: return L"鼠标";
    case Category::Headset: return L"耳机";
    case Category::Keyboard: return L"键盘";
    case Category::Gamepad: return L"手柄";
    case Category::Phone: return L"手机";
    case Category::Microphone: return L"麦克风";
    case Category::Speaker: return L"音箱";
    default: return L"其他";
    }
}

std::wstring FreshnessText(reading_freshness::State state) {
    switch (state) {
    case reading_freshness::State::Fresh: return L"新鲜";
    case reading_freshness::State::Delayed: return L"偏旧";
    case reading_freshness::State::Stale: return L"陈旧";
    default: return L"未知";
    }
}

std::wstring ClockTimeText(std::chrono::system_clock::time_point at) {
    const std::time_t raw = std::chrono::system_clock::to_time_t(at);
    // localtime is thread-safe on MSVC (it uses the thread-local buffer of localtime_s).
    const std::tm* parts = std::localtime(&raw);
    if (parts == nullptr) return L"—";
    std::wostringstream text;
    text << std::put_time(parts, L"%H:%M:%S");
    return text.str();
}

}  // namespace wdbm
