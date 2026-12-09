// Presentation core unit test.
//
// Asserts what the host sees, not how the core is written: the four value texts, the
// provisional binding, the slots that stay empty, the name the user gave a device, the
// devices the user ignores, the freshness of a reading and the tooltip that aggregates
// the bound slots. No Windows, no device, no host.

#include "../slot_model.h"

#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

using namespace wdbm;

namespace {

// A fixed moment, so the test does not depend on the clock of the machine.
const std::chrono::system_clock::time_point kNow =
    std::chrono::system_clock::time_point(std::chrono::seconds(1700000000));
constexpr std::uint64_t kTick = 1000000;  // the monotonic tick of that moment

DeviceReading MakeDevice(const wchar_t* key, const wchar_t* name, Source source, int percent,
                          bool charging = false, Category category = Category::Other) {
    DeviceReading d;
    d.key = key;
    d.name = name;
    d.source = source;
    d.percent = percent;
    d.charging = charging;
    d.category = category;
    return d;
}

PresentationInput MakeInput(const std::vector<DeviceReading>& devices,
                             const SlotBindings& bindings,
                             const DevicePreferences& preferences = DevicePreferences()) {
    PresentationInput input;
    input.devices = devices;
    input.bindings = bindings;
    input.preferences = preferences;
    input.now_tick = kTick;
    input.now = kNow;
    input.poll_interval_ms = 15000;
    return input;
}

// How many lines the tooltip has.
size_t LineCount(const std::wstring& text) {
    size_t lines = text.empty() ? 0 : 1;
    for (const wchar_t c : text) {
        if (c == L'\n') ++lines;
    }
    return lines;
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
        MakeDevice(L"bt:bbb", L"Bluetooth Mouse", Source::Bluetooth, 100, false,
                   Category::Mouse),
        MakeDevice(L"bt:ccc", L"Headphones", Source::Bluetooth, -1),
    };
    const std::array<SlotBinding, kSlotCount> bindings = AutoBindings(devices);
    assert(bindings[0].device_key == L"bt:bbb");
    for (int i = 1; i < kSlotCount; ++i) assert(bindings[i].device_key.empty());

    DevicePreferences preferences;

    // The eight slot states: slot 1 shows the bound device, the others stay empty.
    const std::array<SlotState, kSlotCount> states =
        BuildSlotStates(MakeInput(devices, bindings, preferences));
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
        BuildSlotStates(MakeInput(devices, gone, preferences));
    assert(goneStates[0].bound);
    assert(SlotValueText(goneStates[0]) == L"?");

    // A device without a level shows the "?" form, not the empty marker.
    const std::array<SlotBinding, kSlotCount> noLevel = { SlotBinding{ L"bt:ccc" } };
    const std::array<SlotState, kSlotCount> noLevelStates =
        BuildSlotStates(MakeInput(devices, noLevel, preferences));
    assert(SlotValueText(noLevelStates[0]) == L"?");

    // The label of a bound slot is the device name, of an empty slot the slot number.
    assert(SlotLabelText(states[0], 0) == L"Bluetooth Mouse");
    assert(SlotLabelText(states[3], 3) == L"Slot 4");

    // The name the user gave a device wins over the name the driver reported.
    DevicePreferences named;
    named.aliases[L"bt:bbb"] = L"办公耳机";
    const std::array<SlotState, kSlotCount> namedStates =
        BuildSlotStates(MakeInput(devices, bindings, named));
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
        BuildSlotStates(MakeInput(devices, absent, named_absent));
    assert(absentStates[0].bound);
    assert(absentStates[0].name == L"办公耳机");

    // An ignored device fills no slot, even when a slot is bound to it.
    DevicePreferences ignored;
    ignored.ignored.push_back(L"bt:bbb");
    assert(IsIgnored(ignored, L"bt:bbb"));
    assert(!IsIgnored(ignored, L"bt:ccc"));
    const std::array<SlotState, kSlotCount> ignoredStates =
        BuildSlotStates(MakeInput(devices, bindings, ignored));
    assert(!ignoredStates[0].bound);
    assert(SlotValueText(ignoredStates[0]) == L"—");
    assert(SlotTooltipText(ignoredStates).find(L"Bluetooth Mouse") == std::wstring::npos);

    // An ignored device that the user bound to a slot by mistake does not show up
    // either.
    const std::array<SlotBinding, kSlotCount> both = { SlotBinding{ L"bt:bbb" },
                                                       SlotBinding{ L"bt:aaa" } };
    const std::array<SlotState, kSlotCount> bothStates =
        BuildSlotStates(MakeInput(devices, both, ignored));
    assert(!bothStates[0].bound);
    assert(bothStates[1].bound);
    assert(bothStates[1].name == L"USB mouse");

