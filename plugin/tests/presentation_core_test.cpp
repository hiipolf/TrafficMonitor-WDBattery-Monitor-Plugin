// Presentation core unit test.
//
// Asserts what the host sees, not how the core is written: the four value texts, the
// provisional binding and the slots that stay empty. No Windows, no device, no host.

#include "../slot_model.h"

#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

using namespace wdbm;

namespace {

DeviceReading MakeDevice(const wchar_t* key, const wchar_t* name, Source source, int percent,
                          bool charging = false) {
    DeviceReading d;
    d.key = key;
    d.name = name;
    d.source = source;
    d.percent = percent;
    d.charging = charging;
    return d;
}

}  // namespace

int main() {
    // The four value texts.
    SlotState unbound;
    assert(SlotValueText(unbound) == L"—");

    SlotState normal;
    normal.bound = true;
    normal.percent = 82;
    assert(SlotValueText(normal) == L"82%");

    SlotState charging;
    charging.bound = true;
    charging.percent = 82;
    charging.charging = true;
    assert(SlotValueText(charging) == L"⚡82%");

    SlotState no_level;
    no_level.bound = true;
    no_level.percent = -1;
    assert(SlotValueText(no_level) == L"?");

    // A level outside 0..100 is not a level either.
    SlotState broken;
    broken.bound = true;
    broken.percent = 120;
    assert(SlotValueText(broken) == L"?");

    // The ids of the eight slots are fixed and unique.
    for (int i = 0; i < kSlotCount; ++i) {
        const std::wstring id = SlotId(i);
        assert(!id.empty());
        for (int j = 0; j < i; ++j) assert(id != SlotId(j));
    }
    assert(SlotId(-1) == nullptr && SlotId(kSlotCount) == nullptr);

    // The provisional binding takes the first Bluetooth device that reports a level.
    const std::vector<DeviceReading> devices = {
        MakeDevice(L"bt:aaa", L"USB mouse", Source::Hid, 50),
        MakeDevice(L"bt:bbb", L"Bluetooth Mouse", Source::Bluetooth, 100),
        MakeDevice(L"bt:ccc", L"Headphones", Source::Bluetooth, -1),
    };
    const std::array<SlotBinding, kSlotCount> bindings = AutoBindings(devices);
    assert(bindings[0].device_key == L"bt:bbb");
    for (int i = 1; i < kSlotCount; ++i) assert(bindings[i].device_key.empty());

    // The eight slot states: slot 1 shows the bound device, the others stay empty.
    const std::array<SlotState, kSlotCount> states = BuildSlotStates(devices, bindings);
    assert(states[0].bound && states[0].name == L"Bluetooth Mouse");
    assert(states[0].source == Source::Bluetooth);
    assert(SlotValueText(states[0]) == L"100%");
    for (int i = 1; i < kSlotCount; ++i) {
        assert(!states[i].bound);
        assert(SlotValueText(states[i]) == L"—");
    }

    // A bound device that the snapshot does not hold: bound, but without a level.
    const std::array<SlotBinding, kSlotCount> gone = { SlotBinding{ L"bt:zzz" } };
    const std::array<SlotState, kSlotCount> goneStates = BuildSlotStates(devices, gone);
    assert(goneStates[0].bound);
    assert(SlotValueText(goneStates[0]) == L"?");

    // A device without a level shows the "?" form, not the empty marker.
    const std::array<SlotBinding, kSlotCount> noLevel = { SlotBinding{ L"bt:ccc" } };
    const std::array<SlotState, kSlotCount> noLevelStates = BuildSlotStates(devices, noLevel);
    assert(SlotValueText(noLevelStates[0]) == L"?");

    // The label of a bound slot is the device name, of an empty slot the slot number.
    assert(SlotLabelText(states[0], 0) == L"Bluetooth Mouse");
    assert(SlotLabelText(states[3], 3) == L"Slot 4");

    std::puts("presentation_core_test: ok");
    return 0;
}
