#include "binding_config.h"

#include <algorithm>

namespace wdbm {
namespace {

std::wstring Trim(const std::wstring& text) {
    size_t begin = 0;
    size_t end = text.size();
    auto space = [](wchar_t c) { return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n'; };
    while (begin < end && space(text[begin])) ++begin;
    while (end > begin && space(text[end - 1])) --end;
    return text.substr(begin, end - begin);
}

// The slot number of a field name: "Slot3" is 3. Returns 0 when the name is not a slot.
int SlotNumber(const std::wstring& name) {
    if (name.size() < 5) return 0;
    if (name.compare(0, 4, L"Slot") != 0) return 0;
    int number = 0;
    for (size_t i = 4; i < name.size(); ++i) {
        if (name[i] < L'0' || name[i] > L'9') return 0;
        number = number * 10 + (name[i] - L'0');
    }
    if (number < 1 || number > kSlotCount) return 0;
    return number;
}

}  // namespace

std::wstring SerializeBindings(const SlotBindings& bindings) {
    std::wstring text;
    text += L"; WDBattery plugin configuration.\n";
    text += L"; The options dialog of the plugin writes this file.\n";
    text += L";\n";
    text += L"; Each Slot field holds the key of the device in that slot.\n";
    text += L"; An empty field means the slot has no device.\n";
    text += L"\n";
    text += L"[Slots]\n";
    for (int i = 0; i < kSlotCount; ++i) {
        text += L"Slot" + std::to_wstring(i + 1) + L"=" + bindings[i].device_key + L"\n";
    }
    return text;
}

bool ParseBindings(const std::wstring& text, SlotBindings& out) {
    out = SlotBindings{};
    bool readable = false;
    bool in_slots = false;
    size_t position = 0;
    while (position <= text.size()) {
        size_t end = text.find(L'\n', position);
        if (end == std::wstring::npos) end = text.size();
        std::wstring line = Trim(text.substr(position, end - position));
        position = end + 1;

        if (line.empty() || line[0] == L';' || line[0] == L'#') {
            if (end == text.size()) break;
            continue;
        }
        if (line[0] == L'[') {
            const size_t close = line.find(L']');
            const std::wstring section =
                close == std::wstring::npos ? line.substr(1) : line.substr(1, close - 1);
            in_slots = (section == L"Slots");
            if (in_slots) readable = true;
            if (end == text.size()) break;
            continue;
        }
        const size_t equals = line.find(L'=');
        if (equals == std::wstring::npos) {
            if (end == text.size()) break;
            continue;  // a broken line: skip it, keep the rest of the file
        }
        const std::wstring name = Trim(line.substr(0, equals));
        const std::wstring value = Trim(line.substr(equals + 1));
        const int number = SlotNumber(name);
        if (number > 0 && in_slots) {
            out[number - 1].device_key = value;
            readable = true;
        }
        // An unknown field is ignored.
        if (end == text.size()) break;
    }
    return readable;
}

}  // namespace wdbm
