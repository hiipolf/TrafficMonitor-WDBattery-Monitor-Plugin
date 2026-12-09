// The Fast Pair layer of the plugin.
//
// Two things live here:
//  - the pure parse of a Fast Pair advertisement (the level of every part of the device),
//  - the seam the upstream watcher calls when an advertisement arrives.
//
// The seam replaces the upstream implementation of src/drivers/fastpair.cpp: that file is
// left out of the plugin build (the upstream sources themselves stay untouched), because
// the plugin has to see the advertisements the upstream watcher receives. The upstream
// behaviour is kept: the levels are still stored per Bluetooth address, so the upstream
// driver still finds the level of a device that broadcasts from the address Windows
// paired with.
#include "fast_pair.h"

#include <windows.h>

#include "drivers/ble_adverts.h"

#include <algorithm>
#include <map>
#include <set>

namespace {

// How long an advertisement counts as "seen recently". The upstream app uses the same
// window for the levels it keeps per address.
constexpr ULONGLONG kFreshMs = 5 * 60 * 1000;

SRWLOCK g_lock = SRWLOCK_INIT;

// The upstream view: the levels of every address that sent an advertisement.
std::map<UINT64, FastPairBattery> g_battery;

// The plugin view: the advertisements grouped by the account key filter they carry.
struct Group {
    wdbm::FastPairLevels levels;
    UINT64 address = 0;
    ULONGLONG tick = 0;
    std::set<UINT64> addresses;
};

std::map<std::wstring, Group> g_groups;

// The level of one part of the device: bit 7 says the part is charging, bits 0-6 hold
// the level, 0x7F means the device does not know.
int Component(BYTE b, bool& charging) {
    const int level = b & 0x7F;
    charging = level <= 100 && (b & 0x80) != 0;
    return level <= 100 ? level : -1;
}

// The account key filter of the advertisement, in hex. The filter is the first field of
// type 0 or 2; a device that sends none (the Bose) has an empty filter, and all the
// advertisements of such a device end up in one group.
std::wstring FilterHex(const BYTE* d, UINT32 n) {
    std::wstring hex;
    for (UINT32 i = 1; i < n;) {
        const UINT32 len = d[i] >> 4;
        const UINT32 type = d[i] & 0x0F;
        if (i + 1 + len > n) break;
        if ((type == 0 || type == 2) && len > 0) {
            for (UINT32 k = 0; k < len && k < 3; ++k) {
                wchar_t buffer[4]{};
                swprintf_s(buffer, 4, L"%02X", static_cast<unsigned>(d[i + 1 + k]));
                hex += buffer;
            }
            return hex;
        }
        i += 1 + len;
    }
    return hex;
}

// The address of a Bluetooth device, as Windows writes it.
std::wstring FormatAddress(UINT64 address) {
    wchar_t buffer[32]{};
    swprintf_s(buffer, 32, L"%02X:%02X:%02X:%02X:%02X:%02X",
               static_cast<unsigned>((address >> 40) & 0xFF), static_cast<unsigned>((address >> 32) & 0xFF),
               static_cast<unsigned>((address >> 24) & 0xFF), static_cast<unsigned>((address >> 16) & 0xFF),
               static_cast<unsigned>((address >> 8) & 0xFF), static_cast<unsigned>(address & 0xFF));
    return buffer;
}

}  // namespace

