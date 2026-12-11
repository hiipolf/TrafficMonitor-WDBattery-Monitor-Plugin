# WDBattery plugin (TrafficMonitor plugin port)

This directory holds the TrafficMonitor plugin product of this fork. The upstream
Wireless-Device-Battery-Monitor app stays untouched: the plugin is a separate product line
that reuses the upstream portable core.

## The three layers

| Layer | Where | What it does |
| --- | --- | --- |
| Plugin shell | `plugin/WDBatteryPlugin.*`, `plugin/WDBatteryItem.*` | The adapter the host talks to: item enumeration, ids, labels, value texts, tooltip, options-dialog entry, config directory. No business logic. |
| Presentation core | `plugin/slot_model.*`, `plugin/source_map.*` | Pure: device readings + slot bindings + the device preferences (names and ignore list) → the texts of the eight slots and the tooltip. No Windows, no device, no host interface. |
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
- `build_plugin/tests/source_map_test.exe` — the channel texts the upstream drivers
  report and the source the plugin shows for each of them.
- `build_plugin/tests/dll_load_test.exe` — loads the built DLL the way the host does
  and looks at the driver set inside it.
- `build_plugin/tests/real_device_probe.exe` — a development tool that reads the devices
  of this machine once and prints them.
- `build_plugin/tests/fast_pair_test.exe` — the Fast Pair broadcast parser and the
  grouping of the broadcasts: the parser of the real advertisement samples, the group of
  a device that broadcasts from different addresses, and the three readings a named group
  gives.

The upstream app keeps its own build line (`build-msvc.bat` → `BatteryHub.exe`), which the
plugin build does not touch.

## The release line

The plugin has its own release line, separate from the upstream app:

- `.github/workflows/plugin-build.yml` builds the plugin with MSVC x64 on Windows,
  runs the plugin tests and packages the zip. It is a workflow of its own, so the
  upstream build line (`build.yml`, `BatteryHub.exe`, the installer) stays exactly as it
  is.
- `plugin/package-plugin.ps1` packages the built DLL into
  `dist/WDBatteryPlugin-<version>-x64.zip`. The zip holds `WDBatteryPlugin.dll` at its
  root, so unpacking it into the `plugins` directory of TrafficMonitor is all that is
  needed. The script checks that the DLL really is an x64 image before it packs it, and
  writes `dist/SHA256SUMS.txt`.
- A tag `wdbm-v<version>` publishes the zip as a release of this fork. The version tags
  of the upstream app (`v<version>`) belong to the upstream product and are not used
  here.

`plugin/RELEASE-NOTES.md` is the readme that travels inside the zip.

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

## The Fast Pair broadcasts

Some headphones do not report their level over GATT: they broadcast it (Fast Pair,
Bluetooth service data 0xFE2C). The upstream app matches such a broadcast by the public
address the device is paired with, and on this machine that address never shows up in the
broadcasts — the earbuds broadcast from a random address that changes. The upstream
matching therefore fails here, and the upstream code stays as it is.

The plugin does it differently: it groups the broadcasts by their account key filter
(the first field of the advertisement) and lets the user bind a group to a name once.
The name is what the device is known by afterwards, so a changing address does not
matter.

- The plugin build does not compile the upstream parser (`src/drivers/fastpair.cpp`).
  `plugin/fast_pair.cpp` takes its place and speaks the same seam the upstream
  Bluetooth watcher calls (`FastPairOnAdvert`), so the watcher of the upstream code
  keeps running and the plugin sees every advertisement it receives.
- "Fast Pair 广播…" in the options dialog lists the groups the plugin heard, with the
  levels of the three parts. The user gives a group a name and binds it. The binding
  does not need the device in the Windows device list: such a device has no GATT battery
  service at all.
- A bound group gives three readings, one per part: the left earbud, the right earbud
  and the charging case. Each of them has its own key (`fp:<group>:left`, `:right`,
  `:box`), so each of them can fill a slot of its own.
- A group that was not heard for five minutes keeps its three readings, but without a
  level: the device is then shown as not connected rather than as gone.

## The configuration

The options dialog (TrafficMonitor → plugin settings → this plugin → "Options") lists the
devices the plugin found and lets the user:

- put one of them into any of the eight slots (one slot holds one device: putting a device
  into a second slot gives it up in the first one),
- give a device a name of their own ("办公耳机"), shown in the slot label, in the
  tooltip and in the options dialog instead of the name the driver reported,
- ignore a device: an ignored device fills no slot and is in neither the tooltip nor the
  list of the options dialog,
