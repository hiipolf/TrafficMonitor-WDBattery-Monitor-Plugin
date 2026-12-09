// Presentation core.
//
// Turns device readings and slot bindings into the texts the host shows. Pure: no device
// I/O, no Windows calls, no host interface, no globals. The host reads these texts on its
// own threads, so this layer must never block and must never touch a device (ADR 0001).
#pragma once

#include <array>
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

// Puts a device into a slot. A device fills at most one slot: if it was in another slot,
// that slot is released.
void AssignDeviceExclusive(SlotBindings& bindings, int slot, const std::wstring& device_key);

// Applies the user's choices to the current bindings. Only the slots the user touched are
// taken over; a device chosen in two touched slots ends up in the one touched last.
SlotBindings ApplySlotChoices(const SlotBindings& current,
                               const std::array<std::wstring, kSlotCount>& wanted,
                               const std::array<bool, kSlotCount>& touched);

// What one slot shows.
struct SlotState {
    bool bound = false;
    bool charging = false;
    int percent = -1;
    std::wstring name;
    Source source = Source::Unknown;
    Category category = Category::Other;
};

// The id of a slot. Fixed strings: the id does not depend on the bound device, its name or
// the order the user bound them in.
const wchar_t* SlotId(int index);

// The four value texts: "82%", "\u26a182%", "\u2014" (unbound slot), "?" (bound, no level).
std::wstring SlotValueText(const SlotState& state);

// The label of a slot: the device name once bound, otherwise the slot number.
std::wstring SlotLabelText(const SlotState& state, int index);

// Fixed sample text; the host uses it to size the display area.
const wchar_t* SlotValueSampleText();

// The eight slot states for a snapshot and a set of bindings. A slot whose binding names a
// device that the snapshot does not hold stays bound, with no level: that is the "?" case.
std::array<SlotState, kSlotCount> BuildSlotStates(const std::vector<DeviceReading>& devices,
                                                   const SlotBindings& bindings);

// The provisional binding used before the options dialog exists: slot 1 takes the first
// Bluetooth device that reports a level. Candidates are ordered by key, so the choice does
// not change between polls. Slot bindings the user makes later replace this.
SlotBindings AutoBindings(const std::vector<DeviceReading>& devices);

// The source and the category as they are shown in the tooltip.
std::wstring SourceText(Source source);
std::wstring CategoryText(Category category);

}  // namespace wdbm