    // The last read times move forward only for a real reading.
    const LastReadTimes read = AdvanceLastReadTimes(LastReadTimes{}, devices, kTick, kNow);
    assert(read.at(L"bt:aaa").tick == kTick);  // a level in range
    assert(read.at(L"bt:bbb").tick == kTick);
    assert(read.find(L"bt:ccc") == read.end());  // no level: the time does not move

    // A sleeping device keeps the time it was last read at.
    DeviceReading sleeping = devices[1];
    sleeping.asleep = true;
    const LastReadTimes after_sleep =
        AdvanceLastReadTimes(read, { sleeping }, kTick + 1000, kNow);
    assert(after_sleep.at(L"bt:bbb").tick == kTick);

    // A device that is gone keeps its time, so what is shown about it ages.
    const LastReadTimes after_gone =
        AdvanceLastReadTimes(read, { devices[0] }, kTick + 1000, kNow);
    assert(after_gone.at(L"bt:bbb").tick == kTick);

    // The freshness of a reading follows the time since it was taken.
    PresentationInput fresh_input = MakeInput(devices, bindings);
    fresh_input.last_read[L"bt:bbb"] = LastRead{ kTick, kNow };
    assert(BuildSlotStates(fresh_input)[0].freshness == reading_freshness::State::Fresh);

    PresentationInput delayed_input = fresh_input;
    delayed_input.now_tick = kTick + 5 * 60 * 1000;  // five minutes later
    assert(BuildSlotStates(delayed_input)[0].freshness == reading_freshness::State::Delayed);

    PresentationInput stale_input = fresh_input;
    stale_input.now_tick = kTick + 20 * 60 * 1000;  // twenty minutes later
    assert(BuildSlotStates(stale_input)[0].freshness == reading_freshness::State::Stale);

    // A device that was never read: the freshness is unknown.
    PresentationInput unknown_input = MakeInput(devices, gone);
    assert(BuildSlotStates(unknown_input)[0].freshness == reading_freshness::State::Unknown);

    // The freshness is shown in words.
    assert(FreshnessText(reading_freshness::State::Fresh) == L"新鲜");
    assert(FreshnessText(reading_freshness::State::Delayed) == L"偏旧");
    assert(FreshnessText(reading_freshness::State::Stale) == L"陈旧");
    assert(FreshnessText(reading_freshness::State::Unknown) == L"未知");

    // The tooltip holds one line per bound slot, with everything the host should show.
    const std::array<SlotState, kSlotCount> fresh = BuildSlotStates(fresh_input);
    const std::wstring full = SlotTooltipText(fresh);
    assert(LineCount(full) == 1);
    assert(full.find(L"Bluetooth Mouse") != std::wstring::npos);  // the name
    assert(full.find(L"鼠标") != std::wstring::npos);            // the category
    assert(full.find(L"蓝牙 GATT") != std::wstring::npos);        // the source
    assert(full.find(L"100%") != std::wstring::npos);             // the level
    assert(full.find(L"未充电") != std::wstring::npos);           // the charging state
    assert(full.find(ClockTimeText(kNow)) != std::wstring::npos); // the last read time
    assert(full.find(L"新鲜") != std::wstring::npos);             // the freshness

    // A charging device says so in the tooltip.
    PresentationInput charging_input = fresh_input;
    charging_input.devices[1].charging = true;
    const std::wstring charging_tooltip = SlotTooltipText(BuildSlotStates(charging_input));
    assert(charging_tooltip.find(L"充电中") != std::wstring::npos);

    // A device that was never read has no time in the tooltip, and its freshness is
    // unknown.
    const std::wstring unknown_tooltip = SlotTooltipText(BuildSlotStates(unknown_input));
    assert(unknown_tooltip.find(L"—") != std::wstring::npos);
    assert(unknown_tooltip.find(L"未知") != std::wstring::npos);

    // Two bound slots give two lines, an unbound slot gives none.
    const std::array<SlotBinding, kSlotCount> two = { SlotBinding{ L"bt:bbb" },
                                                      SlotBinding{ L"bt:aaa" } };
    PresentationInput two_input = MakeInput(devices, two);
    two_input.last_read[L"bt:bbb"] = LastRead{ kTick, kNow };
    two_input.last_read[L"bt:aaa"] = LastRead{ kTick, kNow };
    assert(LineCount(SlotTooltipText(BuildSlotStates(two_input))) == 2);
    assert(LineCount(SlotTooltipText(BuildSlotStates(MakeInput(devices, bindings)))) == 1);

    std::puts("presentation_core_test: ok");
    return 0;
}
