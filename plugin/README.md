# WDBattery plugin (TrafficMonitor plugin port)

This directory holds the TrafficMonitor plugin product of this fork. The upstream
Wireless-Device-Battery-Monitor app stays untouched: the plugin is a separate product line
that reuses the upstream portable core.

## The three layers

| Layer | Where | What it does |
| --- | --- | --- |
| Plugin shell | `plugin/WDBatteryPlugin.*`, `plugin/WDBatteryItem.*` | The adapter the host talks to: item enumeration, ids, labels, value texts, tooltip, options-dialog entry, config directory. No business logic. |
| Presentation core | `plugin/slot_model.*` | Pure: device readings + slot bindings + the device preferences (names and ignore list) → the texts of the eight slots and the tooltip. No Windows, no device, no host interface. |
| Upstream core | `src/devices.cpp`, `src/hid.cpp`, `src/drivers/` | Device state, driver layer and protocol layer, reused as they are. |

Three more pieces sit between the shell and the upstream core:

- `plugin/poll_worker.*` — the background poller. Every device read happens here, on a
  worker thread; the host only ever sees the latest snapshot. Each poll has a deadline: a
  device that does not answer in time is reported as "read nothing" instead of blocking the
  next poll.
- `plugin/device_provider.*` — reads the devices through the upstream layer and turns them
  into readings for the presentation core.
- `plugin/plugin_config.*`, `plugin/config_store.*` — the whole configuration (the slot
  bindings, the names the user gave the devices, the devices they ignore) as text and as a
  file: the text form (a small INI) is pure, the file form lives in the host's plugin
  directory.
- `plugin/options_dialog.*` — the options window the host opens: the devices it found,
  one picker per slot, a name field and an ignore switch per device.

## What is not compiled here

The upstream UI and app translation units (main, widget, dashboard, report,
battery_history, battery_intelligence, i18n, hid_listener, dialogs, status_json,
update_*). Two of them reach into the upstream app from the core, so the plugin provides
its own minimal versions in `plugin/upstream_stubs.cpp`:

| Upstream symbol | Plugin replacement | Why |
| --- | --- | --- |
| `battery_history::KeysAtStartup()` | empty key set | the plugin has no history file |
| `report::DumpExtras()` | empty text | the plugin never dumps HID collections |

The plugin also has its own configuration. The upstream app keeps its settings in the
registry; the plugin never reads or writes them. The two never affect each other.

## Build

`plugin/build-plugin-msvc.bat` builds:

- `build_plugin/WDBatteryPlugin.dll` — the plugin (x64), the only export is
  `TMPluginGetInstance`.
- `build_plugin/tests/presentation_core_test.exe` — the presentation core on its own.
- `build_plugin/tests/config_roundtrip_test.exe` — the configuration (bindings, names,
  ignore list) as text and as a file.
- `build_plugin/tests/options_dialog_test.exe` — the options window: it opens it, looks
  at the pickers and closes it again.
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

## The tooltip

The host shows one tooltip for the whole plugin, not one per slot: one line per bound
slot, with the name the user gave the device, the category, the source, the level, the
charging state, the time of the last read and how fresh that reading is. A slot without
a device is not in the tooltip.

```
办公耳机  耳机  蓝牙 GATT  55%  充电中  19:22:31  新鲜
```

The freshness follows the upstream policy (`src/reading_freshness.h`, reused as it is):
only a connected, awake device that reports a level refreshes its timestamp, so a device
that goes quiet keeps the reading it had and that reading ages.

| Freshness | When |
| --- | --- |
| 新鲜 | the device was read recently |
| 偏旧 | the reading is two poll intervals old or more (at least three minutes) |
| 陈旧 | the reading is three poll intervals old or more (at least ten minutes) |
| 未知 | the device was never read |

## The configuration

The options dialog (TrafficMonitor → plugin settings → this plugin → "Options") lists the
devices the plugin found and lets the user:

- put one of them into any of the eight slots (one slot holds one device: putting a device
  into a second slot gives it up in the first one),
- give a device a name of their own ("办公耳机"), shown in the slot label, in the
  tooltip and in the options dialog instead of the name the driver reported,
- ignore a device: an ignored device fills no slot and is in neither the tooltip nor the
  list of the options dialog.

The configuration is written to `plugins\WDBatteryPlugin.ini` in the host's config
directory and is read again when the host starts:

```ini
[Slots]
Slot1=bt:{57603A7F-AFD8-5153-981D-EB04A6B96838}
Slot2=hid:046D:B33A

[Aliases]
Alias1=bt:{57603A7F-AFD8-5153-981D-EB04A6B96838}=办公耳机

[Ignored]
Ignore1=hid:046D:B33A
```

- Without the file the plugin runs on its built-in default: slot 1 takes the first
  Bluetooth device that reports a level.
- A damaged line is skipped; the rest of the file is used.
- An unknown field or section is ignored.
- The ignore list is written sorted and without duplicates, so the order the entries were
  made in does not matter.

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
| device aliases, ignore list | aliases / ignore list ticket |
| Fast Pair broadcast (Bose left/right/case) | Fast Pair ticket |
| 2.4 GHz vendor drivers, verified on real hardware | 2.4 GHz drivers ticket |
| release zip and download page entry | release ticket |
