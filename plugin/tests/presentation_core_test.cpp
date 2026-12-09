// Presentation core unit test.
//
// Asserts what the host sees, not how the core is written: the four value texts, the
// provisional binding, the slots that stay empty, the name the user gave a device and
// the devices the user ignores. No Windows, no device, no host.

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

    DevicePreferences preferences;

    // The eight slot states: slot 1 shows the bound device, the others stay empty.
    const std::array<SlotState, kSlotCount> states =
        BuildSlotStates(devices, bindings, preferences);
    assert(states[0].bound && states[0].name == L"Bluetooth Mouse");
    assert(states[0].source == Source::Bluetooth);
    assert(SlotValueText(states[0]) == L"100%");
    for (int i = 1; i < kSlotCount; ++i) {
        assert(!states[i].bound);
        assert(SlotValueText(states[i]) == L"—");
    }

    // A bound device that the snapshot does not hold: bound, but without a level.
    const std::array<SlotBinding, kSlotCount> gone = { SlotBinding{ L"bt:zzz" } };
    const std::array<SlotState, kSlotCount> goneStates =
        BuildSlotStates(devices, gone, preferences);
    assert(goneStates[0].bound);
    assert(SlotValueText(goneStates[0]) == L"?");

    // A device without a level shows the "?" form, not the empty marker.
    const std::array<SlotBinding, kSlotCount> noLevel = { SlotBinding{ L"bt:ccc" } };
    const std::array<SlotState, kSlotCount> noLevelStates =
        BuildSlotStates(devices, noLevel, preferences);
    assert(SlotValueText(noLevelStates[0]) == L"?");

    // The label of a bound slot is the device name, of an empty slot the slot number.
    assert(SlotLabelText(states[0], 0) == L"Bluetooth Mouse");
    assert(SlotLabelText(states[3], 3) == L"Slot 4");

    // The name the user gave a device wins over the name the driver reported.
    DevicePreferences named;
    named.aliases[L"bt:bbb"] = L"办公耳机";
    const std::array<SlotState, kSlotCount> namedStates =
        BuildSlotStates(devices, bindings, named);
    assert(namedStates[0].name == L"办公耳机");
    assert(SlotLabelText(namedStates[0], 0) == L"办公耳机");
    assert(DisplayName(named, devices[1]) == L"办公耳机");

    // A device without an alias keeps the name the driver reported.
    assert(DisplayName(named, devices[2]) == L"Headphones");

    // The tooltip shows the alias, not the original name.
    const std::wstring tooltip = SlotTooltipText(namedStates);
    assert(tooltip.find(L"办公耳机") != std::wstring::npos);
    assert(tooltip.find(L"Bluetooth Mouse") == std::wstring::npos);

    // The alias is shown even while the device is not in the snapshot.
    DevicePreferences named_absent;
    named_absent.aliases[L"bt:zzz"] = L"办公耳机";
    const std::array<SlotBinding, kSlotCount> absent = { SlotBinding{ L"bt:zzz" } };
    const std::array<SlotState, kSlotCount> absentStates =
        BuildSlotStates(devices, absent, named_absent);
    assert(absentStates[0].bound);
    assert(absentStates[0].name == L"办公耳机");

    // An ignored device fills no slot, even when a slot is bound to it.
    DevicePreferences ignored;
    ignored.ignored.push_back(L"bt:bbb");
    assert(IsIgnored(ignored, L"bt:bbb"));
    assert(!IsIgnored(ignored, L"bt:ccc"));
    const std::array<SlotState, kSlotCount> ignoredStates =
        BuildSlotStates(devices, bindings, ignored);
    assert(!ignoredStates[0].bound);
    assert(SlotValueText(ignoredStates[0]) == L"—");
    assert(SlotTooltipText(ignoredStates).find(L"Bluetooth Mouse") == std::wstring::npos);

    // An ignored device that the user bound to a slot by mistake does not show up
    // either.
    const std::array<SlotBinding, kSlotCount> both = { SlotBinding{ L"bt:bbb" },
                                                       SlotBinding{ L"bt:aaa" } };
    const std::array<SlotState, kSlotCount> bothStates =
        BuildSlotStates(devices, both, ignored);
    assert(!bothStates[0].bound);
    assert(bothStates[1].bound);
    assert(bothStates[1].name == L"USB mouse");

    std::puts("presentation_core_test: ok");
    return 0;
}
