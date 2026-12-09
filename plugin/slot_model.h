// Presentation core for the eight slots.
//
// Everything here is a pure function of its input: no device I/O, no Windows calls, no
// globals. The host reads these texts on its own threads, so the presentation core must
// never block and must never touch a device (ADR 0001).
#pragma once

#include <string>

namespace wdbm {

// The plugin exposes exactly eight fixed slots (ADR 0002). The host freezes the item set
// when it enumerates the plugin, so the count is part of the contract, not a setting.
inline constexpr int kSlotCount = 8;

// A slot is unbound until the user binds a device to it in the options dialog.
// Until then it shows the empty marker and never polls anything.
struct SlotState {
    bool bound = false;
    bool charging = false;
    int percent = -1;             // 0..100, -1 = unknown
    std::wstring name;            // display name of the bound device
};

// Slot id of a slot index, e.g. L"wdbm_slot_1". Fixed strings: the id does not depend on
// the bound device, its name or the order the user bound them in.
// Returns nullptr when the index is out of range.
const wchar_t* SlotId(int index);

// Value text of a slot: L"—" when unbound or unknown, L"?", L"82%" or L"\u26a182%".
std::wstring SlotValueText(const SlotState& state);

// Label text of a slot: the device name once bound, otherwise the slot number.
std::wstring SlotLabelText(const SlotState& state, int index);

// Fixed sample text; the host uses it to size the display area.
const wchar_t* SlotValueSampleText();

}  // namespace wdbm
