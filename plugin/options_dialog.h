// The options dialog.
//
// The host asks the plugin for it through ShowOptionsDialog. It lists the devices the
// plugin found and lets the user put one of them into any of the eight slots. The window
// is built in code, in the same style as the upstream app's own dialogs: no resource file.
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
};

// What the dialog needs from the plugin.
struct OptionsDialogContext {
    // The devices of the latest snapshot.
    std::function<std::vector<DeviceReading>()> get_devices;
    // Asks the background poller for a poll right away; the dialog never reads a device
    // itself.
    std::function<void()> request_poll;
    // The bindings the dialog starts with.
    SlotBindings initial_bindings;
};

// Shows the dialog and waits for the user. hParent is the host's main window.
OptionsDialogResult ShowOptionsDialogWindow(void* hParent, const OptionsDialogContext& context);

}  // namespace wdbm
