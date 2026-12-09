# WDBattery plugin (TrafficMonitor plugin port)

This directory holds the TrafficMonitor plugin product of this fork. The upstream
Wireless-Device-Battery-Monitor app stays untouched: the plugin is a separate product line
that reuses the upstream portable core.

## What is compiled here

- `plugin/` — the plugin shell, the presentation core (slot model), the upstream seam
  stubs and the device provider.
- `src/devices.cpp`, `src/hid.cpp`, `src/drivers/` — the upstream portable core:
  device state, driver layer and protocol layer.

## What is not compiled here

The upstream UI and app translation units (main, widget, dashboard, report,
battery_history, battery_intelligence, i18n, hid_listener, dialogs, status_json,
update_*). Two of them reach into the upstream app from the core, so the plugin provides
its own minimal versions in `plugin/upstream_stubs.cpp`:

| Upstream symbol | Plugin replacement | Why |
| --- | --- | --- |
| `battery_history::KeysAtStartup()` | empty key set | the plugin has no history file |
| `report::DumpExtras()` | empty text | the plugin never dumps HID collections |

## Build

`plugin/build-plugin-msvc.bat` builds `build_plugin/WDBatteryPlugin.dll` (x64) and the
in-process fake-host test. The upstream app keeps its own build line
(`build-msvc.bat` → `BatteryHub.exe`), which the plugin build does not touch.
