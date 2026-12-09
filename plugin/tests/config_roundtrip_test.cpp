// The configuration test.
//
// The slot bindings, the names the user gave the devices, the devices they ignore, the
// configuration text and the configuration file. Only what is outside is asserted: what
// a configuration round trip gives back, what a damaged file does, and what happens when
// the file is not there.

#include "../config_store.h"
#include "../plugin_config.h"
#include "../slot_model.h"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using namespace wdbm;

namespace {

// The test works in a directory next to the executable: it writes there anyway, and the
// system temporary directory is not writable in every environment the tests run in.
std::filesystem::path TestDirectory(const wchar_t* name) {
    return std::filesystem::current_path() / name;
}

}  // namespace

int main() {
    // 1. Round trip: what was written comes back the same.
    PluginConfig config;
    config.slots[0].device_key = L"bt:{57603A7F-AFD8-5153-981D-EB04A6B96838}";
    config.slots[3].device_key = L"hid:046D:B33A";
    config.preferences.aliases[L"bt:{57603A7F-AFD8-5153-981D-EB04A6B96838}"] = L"办公耳机";
    config.preferences.aliases[L"hid:046D:B33A"] = L"Mała mysz";
    // The ignore list is kept sorted, so the entries are written in that order.
    config.preferences.ignored.push_back(L"bt:{00000000-0000-0000-0000-000000000000}");
    config.preferences.ignored.push_back(L"hid:046D:B33A");

    const std::wstring text = SerializeConfig(config);
    PluginConfig parsed;
    assert(ParseConfig(text, parsed));
    assert(parsed == config);
    assert(parsed.slots == config.slots);
    assert(parsed.preferences.aliases == config.preferences.aliases);
    assert(parsed.preferences.ignored == config.preferences.ignored);

    // The ignore list is sorted and without duplicates, so the order the user made the
    // entries in does not matter.
    PluginConfig unsorted = config;
    std::swap(unsorted.preferences.ignored[0], unsorted.preferences.ignored[1]);
    PluginConfig fromUnsorted;
    assert(ParseConfig(SerializeConfig(unsorted), fromUnsorted));
    assert(fromUnsorted.preferences.ignored == config.preferences.ignored);

    // 2. A broken line is skipped, an unknown field is ignored.
    const std::wstring damaged =
        L"[Slots]\n"
        L"Slot1=bt:abc\n"
        L"this line has no equals sign\n"
        L"Slot99=nine\n"
        L"Unknown=whatever\n"
        L"Slot2=\n";
    PluginConfig fromDamaged;
    assert(ParseConfig(damaged, fromDamaged));
    assert(fromDamaged.slots[0].device_key == L"bt:abc");
    assert(fromDamaged.slots[1].device_key.empty());
    assert(fromDamaged.slots[2].device_key.empty());

    // An alias without a name is not an alias.
    const std::wstring badAlias =
        L"[Aliases]\n"
        L"Alias1=bt:abc\n"
        L"Alias2=bt:def=\n";
    PluginConfig fromBadAlias;
    assert(ParseConfig(badAlias, fromBadAlias));
    assert(fromBadAlias.preferences.aliases.empty());

    // 3. Text without a configuration is not a configuration: the caller keeps the default.
    PluginConfig empty;
    assert(!ParseConfig(L"nothing to see here\n", empty));
    assert(empty == PluginConfig{});
    assert(!ParseConfig(L"[Other]\nSlot1=x\n", empty));

    // 4. A device fills one slot only: the slot it was in gives it up.
    SlotBindings exclusive{};
    AssignDeviceExclusive(exclusive, 0, L"dev");
    AssignDeviceExclusive(exclusive, 4, L"dev");
    assert(exclusive[0].device_key.empty());
    assert(exclusive[4].device_key == L"dev");

    // 5. Only the slots the user touched are taken over.
    SlotBindings current{};
    current[0].device_key = L"dev";
    std::array<std::wstring, kSlotCount> wanted{};
    std::array<bool, kSlotCount> touched{};
    wanted[2] = L"dev";
    touched[2] = true;
    const SlotBindings applied = ApplySlotChoices(current, wanted, touched);
    assert(applied[0].device_key.empty());
    assert(applied[2].device_key == L"dev");
    assert(applied[3].device_key.empty());

    // 6. The file: written, read back, missing, damaged.
    const std::filesystem::path dir = TestDirectory(L"WDBatteryPluginConfigTest");
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    assert(!ec);

    const std::wstring path = ConfigFilePath(dir.wstring());
    assert(SaveConfigFile(path, config));
    PluginConfig fromFile;
    bool existed = false;
    assert(LoadConfigFile(path, fromFile, existed));
    assert(existed);
    assert(fromFile == config);

    // A missing file is not an error.
    PluginConfig missing;
    bool existed_missing = true;
    assert(!LoadConfigFile(ConfigFilePath((dir / L"nothing").wstring()), missing, existed_missing));
    assert(!existed_missing);

    // A damaged file is read as far as it can be read.
    {
        std::ofstream file(dir / L"damaged.ini", std::ios::binary);
        file << "[Slots]\nSlot1=bt:ok\nthis line is broken\n";
    }
    PluginConfig fromDamagedFile;
    bool existed_damaged = false;
    assert(LoadConfigFile((dir / L"damaged.ini").wstring(), fromDamagedFile, existed_damaged));
    assert(existed_damaged);
    assert(fromDamagedFile.slots[0].device_key == L"bt:ok");

    // A file that holds nothing recognizable leaves the default alone.
    {
        std::ofstream file(dir / L"nothing.ini", std::ios::binary);
        file << "just a note\n";
    }
    PluginConfig fromNothing;
    bool existed_nothing = false;
    assert(!LoadConfigFile((dir / L"nothing.ini").wstring(), fromNothing, existed_nothing));
    assert(existed_nothing);

    std::filesystem::remove_all(dir, ec);
    std::puts("config_roundtrip_test: ok");
    return 0;
}
