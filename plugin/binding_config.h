// The plugin's own configuration: the slot bindings, as INI text.
//
// The plugin writes this file into the host's plugin directory. The upstream tray app
// keeps its own configuration in the registry; neither side writes the other's.
#pragma once

#include "slot_model.h"

#include <string>

namespace wdbm {

// The INI text of the bindings.
//
//   [Slots]
//   Slot1=bt:{57603A7F-AFD8-5153-981D-EB04A6B96838}
//   Slot2=
std::wstring SerializeBindings(const SlotBindings& bindings);

// Reads the INI text of the bindings. A line that is not a binding is skipped, an unknown
// field or section is ignored: a damaged file never fails the whole read. The return
// value says whether the text held a recognizable configuration at all; if it did not, the
// caller keeps the built-in default.
bool ParseBindings(const std::wstring& text, SlotBindings& out);

}  // namespace wdbm
