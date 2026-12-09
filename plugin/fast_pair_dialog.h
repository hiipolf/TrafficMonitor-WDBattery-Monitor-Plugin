// The dialog that gives the Fast Pair broadcast groups a name.
//
// A device that broadcasts from a rotating random address (the Bose Open Earbuds Ultra)
// cannot be recognized by its address: the address changes every few seconds. The user
// therefore tells the plugin which group of broadcasts belongs to which device, once, by
// naming the group. From then on the three parts of the device (left earbud, right
// earbud, charging case) show up in the device list of the options dialog as devices of
// their own, and each of them can fill a slot of its own.
#pragma once

#include "fast_pair.h"

#include <vector>

namespace wdbm {

// What the dialog hands back.
struct FastPairDialogResult {
    bool accepted = false;
    std::vector<FastPairBinding> bindings;
};

// Shows the dialog and waits for the user. hParent is the window that owns it.
FastPairDialogResult ShowFastPairDialogWindow(void* hParent,
                                               const std::vector<FastPairBinding>& initial);

}  // namespace wdbm