namespace wdbm {

bool ParseFastPairBroadcast(const unsigned char* data, size_t length, FastPairLevels& levels,
                             std::wstring& id) {
    if (data == nullptr || length < 2 || data[0] != 0x00) return false;
    const BYTE* d = data;
    const UINT32 n = static_cast<UINT32>(length);
    const std::wstring filter = FilterHex(d, n);
    for (UINT32 i = 1; i < n;) {
        const UINT32 len = d[i] >> 4;
        const UINT32 type = d[i] & 0x0F;
        if (i + 1 + len > n) return false;
        if ((type == 3 || type == 4) && len >= 1) {
            levels.left = Component(d[i + 1], levels.left_charging);
            if (len >= 2) levels.right = Component(d[i + 2], levels.right_charging);
            if (len >= 3) levels.box = Component(d[i + 3], levels.box_charging);
            id = filter.empty() ? L"none" : filter;
            return levels.left >= 0 || levels.right >= 0 || levels.box >= 0;
        }
        i += 1 + len;
    }
    return false;
}

std::vector<FastPairSource> FastPairSources() {
    const ULONGLONG now = GetTickCount64();
    std::vector<FastPairSource> sources;
    AcquireSRWLockShared(&g_lock);
    for (const auto& entry : g_groups) {
        if (now - entry.second.tick >= kFreshMs) continue;
        FastPairSource source;
        source.id = entry.first;
        source.address = FormatAddress(entry.second.address);
        source.levels = entry.second.levels;
        source.last_seen_ms = entry.second.tick;
        source.addresses = static_cast<int>(entry.second.addresses.size());
        sources.push_back(source);
    }
    ReleaseSRWLockShared(&g_lock);
    std::sort(sources.begin(), sources.end(),
              [](const FastPairSource& a, const FastPairSource& b) { return a.last_seen_ms > b.last_seen_ms; });
    return sources;
}

const wchar_t* FastPairPartName(FastPairPart part) {
    switch (part) {
    case FastPairPart::Left: return L"左耳";
    case FastPairPart::Right: return L"右耳";
    case FastPairPart::Box: return L"充电盒";
    }
    return L"";
}

std::wstring FastPairPartKey(const std::wstring& id, FastPairPart part) {
    const wchar_t* suffix = L"";
    switch (part) {
    case FastPairPart::Left: suffix = L"left"; break;
    case FastPairPart::Right: suffix = L"right"; break;
    case FastPairPart::Box: suffix = L"box"; break;
    }
    return L"fp:" + id + L":" + suffix;
}

std::vector<FastPairPartReading> FastPairPartReadings(const std::vector<FastPairBinding>& bindings,
                                                       const std::vector<FastPairSource>& sources) {
    std::vector<FastPairPartReading> readings;
    for (const FastPairBinding& binding : bindings) {
        const FastPairSource* source = nullptr;
        for (const FastPairSource& candidate : sources) {
            if (candidate.id == binding.id) {
                source = &candidate;
                break;
            }
        }
        const std::wstring name = binding.name.empty() ? L"Fast Pair " + binding.id : binding.name;
        for (FastPairPart part : { FastPairPart::Left, FastPairPart::Right, FastPairPart::Box }) {
            FastPairPartReading reading;
            reading.key = FastPairPartKey(binding.id, part);
            reading.name = name + L" " + FastPairPartName(part);
            if (source) FastPairPartLevel(source->levels, part, reading.percent, reading.charging);
            reading.connected = source != nullptr;
            readings.push_back(std::move(reading));
        }
    }
    return readings;
}

void FastPairPartLevel(const FastPairLevels& levels, FastPairPart part, int& percent, bool& charging) {
    switch (part) {
    case FastPairPart::Left:
        percent = levels.left;
        charging = levels.left_charging;
        break;
    case FastPairPart::Right:
        percent = levels.right;
        charging = levels.right_charging;
        break;
    case FastPairPart::Box:
        percent = levels.box;
        charging = levels.box_charging;
        break;
    }
}

}  // namespace wdbm

// The seam the upstream watcher calls. It is the upstream function with the upstream
// behaviour, plus the grouping the plugin needs.
void FastPairOnAdvert(UINT64 addr, const BYTE* data, UINT32 len) {
    wdbm::FastPairLevels levels;
    std::wstring id;
    if (!wdbm::ParseFastPairBroadcast(data, len, levels, id)) return;

    FastPairBattery battery;
    battery.left = levels.left;
    battery.right = levels.right;
    battery.box = levels.box;
    battery.leftChg = levels.left_charging;
    battery.rightChg = levels.right_charging;
    battery.boxChg = levels.box_charging;
    battery.tick = GetTickCount64();

    AcquireSRWLockExclusive(&g_lock);
    g_battery[addr] = battery;
    Group& group = g_groups[id];
    // A part that is not reported keeps the level it had: some devices send one part
    // per advertisement, and the newest advertisement alone would lose the other parts.
    if (levels.left >= 0) {
        group.levels.left = levels.left;
        group.levels.left_charging = levels.left_charging;
    }
    if (levels.right >= 0) {
        group.levels.right = levels.right;
        group.levels.right_charging = levels.right_charging;
    }
    if (levels.box >= 0) {
        group.levels.box = levels.box;
        group.levels.box_charging = levels.box_charging;
    }
    group.address = addr;
    group.tick = battery.tick;
    group.addresses.insert(addr);
    ReleaseSRWLockExclusive(&g_lock);
}

bool FastPairLookup(UINT64 addr, FastPairBattery& out) {
    const ULONGLONG now = GetTickCount64();
    AcquireSRWLockShared(&g_lock);
    const auto it = g_battery.find(addr);
    const bool ok = it != g_battery.end() && now - it->second.tick < kFreshMs;
    if (ok) out = it->second;
    ReleaseSRWLockShared(&g_lock);
    return ok;
}
