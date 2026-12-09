// Fast Pair battery broadcasts.
//
// Many earbuds report the battery of their parts only in the Fast Pair advertisement:
// the left earbud, the right earbud and the charging case each have their own level.
// Windows reads only one level of them (the standard Battery Service), so the upstream
// app parses the advertisement itself.
//
// The upstream app matches an advertisement to the paired device by Bluetooth address.
// That fails for the devices that broadcast from a rotating random address: the Bose Open
// Earbuds Ultra on the development machine broadcast from a new address every few
// seconds and never from the address Windows paired with. The plugin therefore keeps its
// own view of the advertisements: it groups them by the account key filter the
// advertisement carries, and the user gives every group a name once, in the options
// dialog. From then on the group is recognized by that name, whatever address the device
// broadcasts from.
//
// The parse and the grouping are pure functions over the bytes of an advertisement, so
// they can be tested without a Bluetooth adapter.
#pragma once

#include <string>
#include <vector>

// The seam the upstream Bluetooth watcher calls when a Fast Pair advertisement arrives.
// The plugin provides it instead of the upstream parser (src/drivers/fastpair.cpp), so
// that the plugin sees every advertisement the watcher receives.
void FastPairOnAdvert(unsigned long long address, const unsigned char* data, unsigned int length);

namespace wdbm {

// The battery levels of one advertisement: one level per part of the device. A level of
// -1 means the device did not report that part.
struct FastPairLevels {
    int left = -1;
    int right = -1;
    int box = -1;
    bool left_charging = false;
    bool right_charging = false;
    bool box_charging = false;
};

// The three parts of a device, in the order the advertisement reports them.
enum class FastPairPart { Left, Right, Box };

// One group of advertisements: the advertisements of one device, grouped by the account
// key filter they carry.
struct FastPairSource {
    std::wstring id;                     // the id of the group: the account key filter in hex
    std::wstring address;                // the address of the newest advertisement
    FastPairLevels levels;                // the levels of the newest advertisement
    unsigned long long last_seen_ms = 0;  // the monotonic clock when it was seen
    int addresses = 0;                   // how many different addresses the group used
};

// The name the user gave a group.
struct FastPairBinding {
    std::wstring id;
    std::wstring name;
};

inline bool operator==(const FastPairBinding& a, const FastPairBinding& b) {
    return a.id == b.id && a.name == b.name;
}

inline bool operator!=(const FastPairBinding& a, const FastPairBinding& b) {
    return !(a == b);
}

// Parses one advertisement. Returns false when the payload carries no battery field.
// id is the id of the group the advertisement belongs to.
bool ParseFastPairBroadcast(const unsigned char* data, size_t length, FastPairLevels& levels,
                             std::wstring& id);

// The groups seen in the last few minutes, the newest first.
std::vector<FastPairSource> FastPairSources();

// The name of a part: the left earbud, the right earbud, the charging case.
const wchar_t* FastPairPartName(FastPairPart part);

// The key of one part of a group. The key does not change while the device changes its
// address, so it can be bound to a slot.
std::wstring FastPairPartKey(const std::wstring& id, FastPairPart part);

// The level of one part, and whether that part is charging.
void FastPairPartLevel(const FastPairLevels& levels, FastPairPart part, int& percent, bool& charging);

// One part of a device, as the plugin shows it.
struct FastPairPartReading {
    std::wstring key;      // the key of the part: it does not change with the address
    std::wstring name;     // the name of the part, with the name of the device in front
    int percent = -1;      // the level, or -1 when the device does not report it
    bool charging = false; // whether the part is charging
    bool connected = false; // whether the device was heard recently
};

// The readings of every named group: three per group, one per part. A group that was
// not heard recently still gives its three readings, with an unknown level: the device
// is then "not connected" rather than gone.
std::vector<FastPairPartReading> FastPairPartReadings(const std::vector<FastPairBinding>& bindings,
                                                       const std::vector<FastPairSource>& sources);

}  // namespace wdbm
