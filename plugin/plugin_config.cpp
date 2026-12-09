#include "plugin_config.h"

#include <algorithm>
#include <vector>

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
    if (name.size() < 4) return 0;
    if (name.compare(0, 4, L"Slot") != 0) return 0;
    int number = 0;
    for (size_t i = 4; i < name.size(); ++i) {
        if (name[i] < L'0' || name[i] > L'9') return 0;
        number = number * 10 + (name[i] - L'0');
    }
    if (number < 1 || number > kSlotCount) return 0;
    return number;
}

// A field of the alias section: "Alias", "Alias1", "Alias2" ...
bool IsAliasField(const std::wstring& name) {
    return name.size() >= 5 && name.compare(0, 5, L"Alias") == 0;
}

// A field of the ignore section: "Ignore", "Ignore1", "Ignore2" ...
bool IsIgnoreField(const std::wstring& name) {
    return name.size() >= 6 && name.compare(0, 6, L"Ignore") == 0;
}

// A field of the Fast Pair section: "Source", "Source1", "Source2" ...
bool IsSourceField(const std::wstring& name) {
    return name.size() >= 6 && name.compare(0, 6, L"Source") == 0;
}

// The id of a Fast Pair group: the account key filter of the broadcast, in hex. An empty
// filter is written as "none".
bool ValidSourceId(const std::wstring& id) {
    if (id.empty() || id.size() > 8) return false;
    if (id == L"none") return true;
    for (wchar_t c : id) {
        if (!((c >= L'0' && c <= L'9') || (c >= L'A' && c <= L'F') || (c >= L'a' && c <= L'f'))) {
            return false;
        }
    }
    return true;
}

// The value of a field is written with a backslash in front of the characters that would
// otherwise be read as a separator.
std::wstring Escape(const std::wstring& text) {
    std::wstring out;
    for (wchar_t c : text) {
        if (c == L'\\' || c == L'=') out += L'\\';
        out += c;
    }
    return out;
}

std::wstring Unescape(const std::wstring& text) {
    std::wstring out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == L'\\' && i + 1 < text.size()) {
            ++i;
            out += text[i];
            continue;
        }
        out += text[i];
    }
    return out;
}

// Splits a value at the first '=' that is not escaped. Returns false when there is none.
bool SplitAtEquals(const std::wstring& value, std::wstring& left, std::wstring& right) {
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == L'\\') {
            ++i;  // the next character is escaped
            continue;
        }
        if (value[i] == L'=') {
            left = value.substr(0, i);
            right = value.substr(i + 1);
            return true;
        }
    }
    return false;
}

bool ValidDeviceKey(const std::wstring& key) {
    if (key.empty() || key.size() > aliases::kMaxDeviceKeyLength) return false;
    for (wchar_t c : key) {
        if (c < 32 || c == 127) return false;
    }
    return true;
}

// The ignore list is kept sorted and without duplicates, so two configurations with the
// same devices in a different order are the same configuration.
void Normalize(std::vector<std::wstring>& ignored) {
    std::sort(ignored.begin(), ignored.end());
    ignored.erase(std::unique(ignored.begin(), ignored.end()), ignored.end());
}

}  // namespace

std::wstring SerializeConfig(const PluginConfig& config) {
    std::wstring text;
    text += L"; WDBattery plugin configuration.\n";
    text += L"; The options dialog of the plugin writes this file.\n";
    text += L";\n";
    text += L"; [Slots] holds the key of the device in each slot. An empty field means the\n";
    text += L"; slot has no device.\n";
    text += L";\n";
    text += L"; [Aliases] holds the name the user gave a device: the device key, then '=' ,\n";
    text += L"; then the name.\n";
    text += L";\n";
    text += L"; [Ignored] holds the keys of the devices the user does not want to see.\n";
    text += L";\n";
    text += L"[Slots]\n";
    for (int i = 0; i < kSlotCount; ++i) {
        text += L"Slot" + std::to_wstring(i + 1) + L"=" + config.slots[i].device_key + L"\n";
    }

    text += L"\n[Aliases]\n";
    int number = 0;
    for (const auto& entry : config.preferences.aliases) {
        ++number;
        text += L"Alias" + std::to_wstring(number) + L"=" + Escape(entry.first) + L"=" +
                Escape(entry.second) + L"\n";
    }

    text += L"\n[Ignored]\n";
    number = 0;
    for (const std::wstring& key : config.preferences.ignored) {
        ++number;
        text += L"Ignore" + std::to_wstring(number) + L"=" + key + L"\n";
    }

    text += L"\n[FastPair]\n";
    number = 0;
    for (const FastPairBinding& binding : config.fast_pair) {
        ++number;
        text += L"Source" + std::to_wstring(number) + L"=" + Escape(binding.id) + L"=" +
                Escape(binding.name) + L"\n";
    }
    return text;
}

