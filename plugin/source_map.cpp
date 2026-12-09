#include "source_map.h"

#include <algorithm>
#include <cwctype>

namespace wdbm {

namespace {

// The upstream texts are written in a mix of cases ("Base station", "ROG Omni Receiver",
// "2.4 GHz receiver"), so the comparison is done on the lower-cased text.
std::wstring Lowered(std::wstring text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(::towlower(c)); });
    return text;
}

bool Has(const std::wstring& text, const wchar_t* needle) {
    return text.find(needle) != std::wstring::npos;
}

}  // namespace

// The rules, in order:
//
// 1. the generic HID driver reports "HID";
// 2. a Fast Pair broadcast reports "Fast Pair";
// 3. a text that names both USB and Bluetooth (the Logitech and Corsair "USB / Bluetooth")
//    does not say how the reading was taken, so it stays unknown;
// 4. "Bluetooth" and "Bluetooth LE" are the Bluetooth channel;
// 5. the 2.4 GHz channel: the generic texts ("2.4 GHz receiver", "2.4 GHz dongle",
//    "2.4 GHz transmitter") and the branded ones the vendor drivers use ("Logitech receiver",
//    "Corsair receiver", "Razer receiver", "ROG Omni Receiver", "LIGHTSPEED",
//    "Jabra Link dongle", "BT600 adapter", "PlayStation Link adapter", "Wireless adapter",
//    "Base station", "UWB base station", "USB base station", "USB dongle");
// 6. what is plugged in: "USB cable", "USB", "Switch mode";
// 7. what is left is unknown.
Source SourceFromVia(const std::wstring& via) {
    if (via.empty()) return Source::Unknown;
    if (via == L"HID") return Source::Hid;
    const std::wstring text = Lowered(via);
    if (Has(text, L"fast pair")) return Source::FastPair;
    if (Has(text, L"bluetooth") && Has(text, L"usb")) return Source::Unknown;
    if (text == L"bluetooth" || text == L"bluetooth le") return Source::Bluetooth;
    if (Has(text, L"2.4 ghz")) return Source::Receiver;
    if (Has(text, L"receiver") || Has(text, L"dongle") || Has(text, L"adapter") ||
        Has(text, L"base station") || Has(text, L"lightspeed") || Has(text, L"transmitter")) {
        return Source::Receiver;
    }
    if (Has(text, L"usb") || Has(text, L"cable")) return Source::Cable;
    if (text == L"switch mode") return Source::Cable;
    return Source::Unknown;
}

}  // namespace wdbm
