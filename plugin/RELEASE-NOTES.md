# WDBatteryPlugin

A TrafficMonitor plugin that shows the battery level of the wireless devices around you:
Bluetooth and 2.4 GHz mice, keyboards, headsets, gamepads and phones.

## Install

1. Extract this zip into the `plugins` directory of your TrafficMonitor installation
   (the directory next to TrafficMonitor.exe; create it when it is missing).
2. Start TrafficMonitor. The plugin appears in the task bar with its eight slots.
3. Open "Options" - "General settings" - "Plugin management" to bind a device to a slot.

The configuration of the plugin lives in `WDBatteryPlugin.ini` inside the same plugin
directory. It is written when you save the options.

## What it reads

- Bluetooth devices that report their level over GATT.
- 2.4 GHz receivers of the vendor drivers Logitech, SteelSeries, Razer and Corsair, plus
  the generic HID battery usage.
- Fast Pair broadcasts (Bluetooth service data 0xFE2C): headphones that broadcast their
  level instead of answering over GATT.

The plugin only reads the battery level of the devices. It sends nothing anywhere.

## License

GPL-3.0. See LICENSE.txt in this zip, and the
[plugin repository](https://github.com/hiipolf/TrafficMonitor-WDBattery-Monitor-Plugin)
for the source.

This plugin is the TrafficMonitor port of the tray application
[BatteryHub](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor) and shares its
device layer. The two are separate products: the plugin does not need BatteryHub, and
BatteryHub does not need the plugin.