bool ParseConfig(const std::wstring& text, PluginConfig& out) {
    out = PluginConfig{};
    bool readable = false;
    enum class Section { None, Slots, Aliases, Ignored, FastPair };
    Section section = Section::None;

    size_t position = 0;
    while (position <= text.size()) {
        size_t end = text.find(L'\n', position);
        if (end == std::wstring::npos) end = text.size();
        std::wstring line = Trim(text.substr(position, end - position));
        const bool last = (end == text.size());
        position = end + 1;

        if (line.empty() || line[0] == L';' || line[0] == L'#') {
            if (last) break;
            continue;
        }
        if (line[0] == L'[') {
            const size_t close = line.find(L']');
            const std::wstring name =
                close == std::wstring::npos ? line.substr(1) : line.substr(1, close - 1);
            if (name == L"Slots") {
                section = Section::Slots;
                readable = true;
            } else if (name == L"Aliases") {
                section = Section::Aliases;
                readable = true;
            } else if (name == L"Ignored") {
                section = Section::Ignored;
                readable = true;
            } else if (name == L"FastPair") {
                section = Section::FastPair;
                readable = true;
            } else {
                section = Section::None;  // an unknown section is ignored
            }
            if (last) break;
            continue;
        }

        const size_t equals = line.find(L'=');
        if (equals == std::wstring::npos) {
            if (last) break;
            continue;  // a broken line: skip it, keep the rest of the file
        }
        const std::wstring name = Trim(line.substr(0, equals));
        const std::wstring value = Trim(line.substr(equals + 1));

        if (section == Section::Slots) {
            const int slot = SlotNumber(name);
            if (slot > 0) out.slots[slot - 1].device_key = value;
        } else if (section == Section::Aliases && IsAliasField(name)) {
            std::wstring raw_key;
            std::wstring raw_name;
            if (SplitAtEquals(value, raw_key, raw_name)) {
                const std::wstring device_key = Trim(Unescape(raw_key));
                const std::wstring alias = Trim(Unescape(raw_name));
                if (ValidDeviceKey(device_key) && aliases::ValidName(alias)) {
                    out.preferences.aliases[device_key] = alias;
                }
            }
        } else if (section == Section::Ignored && IsIgnoreField(name)) {
            const std::wstring device_key = Unescape(value);
            if (ValidDeviceKey(device_key)) out.preferences.ignored.push_back(device_key);
        } else if (section == Section::FastPair && IsSourceField(name)) {
            std::wstring raw_id;
            std::wstring raw_name;
            if (SplitAtEquals(value, raw_id, raw_name)) {
                const std::wstring id = Trim(Unescape(raw_id));
                const std::wstring device_name = Trim(Unescape(raw_name));
                if (ValidSourceId(id) && aliases::ValidName(device_name)) {
                    out.fast_pair.push_back(FastPairBinding{ id, device_name });
                }
            }
        }
        // An unknown field is ignored.
        if (last) break;
    }
    Normalize(out.preferences.ignored);
    // The Fast Pair groups are kept in the order of their id, so two configurations with
    // the same groups in a different order are the same configuration.
    std::sort(out.fast_pair.begin(), out.fast_pair.end(),
              [](const FastPairBinding& a, const FastPairBinding& b) { return a.id < b.id; });
    std::vector<FastPairBinding> groups;
    for (const FastPairBinding& binding : out.fast_pair) {
        if (!groups.empty() && groups.back().id == binding.id) continue;
        groups.push_back(binding);
    }
    out.fast_pair = groups;
    return readable;
}

}  // namespace wdbm
