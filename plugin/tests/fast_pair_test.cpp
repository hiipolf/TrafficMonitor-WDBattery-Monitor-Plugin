// The Fast Pair layer: the parse of an advertisement, the keys of the parts and the
// round trip of the configuration that keeps the names the user gave the groups.
#include "fast_pair.h"
#include "plugin_config.h"

#include <cstdio>
#include <string>

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(bool condition, const char* message) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::printf("FAIL: %s\n", message);
    }
}

// The advertisement of the Bose Open Earbuds Ultra, as it was seen on the development
// machine: version byte, account key filter 00 00 00, salt, then the levels of the
// three parts. The left earbud does not report a level (0x7F), the right one is at 89% and
// charging, the case at 46%.
const unsigned char kBose[] = { 0x00, 0x30, 0x00, 0x00, 0x00, 0x21, 0xC7, 0xF8, 0x34, 0x7F, 0xD9, 0x2E };

// The same device a moment later: the right earbud is at 95% and charging.
const unsigned char kBoseLater[] = { 0x00, 0x30, 0x00, 0x00, 0x00, 0x21, 0x1B, 0xA6, 0x34, 0x7F, 0xDF, 0x2E };

// An advertisement of a device that reports all three parts and sends an account key
// filter of its own: version byte, filter (type 0, three bytes), then the levels of the
// three parts (type 4, three bytes).
const unsigned char kThreeParts[] = { 0x00, 0x30, 0xAA, 0xBB, 0xCC, 0x34, 0x5A, 0x4B, 0x2D };

}  // namespace

