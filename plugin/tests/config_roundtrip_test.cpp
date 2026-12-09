// The configuration test.
//
// The slot bindings, the configuration text and the configuration file. Only what is
// outside is asserted: what a binding round trip gives back, what a damaged file does, and
// what happens when the file is not there.

#include "../binding_config.h"
#include "../config_store.h"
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
    SlotBindings bindings{};
    bindings[0].device_key = L"bt:{57603A7F-AFD8-5153-981D-EB04A6B96838}";
    bindings[3].device_key = L"hid:046D:B33A";
    const std::wstring text = SerializeBindings(bindings);
    SlotBindings parsed{};
    assert(ParseBindings(text, parsed));
    assert(parsed == bindings);

    // 2. A broken line is skipped, an unknown field is ignored.
    const std::wstring damaged =
        L"[Slots]\n"
        L"Slot1=bt:abc\n"
        L"this line has no equals sign\n"
        L"Slot99=nine\n"
        L"Unknown=whatever\n"
        L"Slot2=\n";
    SlotBindings fromDamaged{};
    assert(ParseBindings(damaged, fromDamaged));
    assert(fromDamaged[0].device_key == L"bt:abc");
    assert(fromDamaged[1].device_key.empty());
    assert(fromDamaged[2].device_key.empty());

    // 3. Text without a configuration is not a configuration: the caller keeps the default.
    SlotBindings empty{};
    assert(!ParseBindings(L"nothing to see here\n", empty));
    assert(empty == SlotBindings{});
    assert(!ParseBindings(L"[Other]\nSlot1=x\n", empty));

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
    assert(SaveBindings(path, bindings));
    SlotBindings fromFile{};
    bool existed = false;
    assert(LoadBindings(path, fromFile, existed));
    assert(existed);
    assert(fromFile == bindings);

    // A missing file is not an error.
    SlotBindings missing{};
    bool existed_missing = true;
    assert(!LoadBindings(ConfigFilePath((dir / L"nothing").wstring()), missing, existed_missing));
    assert(!existed_missing);

    // A damaged file is read as far as it can be read.
    {
        std::ofstream file(dir / L"damaged.ini", std::ios::binary);
        file << "[Slots]\nSlot1=bt:ok\nthis line is broken\n";
    }
    SlotBindings fromDamagedFile{};
    bool existed_damaged = false;
    assert(LoadBindings((dir / L"damaged.ini").wstring(), fromDamagedFile, existed_damaged));
    assert(existed_damaged);
    assert(fromDamagedFile[0].device_key == L"bt:ok");

    std::filesystem::remove_all(dir, ec);
    std::puts("config_roundtrip_test: ok");
    return 0;
}
