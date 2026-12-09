// One slot of the plugin: the host's display item for a single slot.
#pragma once

#include "PluginInterface.h"

#include <string>

namespace wdbm {

class CWDBatteryPlugin;

class CWDBatteryItem final : public IPluginItem {
public:
    CWDBatteryPlugin* m_plugin = nullptr;
    int m_index = 0;

    const wchar_t* GetItemName() const override;
    const wchar_t* GetItemId() const override;
    const wchar_t* GetItemLableText() const override;
    const wchar_t* GetItemValueText() const override;
    const wchar_t* GetItemValueSampleText() const override;

private:
    // The host keeps the returned pointer, so the text has to live in the item.
    mutable std::wstring m_label_text;
    mutable std::wstring m_value_text;
};

}  // namespace wdbm
