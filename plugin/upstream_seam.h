// The seam between the plugin and the upstream app.
//
// Upstream keeps two things that are coupled to its own UI: the set of device keys that
// had readings when the app started, and the extra sections of its diagnostic dump. Both
// live in upstream translation units that the plugin product does not compile (they pull
// in the app's window and history code), so the plugin defines its own minimal versions.
//
// The counters make the seam observable: the fake-host test asserts that enumerating the
// items and reading value texts never enter the upstream poll path.
#pragma once

namespace wdbm {

// Number of times the upstream poll entry point was entered. Upstream calls
// battery_history::KeysAtStartup() exactly once per poll, so this counter observes the
// upstream poll path itself and not only the plugin's wrapper around it.
extern int g_upstream_poll_entries;

// Number of times the upstream HID dump was requested.
extern int g_upstream_dump_calls;

}  // namespace wdbm
