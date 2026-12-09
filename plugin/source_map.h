// Maps the upstream "via" text to the source the plugin shows.
//
// The upstream drivers report where a reading came from as a free-form text
// ("2.4 GHz receiver", "Logitech receiver", "USB cable", ...). The plugin shows a small
// fixed vocabulary instead, so the texts are mapped here: one place, one rule per text.
#pragma once

#include "slot_model.h"

#include <string>

namespace wdbm {

// The source of a reading, from the upstream "via" text.
Source SourceFromVia(const std::wstring& via);

}  // namespace wdbm