- bind a Fast Pair broadcast group to a name (see above), so that the left earbud, the
  right earbud and the charging case of that device each get a slot.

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

[FastPair]
Source1=000000=Bose Open Earbuds Ultra
```

- Without the file the plugin runs on its built-in default: slot 1 takes the first
  Bluetooth device that reports a level.
- A damaged line is skipped; the rest of the file is used.
- An unknown field or section is ignored.
- The ignore list is written sorted and without duplicates, so the order the entries were
  made in does not matter.

## Status

Two lines: the channels and drivers that were measured on a real device, and the ones
that are ported into the product but could not be measured here.

### 已实测的通道与驱动

Measured on this machine (Windows 11, x64):

| 通道 | 驱动 | 设备 | 实测读数 |
| --- | --- | --- | --- |
| 蓝牙 GATT | 上游 Bluetooth 驱动（Windows 电量） | UGREEN BLE Mouse | 80% |

### 移植未实测（2.4 GHz）

Ported into the plugin product, but not measured here: this machine has no 2.4 GHz
receiver and no USB HID battery device. The acceptance of this batch is therefore "the
drivers are in the product, the plugin loads and polls without crashing" — a measured
level is not claimed.

| 驱动 | 通道 | 上游驱动文件 | 在插件产物里的凭据 |
| --- | --- | --- | --- |
| Logitech（HID++：Unifying / Bolt / LIGHTSPEED / G435 / G735） | 2.4 GHz 接收器 | `src/drivers/logitech.cpp`, `logitech_g435_0adf.cpp`, `logitech_g435_jieli.cpp`, `logitech_g735.cpp` | DLL 内含 `logi:` 键前缀与 "Logitech receiver"、"LIGHTSPEED" 通道文本 |
| SteelSeries（Arctis 系列、底座） | 2.4 GHz 接收器 / 底座 | `src/drivers/steelseries.cpp`, `steelseries_elite.cpp` | DLL 内含 `steelseries:` 键前缀与 "UWB base station"、"Base station" 通道文本 |
| Razer | 2.4 GHz 接收器 | `src/drivers/razer.cpp`, `razer_headset.cpp` | DLL 内含 `razer:` 键前缀与 "Razer receiver" 通道文本 |
| Corsair | 2.4 GHz 接收器 | `src/drivers/corsair.cpp` | DLL 内含 `corsair:` 键前缀与 "Corsair receiver" 通道文本 |
| 通用 HID 电池 usage（page 0x06/usage 0x20 与 page 0x85/usage 0x65） | USB HID | `src/drivers/generic.cpp` | DLL 内含 `hid:` 键前缀与 "HID" 通道文本 |

The channel texts above are what the upstream drivers report; the plugin maps them to the
sources it shows (2.4 GHz 接收器 / 蓝牙 GATT / USB 线缆 / USB HID). The mapping lives in
`plugin/source_map.cpp` and is covered by `source_map_test.exe`.

Not implemented yet:

| Feature | Ticket |
| --- | --- |
| 2.4 GHz drivers measured on real hardware (needs a receiver) | 2.4 GHz drivers ticket |
| release zip and download page entry | release ticket |

### 已实测但有保留（Fast Pair）

The Fast Pair path is in the product and its parser is covered by
`fast_pair_test.exe` with the advertisement samples that were measured on this machine
(the Bose Open Earbuds Ultra). The end-to-end reading in the host is not claimed here:
while the earbuds were connected to a phone they broadcast from an address the Windows
Bluetooth stack did not hand to the watcher, so no advertisement arrived during the
measurement. What is measured is the parser, the grouping over changing addresses and
the three readings a bound group gives.

## The upstream regression sweep

The upstream tree of this fork is byte-identical to upstream, so the plugin cannot have
broken it. `run-upstream-tests.sh` (in the repository root) proves it: it replays the
upstream test suite with a MinGW-w64 toolchain, without GNU make.

- The 87 tests the upstream Makefile wires, plus the upstream tests the Makefile leaves
  unwired (the source set of each is listed in `upstream-extra-tests.tsv`): 108 tests.
- Three of them fail on this machine for reasons that have nothing to do with the plugin:
  `update_win_test` (it needs a writable local app folder), `razer_connection_test` and
  `vgn_client_test` (the upstream drivers changed under them). The same three fail on a
  pristine upstream clone, so they are pre-existing, not a regression.
- Two more are timing-sensitive and fail from run to run on both trees
  (`alienware_driver_test`, `audeze_driver_test`).
