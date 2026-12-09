#include "WDBatteryPlugin.h"

namespace wdbm {

CWDBatteryPlugin& CWDBatteryPlugin::Instance() {
    static CWDBatteryPlugin instance;
    return instance;
}

CWDBatteryPlugin::CWDBatteryPlugin() {
    for (int i = 0; i < kSlotCount; ++i) {
        m_items[i].m_plugin = this;
        m_items[i].m_index = i;
    }
}

IPluginItem* CWDBatteryPlugin::GetItem(int index) {
    if (index < 0 || index >= kSlotCount) return nullptr;
    return &m_items[index];
}

void CWDBatteryPlugin::DataRequired() {
    // Called on the host's UI thread, about once a second: it must not touch a device.
    // The background poll fills the slot states; nothing to do until slots are bound.
}

const wchar_t* CWDBatteryPlugin::GetInfo(PluginInfoIndex index) {
    switch (index) {
    case TMI_NAME:
        return L"WDBattery 无线设备电量";
    case TMI_DESCRIPTION:
        return L"在 TrafficMonitor 中显示无线外设（2.4G 接收器 / 蓝牙）的电量，共 8 个可自定义的槽位。";
    case TMI_AUTHOR:
        return L"hiipolf";
    case TMI_COPYRIGHT:
        return L"Copyright (C) 2026 hiipolf。基于 GPL-3.0 项目 Wireless-Device-Battery-Monitor (krisgfx9) 移植。";
    case TMI_VERSION:
        return L"0.1.0";
    case TMI_URL:
        return L"https://github.com/hiipolf/TrafficMonitor-WDBattery-Monitor-Plugin";
    default:
        break;
    }
    return L"";
}

const wchar_t* CWDBatteryPlugin::GetTooltipInfo() {
    // Plugin-level tooltip: one text for the whole plugin, not one per slot.
    static std::wstring tooltip;
    tooltip = L"无线设备电量：";
    for (int i = 0; i < kSlotCount; ++i) {
        if (i > 0) tooltip += L"\u3001";
        tooltip += SlotLabelText(m_slots[i], i) + L" " + SlotValueText(m_slots[i]);
    }
    return tooltip.c_str();
}

void CWDBatteryPlugin::OnInitialize(ITrafficMonitor* pApp) {
    m_app = pApp;
}

void CWDBatteryPlugin::OnExtenedInfo(ExtendedInfoIndex index, const wchar_t* data) {
    if (index == EI_CONFIG_DIR && data != nullptr) {
        m_config_dir = data;
    }
}

ITMPlugin::OptionReturn CWDBatteryPlugin::ShowOptionsDialog(void* hParent) {
    // The options dialog (slot bindings, aliases, ignore list) arrives with the slot
    // binding ticket; until then the plugin has nothing to configure.
    return OR_OPTION_NOT_PROVIDED;
}

const SlotState& CWDBatteryPlugin::SlotStateAt(int index) const {
    static const SlotState kEmpty;
    if (index < 0 || index >= kSlotCount) return kEmpty;
    return m_slots[index];
}

void CWDBatteryPlugin::SetSlotState(int index, const SlotState& state) {
    if (index < 0 || index >= kSlotCount) return;
    m_slots[index] = state;
}

}  // namespace wdbm

// The host looks this export up by name.
extern "C" __declspec(dllexport) ITMPlugin* TMPluginGetInstance() {
    return &wdbm::CWDBatteryPlugin::Instance();
}
