#include "WDBatteryItem.h"
#include "WDBatteryPlugin.h"
#include "slot_model.h"

namespace wdbm {

const wchar_t* CWDBatteryItem::GetItemName() const {
    static std::wstring names[kSlotCount];
    std::wstring& name = names[m_index];
    if (name.empty()) {
        name = L"无线设备电量槽位 " + std::to_wstring(m_index + 1);
    }
    return name.c_str();
}

const wchar_t* CWDBatteryItem::GetItemId() const {
    // Fixed id: it does not depend on the bound device, its name or the binding order.
    return SlotId(m_index);
}

const wchar_t* CWDBatteryItem::GetItemLableText() const {
    if (m_plugin == nullptr) return L"";
    m_label_text = SlotLabelText(m_plugin->SlotStateAt(m_index), m_index);
    return m_label_text.c_str();
}

const wchar_t* CWDBatteryItem::GetItemValueText() const {
    // Reads the snapshot the background poller produced: the host calls this often, so it
    // must never poll a device.
    if (m_plugin == nullptr) return L"";
    m_value_text = SlotValueText(m_plugin->SlotStateAt(m_index));
    return m_value_text.c_str();
}

const wchar_t* CWDBatteryItem::GetItemValueSampleText() const {
    return SlotValueSampleText();
}

}  // namespace wdbm
