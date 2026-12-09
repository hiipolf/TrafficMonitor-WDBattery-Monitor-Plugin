// Presentation core.
//
// Turns device readings, slot bindings and the user's device preferences into the texts
// the host shows. Pure: no device I/O, no Windows calls, no host interface, no globals.
// The host reads these texts on its own threads, so this layer must never block and must
// never touch a device (ADR 0001).
#pragma once

// The upstream portable display-name preferences. The device's key and the name the driver
// reported stay unchanged; an alias changes the presentation only.
#include "device_aliases.h"

// The upstream portable freshness policy: the same thresholds, the same rule about which
// reading refreshes the timestamp.
#include "reading_freshness.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace wdbm {

inline constexpr int kSlotCount = 8;

// The category of a device (an attribute of the slot binding, not of the device itself).
enum class Category { Other, Mouse, Headset, Keyboard, Gamepad, Phone, Microphone, Speaker };

// Where a reading came from.
enum class Source { Unknown, Bluetooth, Receiver, Cable, FastPair, Hid };

// One device reading, as the snapshot holds it.
struct DeviceReading {
    std::wstring key;                  // stable identity of the device across polls
    std::wstring name;                 // display name
    Source source = Source::Unknown;
    Category category = Category::Other;
    int percent = -1;                  // 0..100, -1 = the device answered but the level is unknown
    bool charging = false;
    bool connected = true;
    bool asleep = false;               // the device answered, but it is sleeping
};

// Which device fills a slot. An empty key means the slot is unbound.
struct SlotBinding {
    std::wstring device_key;
};

inline bool operator==(const SlotBinding& a, const SlotBinding& b) {
    return a.device_key == b.device_key;
}

// The bindings of all eight slots: which device fills which slot.
using SlotBindings = std::array<SlotBinding, kSlotCount>;

// What the user prefers for the devices: a name of their own for some of them, and the
// devices they want to ignore.
struct DevicePreferences {
    aliases::AliasMap aliases;          // device key -> the name the user gave it
    std::vector<std::wstring> ignored;  // device keys, sorted and without duplicates
};

// Whether the user ignores this device: it fills no slot and is not offered anywhere.
bool IsIgnored(const DevicePreferences& preferences, const std::wstring& device_key);

// The name the device is shown under: the alias when the user gave one, the name the
// driver reported otherwise.
std::wstring DisplayName(const DevicePreferences& preferences, const DeviceReading& device);

// Puts a device into a slot. A device fills at most one slot: if it was in another slot,
// that slot is released.
void AssignDeviceExclusive(SlotBindings& bindings, int slot, const std::wstring& device_key);

// Applies the user's choices to the current bindings. Only the slots the user touched are
// taken over; a device chosen in two touched slots ends up in the one touched last.
SlotBindings ApplySlotChoices(const SlotBindings& current,
                               const std::array<std::wstring, kSlotCount>& wanted,
                               const std::array<bool, kSlotCount>& touched);

// When a device was last read: the monotonic tick (the age of the reading) and the wall
// clock time (what the tooltip shows). A tick of zero means the device was never read.
struct LastRead {
    std::uint64_t tick = 0;
    std::chrono::system_clock::time_point at{};
};

// When each device was last read, by device key.
using LastReadTimes = std::map<std::wstring, LastRead>;

// Advances the last read times with the readings of a snapshot. Only a confirmed reading
// (the device is connected, awake and reports a level) makes a device fresh again; a
// device that is gone, asleep or silent keeps the time it was last read at, so what is
// shown about it ages.
LastReadTimes AdvanceLastReadTimes(const LastReadTimes& current,
                                    const std::vector<DeviceReading>& devices,
                                    std::uint64_t now_tick,
                                    std::chrono::system_clock::time_point now);

// What one slot shows.
struct SlotState {
    bool bound = false;
    bool charging = false;
    int percent = -1;
    std::wstring name;
    Source source = Source::Unknown;
    Category category = Category::Other;
    LastRead last_read;                                    // when the device was last read
    reading_freshness::State freshness = reading_freshness::State::Unknown;
};

// Everything the presentation core needs to build the texts of the eight slots.
struct PresentationInput {
    std::vector<DeviceReading> devices;          // the readings of the latest snapshot
    SlotBindings bindings;                        // which device fills which slot
    DevicePreferences preferences;                // the names and the ignore list
    LastReadTimes last_read;                      // when each device was last read
    std::uint64_t now_tick = 0;                  // the monotonic clock, for the age
    std::chrono::system_clock::time_point now{}; // the wall clock, for the tooltip
    unsigned poll_interval_ms = 15000;            // the poll interval, for the thresholds
};

// The id of a slot. Fixed strings: the id does not depend on the bound device, its name or
// the order the user bound them in.
const wchar_t* SlotId(int index);

// The four value texts: "82%", "\u26a182%", "\u2014" (unbound slot), "?" (bound, no level).
std::wstring SlotValueText(const SlotState& state);

// The label of a slot: the name of the device once bound, otherwise the slot number.
std::wstring SlotLabelText(const SlotState& state, int index);

// Fixed sample text; the host uses it to size the display area.
const wchar_t* SlotValueSampleText();

// The eight slot states for a snapshot, a set of bindings and the user's preferences.
// An ignored device fills no slot: the slot it was in becomes free. A device with an alias
// is shown under that alias, also while it is not in the snapshot.
std::array<SlotState, kSlotCount> BuildSlotStates(const PresentationInput& input);

// The tooltip of the plugin: one line per bound slot, with the name, the category, the
// source, the level, the charging state, the time of the last read and the freshness. An
// ignored device fills no slot, so it is not in here.
std::wstring SlotTooltipText(const std::array<SlotState, kSlotCount>& states);

// The binding used before the user makes one: slot 1 takes the first Bluetooth device that
// reports a level. Candidates are ordered by key, so the choice does not change between
// polls. Slot bindings the user makes later replace this.
SlotBindings AutoBindings(const std::vector<DeviceReading>& devices);

// The source and the category as they are shown in the tooltip.
std::wstring SourceText(Source source);
std::wstring CategoryText(Category category);

// The freshness as it is shown in the tooltip.
std::wstring FreshnessText(reading_freshness::State state);

// The time of day of a moment, as the tooltip shows it ("19:22:31").
std::wstring ClockTimeText(std::chrono::system_clock::time_point at);

}  // namespace wdbm