int wmain() {
    // The parse of the advertisement of the Bose.
    wdbm::FastPairLevels levels;
    std::wstring id;
    Check(wdbm::ParseFastPairBroadcast(kBose, sizeof(kBose), levels, id), "the Bose advertisement parses");
    Check(id == L"000000", "the account key filter of the Bose is the id of the group");
    Check(levels.left == -1, "the left earbud does not report a level");
    Check(levels.right == 89, "the right earbud is at 89%");
    Check(levels.right_charging, "the right earbud is charging");
    Check(levels.box == 46, "the charging case is at 46%");
    Check(!levels.box_charging, "the charging case is not charging");

    // The same device a moment later.
    wdbm::FastPairLevels later;
    std::wstring later_id;
    Check(wdbm::ParseFastPairBroadcast(kBoseLater, sizeof(kBoseLater), later, later_id), "the second advertisement parses");
    Check(later_id == id, "both advertisements belong to the same group");
    Check(later.right == 95, "the right earbud is at 95%");

    // A device that reports all three parts and has an account key filter of its own.
    wdbm::FastPairLevels three;
    std::wstring three_id;
    Check(wdbm::ParseFastPairBroadcast(kThreeParts, sizeof(kThreeParts), three, three_id), "the three part advertisement parses");
    Check(three_id == L"AABBCC", "the account key filter of the device is the id of the group");
    Check(three.left == 90, "the left earbud is at 90%");
    Check(three.right == 75, "the right earbud is at 75%");
    Check(three.box == 45, "the charging case is at 45%");
    Check(!three.left_charging && !three.right_charging && !three.box_charging, "nothing is charging");

    // An advertisement that carries no battery field is not one of ours.
    wdbm::FastPairLevels none;
    std::wstring none_id;
    const unsigned char kNoBattery[] = { 0x00, 0x30, 0x00, 0x00, 0x00 };
    Check(!wdbm::ParseFastPairBroadcast(kNoBattery, sizeof(kNoBattery), none, none_id),
          "an advertisement without a battery field is ignored");
    const unsigned char kWrongVersion[] = { 0x01, 0x30, 0x00, 0x00, 0x00, 0x34, 0x5A, 0x4B, 0x2D };
    Check(!wdbm::ParseFastPairBroadcast(kWrongVersion, sizeof(kWrongVersion), none, none_id),
          "an advertisement with another version byte is ignored");
    const unsigned char kModelIdOnly[] = { 0x30, 0x00, 0x00 };
    Check(!wdbm::ParseFastPairBroadcast(kModelIdOnly, sizeof(kModelIdOnly), none, none_id),
          "the advertisement of the discoverable mode is ignored");
    const unsigned char kAllUnknown[] = { 0x00, 0x30, 0x00, 0x00, 0x00, 0x34, 0x7F, 0x7F, 0x7F };
    Check(!wdbm::ParseFastPairBroadcast(kAllUnknown, sizeof(kAllUnknown), none, none_id),
          "an advertisement without any level is ignored");

    // The key of every part: it does not change while the device changes its address.
    const std::wstring left_key = wdbm::FastPairPartKey(L"000000", wdbm::FastPairPart::Left);
    const std::wstring right_key = wdbm::FastPairPartKey(L"000000", wdbm::FastPairPart::Right);
    const std::wstring box_key = wdbm::FastPairPartKey(L"000000", wdbm::FastPairPart::Box);
    Check(left_key == L"fp:000000:left", "the key of the left earbud");
    Check(right_key == L"fp:000000:right", "the key of the right earbud");
    Check(box_key == L"fp:000000:box", "the key of the charging case");
    Check(left_key != right_key && right_key != box_key, "every part has a key of its own");
    Check(std::wstring(wdbm::FastPairPartName(wdbm::FastPairPart::Left)) != L"", "the left earbud has a name");
    Check(std::wstring(wdbm::FastPairPartName(wdbm::FastPairPart::Right)) != L"", "the right earbud has a name");
    Check(std::wstring(wdbm::FastPairPartName(wdbm::FastPairPart::Box)) != L"", "the charging case has a name");

    // The level of a part.
    int percent = -1;
    bool charging = false;
    wdbm::FastPairPartLevel(levels, wdbm::FastPairPart::Right, percent, charging);
    Check(percent == 89 && charging, "the level of the right earbud");

    // The configuration keeps the names the user gave the groups.
    wdbm::PluginConfig config;
    config.fast_pair.push_back(wdbm::FastPairBinding{ L"000000", L"Bose Open Earbuds Ultra" });
    config.fast_pair.push_back(wdbm::FastPairBinding{ L"AABBCC", L"Other earbuds" });
    const std::wstring text = wdbm::SerializeConfig(config);
    Check(text.find(L"[FastPair]") != std::wstring::npos, "the configuration has a Fast Pair section");
    Check(text.find(L"Source1=000000=Bose Open Earbuds Ultra") != std::wstring::npos,
          "the configuration holds the name of the group");
    wdbm::PluginConfig parsed;
    Check(wdbm::ParseConfig(text, parsed), "the configuration text is readable");
    Check(parsed.fast_pair.size() == 2, "both groups survive the round trip");
    Check(parsed.fast_pair[0].id == L"000000" && parsed.fast_pair[0].name == L"Bose Open Earbuds Ultra",
          "the first group survives the round trip");
    Check(parsed == config, "the whole configuration survives the round trip");

    // A group with a broken id is ignored, the rest of the file is still read.
    const std::wstring damaged =
        L"[FastPair]\nSource1=not-hex=Name\nSource2=000000=Bose\n[Slots]\nSlot1=bt:{ABC}\n";
    wdbm::PluginConfig repaired;
    Check(wdbm::ParseConfig(damaged, repaired), "a damaged file is still readable");
    Check(repaired.fast_pair.size() == 1, "the broken group is ignored");
    Check(repaired.fast_pair[0].id == L"000000", "the readable group is kept");
    Check(repaired.slots[0].device_key == L"bt:{ABC}", "the rest of the file is still read");

    // The grouping: the same device broadcasts from different addresses, and the
    // group is the same nevertheless. The plugin seam is fed directly here, the way the
    // upstream watcher feeds it.
    ::FastPairOnAdvert(0x112233445566ull, kBose, sizeof(kBose));
    ::FastPairOnAdvert(0xAABBCCDDEEFFull, kBoseLater, sizeof(kBoseLater));
    ::FastPairOnAdvert(0x000011223344ull, kThreeParts, sizeof(kThreeParts));
    const std::vector<wdbm::FastPairSource> sources = wdbm::FastPairSources();
    Check(sources.size() == 2, "the advertisements of the same device end up in one group");
    bool found_bose = false;
    int bose_addresses = 0;
    for (const wdbm::FastPairSource& source : sources) {
        if (source.id != L"000000") continue;
        found_bose = true;
        bose_addresses = source.addresses;
        Check(source.levels.right == 95, "the group holds the levels of the newest advertisement");
        Check(source.levels.box == 46, "the group holds the level of the charging case");
    }
    Check(found_bose, "the group of the Bose exists");
    Check(bose_addresses == 2, "the group counts the two addresses the device used");

    // A part that is not reported keeps the level it had: some devices send one part
    // per advertisement.
    const unsigned char kLeftOnly[] = { 0x00, 0x30, 0xAA, 0xBB, 0xCC, 0x14, 0x64 };
    ::FastPairOnAdvert(0x000011223344ull, kLeftOnly, sizeof(kLeftOnly));
    for (const wdbm::FastPairSource& source : wdbm::FastPairSources()) {
        if (source.id != L"AABBCC") continue;
        Check(source.levels.left == 100, "the reported part takes its new level");
        Check(source.levels.right == 75, "a part that is not reported keeps its level");
        Check(source.levels.box == 45, "the third part keeps its level as well");
    }

    // The readings of a named group: three, one per part, with keys that do not change
    // with the address.
    std::vector<wdbm::FastPairBinding> bindings;
    bindings.push_back(wdbm::FastPairBinding{ L"000000", L"Bose Open Earbuds Ultra" });
    const std::vector<wdbm::FastPairPartReading> parts = wdbm::FastPairPartReadings(bindings, sources);
    Check(parts.size() == 3, "a named group gives three readings");
    Check(parts[0].key == L"fp:000000:left", "the first reading is the left earbud");
    Check(parts[1].key == L"fp:000000:right", "the second reading is the right earbud");
    Check(parts[2].key == L"fp:000000:box", "the third reading is the charging case");
    Check(parts[0].percent == -1, "the left earbud reports no level");
    Check(parts[1].percent == 95 && parts[1].charging, "the right earbud is at 95% and charging");
    Check(parts[2].percent == 46, "the charging case is at 46%");
    Check(parts[0].connected, "the parts of a group that was heard are connected");
    Check(parts[0].name == L"Bose Open Earbuds Ultra \u5de6\u8033", "the reading carries the name of the device");

    // A group that was not heard recently gives its readings with an unknown level.
    std::vector<wdbm::FastPairBinding> silent;
    silent.push_back(wdbm::FastPairBinding{ L"FFFFFF", L"Silent earbuds" });
    const std::vector<wdbm::FastPairPartReading> silent_parts = wdbm::FastPairPartReadings(silent, sources);
    Check(silent_parts.size() == 3, "a group that was not heard still gives three readings");
    Check(silent_parts[0].percent == -1, "a group that was not heard has an unknown level");
    Check(!silent_parts[0].connected, "a group that was not heard is not connected");

    // A name with an equals sign in it survives the round trip.
    wdbm::PluginConfig tricky;
    tricky.fast_pair.push_back(wdbm::FastPairBinding{ L"000000", L"a=b" });
    wdbm::PluginConfig tricky_parsed;
    Check(wdbm::ParseConfig(wdbm::SerializeConfig(tricky), tricky_parsed), "the tricky configuration is readable");
    Check(tricky_parsed.fast_pair.size() == 1 && tricky_parsed.fast_pair[0].name == L"a=b",
          "a name with an equals sign survives the round trip");

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
