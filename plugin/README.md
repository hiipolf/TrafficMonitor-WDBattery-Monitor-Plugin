# WDBattery plugin (TrafficMonitor plugin port)

This directory holds the TrafficMonitor plugin product of this fork. The upstream
Wireless-Device-Battery-Monitor app stays untouched: the plugin is a separate product line
that reuses the upstream portable core.

## The three layers

| Layer | Where | What it does |
| --- | --- | --- |
| Plugin shell | `plugin/WDBatteryPlugin.*`, `plugin/WDBatteryItem.*` | The adapter the host talks to: item enumeration, ids, labels, value texts, tooltip, options-dialog entry, config directory. No business logic. |
| Presentation core | `plugin/slot_model.*` | Pure: device readings + slot bindings → the texts of the eight slots. No Windows, no device, no host interface. |
| Upstream core | `src/devices.cpp`, `src/hid.cpp`, `src/drivers/` | Device state, driver layer and protocol layer, reused as they are. |

Two more pieces sit between the shell and the upstream core:

- `plugin/poll_worker.*` — the background poller. Every device read happens here, on a
  worker thread; the host only ever sees the latest snapshot. Each poll has a deadline: a
  device that does not answer in time is reported as "read nothing" instead of blocking the
  next poll.
- `plugin/device_provider.*` — reads the devices through the upstream layer and turns them
  into readings for the presentation core.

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

`plugin/build-plugin-msvc.bat` builds:

- `build_plugin/WDBatteryPlugin.dll` — the plugin (x64), the only export is
  `TMPluginGetInstance`.
- `build_plugin/tests/presentation_core_test.exe` — the presentation core on its own.
- `build_plugin/tests/fake_host_test.exe` — the in-process fake host.
- `build_plugin/tests/real_device_probe.exe` — a development tool that reads the devices
  of this machine once and prints them.

The upstream app keeps its own build line (`build-msvc.bat` → `BatteryHub.exe`), which the
plugin build does not touch.

## The value texts

| Form | When |
| --- | --- |
| `82%` | the bound device reported a level |
| `⚡82%` | the bound device reported a level and is charging |
| `—` | the slot has no device |
| `?` | the slot has a device, but this poll did not get a level |

The eight slot ids are the fixed strings `wdbm_slot_1` … `wdbm_slot_8`. They do not
depend on the device, its name or the binding order.

Until the options dialog exists (the slot binding ticket), slot 1 takes the first Bluetooth
device that reports a level; the choice is kept once made.

## Status

Already tested on this machine (Windows 11, x64):

| Device | Source | Reading |
| --- | --- | --- |
| UGREEN BLE Mouse | Bluetooth (the level Windows reports) | 80% |

Ported, not tested here (this machine has no 2.4 GHz receiver):

| Device family | Source |
| --- | --- |
| Logitech, SteelSeries, Razer, Corsair receivers | 2.4 GHz receiver |
| Generic USB HID battery usage | USB HID |

Not implemented yet:

| Feature | Ticket |
| --- | --- |
| slot bindings, aliases, ignore list, options dialog | slot binding / aliases tickets |
| Fast Pair broadcast (Bose left/right/case) | Fast Pair ticket |
| 2.4 GHz vendor drivers, verified on real hardware | 2.4 GHz drivers ticket |
| release zip and download page entry | release ticket |
