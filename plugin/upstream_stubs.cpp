#include "upstream_seam.h"

// Upstream headers; only their declarations are needed here.
#include "battery_history.h"
#include "report.h"

#include <set>
#include <string>

namespace wdbm {
int g_upstream_poll_entries = 0;
int g_upstream_dump_calls = 0;
}  // namespace wdbm

namespace battery_history {

// Plugin-side replacement for the upstream implementation in battery_history.cpp.
// The plugin has no history file, so the startup key set is empty.
const std::set<std::wstring>& KeysAtStartup() {
    ++wdbm::g_upstream_poll_entries;  // upstream calls this once per poll
    static const std::set<std::wstring> kEmpty;
    return kEmpty;
}

}  // namespace battery_history

namespace report {

// Plugin-side replacement for the upstream implementation in report.cpp.
// The plugin never dumps HID collections, so there is nothing to report.
std::wstring DumpExtras() {
    ++wdbm::g_upstream_dump_calls;
    return std::wstring();
}

}  // namespace report
