// The plugin's own configuration: the slot bindings, the names the user gave the
// devices and the devices they want to ignore.
//
// The plugin writes this into the host's plugin directory. The upstream tray app keeps its
// own configuration in the registry; neither side writes the other's.
#pragma once

#include "fast_pair.h"
#include "slot_model.h"

#include <string>
#include <vector>

namespace wdbm {

// Everything the user configured.
struct PluginConfig {
    SlotBindings slots{};
    DevicePreferences preferences{};
    // The names the user gave the Fast Pair broadcast groups. A group without a name is
    // not shown: the user has to say which device it is, once.
    std::vector<FastPairBinding> fast_pair{};
};

inline bool operator==(const PluginConfig& a, const PluginConfig& b) {
    return a.slots == b.slots && a.preferences.aliases == b.preferences.aliases &&
           a.preferences.ignored == b.preferences.ignored && a.fast_pair == b.fast_pair;
}

// The INI text of the configuration:
//
//   [Slots]
//   Slot1=bt:{57603A7F-AFD8-5153-981D-EB04A6B96838}
//
//   [Aliases]
//   Alias1=bt:{57603A7F-AFD8-5153-981D-EB04A6B96838}=办公耳机
//
//   [Ignored]
//   Ignore1=bt:{C4BE8B0A-1234-5678-9ABC-DEF012345678}
//
//   [FastPair]
//   Source1=000000=Bose Open Earbuds Ultra
std::wstring SerializeConfig(const PluginConfig& config);

// Reads the INI text of the configuration. A line that cannot be read is skipped, an
// unknown field or section is ignored: a damaged file never fails the whole read. The
// return value says whether the text held a recognizable configuration at all; if it did
// not, the caller keeps the built-in default.
bool ParseConfig(const std::wstring& text, PluginConfig& out);

}  // namespace wdbm
