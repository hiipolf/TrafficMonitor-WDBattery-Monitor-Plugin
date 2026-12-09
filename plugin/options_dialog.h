// The options dialog.
//
// The host asks the plugin for it through ShowOptionsDialog. It lists the devices the
// plugin found, lets the user name them and decide which ones to ignore, and lets the user
// put a device into any of the eight slots. The window is built in code, in the same style
// as the upstream app's own dialogs: no resource file.
#pragma once

#include "slot_model.h"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace wdbm {

// What the dialog hands back to the plugin shell.
struct OptionsDialogResult {
    bool accepted = false;
    SlotBindings bindings;
    DevicePreferences preferences;
};

// What the dialog needs from the plugin.
struct OptionsDialogContext {
    // The devices of the latest snapshot.
    std::function<std::vector<DeviceReading>()> get_devices;
    // Asks the background poller for a poll right away; the dialog never reads a device
    // itself.
    std::function<void()> request_poll;
    // The bindings the dialog starts with: an ignored device fills no slot, so it is
    // not in here either.
    SlotBindings initial_bindings;
    // The bindings as they are stored. The untouched slots keep these.
    SlotBindings base_bindings;
    // The names the user gave the devices and the devices they ignore.
    DevicePreferences initial_preferences;
};

// Shows the dialog and waits for the user. hParent is the host's main window.
OptionsDialogResult ShowOptionsDialogWindow(void* hParent, const OptionsDialogContext& context);

}  // namespace wdbm
