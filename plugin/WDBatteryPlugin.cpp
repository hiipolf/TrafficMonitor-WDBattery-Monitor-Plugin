#include "WDBatteryPlugin.h"

#include "device_provider.h"

namespace wdbm {

namespace {

// How often the devices are read, and how long one read may take before it counts as
// "read nothing" instead of blocking the next poll.
constexpr unsigned kPollIntervalMs = 15000;
constexpr unsigned kPollTimeoutMs = 20000;

}  // namespace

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
    // Called on the host's UI thread, about once a second: it only reads the snapshot the
    // background poller produced. No device I/O happens here.
    const Snapshot snapshot = m_worker ? m_worker->Latest() : Snapshot{};

    // Until the options dialog exists (ticket #5), slot 1 takes the first Bluetooth device
    // that reports a level. The choice is kept once made, so the slot does not jump between
    // devices while the snapshot changes.
    if (!m_auto_bound && snapshot.has_reading) {
        const std::array<SlotBinding, kSlotCount> bindings = AutoBindings(snapshot.devices);
        if (!bindings[0].device_key.empty()) {
            m_bindings = bindings;
            m_auto_bound = true;
        }
    }

    m_slots = BuildSlotStates(snapshot.devices, m_bindings);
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
        return L"0.2.0";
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
    tooltip.clear();
    for (int i = 0; i < kSlotCount; ++i) {
        const SlotState& state = m_slots[i];
        if (!state.bound) continue;
        if (!tooltip.empty()) tooltip += L"\n";
        tooltip += SlotLabelText(state, i);
        tooltip += L"  ";
        tooltip += SlotValueText(state);
        tooltip += L"  ";
        tooltip += CategoryText(state.category);
        tooltip += L"  ";
        tooltip += SourceText(state.source);
    }
    return tooltip.c_str();
}

void CWDBatteryPlugin::OnInitialize(ITrafficMonitor* pApp) {
    m_app = pApp;
    if (!m_worker) {
        PollFunction poll = m_poll_override ? m_poll_override : PollDevices;
        m_worker = std::make_unique<PollWorker>(poll, m_interval_ms, m_timeout_ms);
        m_worker->Start();
    }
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

void CWDBatteryPlugin::SetPollFunctionForTesting(PollFunction poll) {
    m_poll_override = std::move(poll);
}

void CWDBatteryPlugin::SetPollTimingForTesting(unsigned interval_ms, unsigned timeout_ms) {
    m_interval_ms = interval_ms;
    m_timeout_ms = timeout_ms;
}

}  // namespace wdbm

// The host looks this export up by name.
extern "C" __declspec(dllexport) ITMPlugin* TMPluginGetInstance() {
    return &wdbm::CWDBatteryPlugin::Instance();
}
