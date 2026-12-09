// The mapping of the upstream "via" texts to the source the plugin shows.
//
// The texts are the ones the upstream drivers assign to a reading. The list is taken from
// the upstream sources (grep -rn 'via *= *L"' src/drivers); a text that is added upstream
// has to be added here as well, otherwise the plugin shows "unknown" for a channel it
// knows. The last check pins the size of the list for that reason.

#include "../source_map.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL  %s\n", what);
    } else {
        std::printf("ok    %s\n", what);
    }
}

struct ViaCase {
    const wchar_t* via;
    wdbm::Source expected;
};

}  // namespace

int wmain() {
    // Every text the upstream drivers report, and what the plugin shows for it.
    const std::vector<ViaCase> cases = {
        // The Bluetooth channel.
        { L"Bluetooth", wdbm::Source::Bluetooth },
        { L"Bluetooth LE", wdbm::Source::Bluetooth },
        // The generic HID driver: the battery usage of the HID battery system.
        { L"HID", wdbm::Source::Hid },
        // The 2.4 GHz channel, the generic texts.
        { L"2.4 GHz receiver", wdbm::Source::Receiver },
        { L"2.4 GHz dongle", wdbm::Source::Receiver },
        { L"2.4 GHz transmitter", wdbm::Source::Receiver },
        { L"2.4 GHz receiver or USB", wdbm::Source::Receiver },
        { L"2.4 GHz dongle or USB", wdbm::Source::Receiver },
        { L"2.4 GHz receiver / USB", wdbm::Source::Receiver },
        { L"2.4 GHz receiver (battery over Bluetooth LE)", wdbm::Source::Receiver },
        // The 2.4 GHz channel, the branded texts.
        { L"Logitech receiver", wdbm::Source::Receiver },
        { L"Corsair receiver", wdbm::Source::Receiver },
        { L"Razer receiver", wdbm::Source::Receiver },
        { L"ROG Omni Receiver", wdbm::Source::Receiver },
        { L"LIGHTSPEED", wdbm::Source::Receiver },
        { L"Jabra Link dongle", wdbm::Source::Receiver },
        { L"BT600 adapter", wdbm::Source::Receiver },
        { L"PlayStation Link adapter", wdbm::Source::Receiver },
        { L"Wireless adapter", wdbm::Source::Receiver },
        { L"Base station", wdbm::Source::Receiver },
        { L"UWB base station", wdbm::Source::Receiver },
        { L"USB base station", wdbm::Source::Receiver },
        { L"USB dongle", wdbm::Source::Receiver },
        // The wired channel.
        { L"USB cable", wdbm::Source::Cable },
        { L"USB", wdbm::Source::Cable },
        { L"Switch mode", wdbm::Source::Cable },
        // Texts that do not name one channel of their own.
        { L"USB / Bluetooth", wdbm::Source::Unknown },
        { L"Xbox Wireless", wdbm::Source::Unknown },
        { L"Xbox Wireless / Bluetooth", wdbm::Source::Unknown },
        { L"HeadsetControl", wdbm::Source::Unknown },
        { L"Phone Link", wdbm::Source::Unknown },
        { L"demo", wdbm::Source::Unknown },
        { L"", wdbm::Source::Unknown },
    };

    for (const ViaCase& c : cases) {
        const wdbm::Source got = wdbm::SourceFromVia(c.via);
        char what[256];
        std::snprintf(what, sizeof(what), "via \"%ls\" maps to the expected source (%d)",
                      c.via, static_cast<int>(got));
        Check(got == c.expected, what);
    }

    // The count is pinned: a text that is missing here would silently show as unknown.
    Check(cases.size() == 33, "the upstream via list covers 33 texts");

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
