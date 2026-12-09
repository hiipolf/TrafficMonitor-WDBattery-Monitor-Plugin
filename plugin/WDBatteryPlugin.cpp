#include "WDBatteryPlugin.h"

#include <windows.h>

#include "config_store.h"
#include "device_provider.h"
#include "fast_pair_dialog.h"

#include <chrono>

namespace wdbm {

namespace {

// How often the devices are read, and how long one read may take before it counts as
// "read nothing" instead of blocking the next poll.
constexpr unsigned kPollIntervalMs = 15000;
constexpr unsigned kPollTimeoutMs = 20000;

// The monotonic clock of the poll worker, so the age of a reading is measured with the
// same clock the snapshot was stamped with.
std::uint64_t NowMs() {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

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

    // The freshness of a reading follows the time since it was taken: a new snapshot moves
    // the last read times of the devices it holds forward, every other device keeps the
    // time it was last read at, so what is shown about it ages.
    if (snapshot.tick != m_last_snapshot_tick) {
        m_last_snapshot_tick = snapshot.tick;
        m_last_read = AdvanceLastReadTimes(m_last_read, snapshot.devices, snapshot.tick,
                                           snapshot.published_at);
    }

    // Without a configuration file the built-in default applies: slot 1 takes the first
    // Bluetooth device that reports a level. The choice is kept once made, so the slot
    // does not jump between devices while the snapshot changes. A configuration file
    // replaces this default.
    if (!m_config_loaded && !m_auto_bound && snapshot.has_reading) {
        const SlotBindings bindings = AutoBindings(snapshot.devices);
        if (!bindings[0].device_key.empty()) {
            m_config.slots = bindings;
            m_auto_bound = true;
        }
    }

    PresentationInput input;
    input.devices = snapshot.devices;
    input.bindings = m_config.slots;
    input.preferences = m_config.preferences;
    input.last_read = m_last_read;
    input.now_tick = NowMs();
    input.now = std::chrono::system_clock::now();
    input.poll_interval_ms = m_interval_ms;
    m_slots = BuildSlotStates(input);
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
        return L"0.4.0";
    case TMI_URL:
        return L"https://github.com/hiipolf/TrafficMonitor-WDBattery-Monitor-Plugin";
    default:
        break;
    }
    return L"";
}

const wchar_t* CWDBatteryPlugin::GetTooltipInfo() {
    // Plugin-level tooltip: one text for the whole plugin, not one per slot. A device the
    // user ignores fills no slot, so it is not in here either.
    static std::wstring tooltip;
    tooltip = SlotTooltipText(m_slots);
    return tooltip.c_str();
}

void CWDBatteryPlugin::OnInitialize(ITrafficMonitor* pApp) {
    m_app = pApp;
    if (!m_worker) {
        PollFunction poll = m_poll_override;
        if (!poll) poll = [this]() { return PollDevices(FastPairBindings()); };
        m_worker = std::make_unique<PollWorker>(poll, m_interval_ms, m_timeout_ms);
        m_worker->Start();
    }
}

void CWDBatteryPlugin::OnExtenedInfo(ExtendedInfoIndex index, const wchar_t* data) {
    if (index == EI_CONFIG_DIR && data != nullptr) {
        m_config_dir = data;
        // The host sends the config directory after OnInitialize, so the configuration is
        // read here.
        LoadConfig();
    }
}

ITMPlugin::OptionReturn CWDBatteryPlugin::ShowOptionsDialog(void* hParent) {
    OptionsDialogResult result;
    if (m_options_dialog) {
        result = m_options_dialog(hParent);
    } else {
        OptionsDialogContext context;
        context.get_devices = [this]() { return DevicesForDialog(); };
        context.request_poll = [this]() {
            if (m_worker) m_worker->RequestPoll();
        };
        context.initial_bindings = EffectiveBindings();
        context.base_bindings = m_config.slots;
        context.initial_preferences = m_config.preferences;
        context.initial_fast_pair = m_config.fast_pair;
        context.open_fast_pair = [this](void* hwnd, const std::vector<FastPairBinding>& current) {
            return ShowFastPairDialogWindow(hwnd, current).bindings;
        };
        result = ShowOptionsDialogWindow(hParent, context);
    }

    if (!result.accepted) return OR_OPTION_UNCHANGED;

    PluginConfig updated;
    updated.slots = result.bindings;
    updated.preferences = result.preferences;
    updated.fast_pair = result.fast_pair;
    if (updated == m_config) return OR_OPTION_UNCHANGED;

    m_config = updated;
    m_config_loaded = true;  // the user's choice replaces the built-in default
    m_auto_bound = true;
    SetFastPairBindings(updated.fast_pair);
    if (!SaveConfig()) {
        MessageBoxW(nullptr, L"设置已更改，但配置文件无法写入，重启宿主后可能丢失。",
                    L"WDBattery 无线设备电量", MB_OK | MB_ICONWARNING);
    }
    // The new devices have to show up in the snapshot without waiting for the next poll.
    if (m_worker) m_worker->RequestPoll();
    return OR_OPTION_CHANGED;
}

const SlotState& CWDBatteryPlugin::SlotStateAt(int index) const {
    static const SlotState kEmpty;
    if (index < 0 || index >= kSlotCount) return kEmpty;
    return m_slots[index];
}

SlotBindings CWDBatteryPlugin::EffectiveBindings() const {
    SlotBindings bindings = m_config.slots;
    for (int i = 0; i < kSlotCount; ++i) {
        if (IsIgnored(m_config.preferences, bindings[i].device_key)) bindings[i].device_key.clear();
    }
    return bindings;
}

std::vector<DeviceReading> CWDBatteryPlugin::DevicesForDialog() const {
    if (!m_worker) return {};
    return m_worker->Latest().devices;
}

void CWDBatteryPlugin::SetPollFunctionForTesting(PollFunction poll) {
    m_poll_override = std::move(poll);
}

void CWDBatteryPlugin::SetPollTimingForTesting(unsigned interval_ms, unsigned timeout_ms) {
    m_interval_ms = interval_ms;
    m_timeout_ms = timeout_ms;
}

void CWDBatteryPlugin::SetOptionsDialogForTesting(std::function<OptionsDialogResult(void*)> dialog) {
    m_options_dialog = std::move(dialog);
}

bool CWDBatteryPlugin::ReloadConfig() {
    LoadConfig();
    return m_config_loaded;
}

std::wstring CWDBatteryPlugin::ConfigPath() const {
    if (!m_config_path.empty()) return m_config_path;
    const std::wstring dir = m_config_dir.empty() ? PluginModuleDirectory() : m_config_dir;
    return ConfigFilePath(dir);
}

void CWDBatteryPlugin::LoadConfig() {
    const std::wstring path = ConfigPath();
    if (path.empty()) return;
    PluginConfig config;
    bool existed = false;
    // No file, or a file that holds nothing recognizable: the built-in default stays.
    if (!LoadConfigFile(path, config, existed)) return;
    m_config_path = path;
    m_config = config;
    m_config_loaded = true;
    m_auto_bound = true;
    SetFastPairBindings(config.fast_pair);
}

std::vector<FastPairBinding> CWDBatteryPlugin::FastPairBindings() const {
    std::lock_guard<std::mutex> lock(m_fast_pair_mutex);
    return m_fast_pair;
}

void CWDBatteryPlugin::SetFastPairBindings(std::vector<FastPairBinding> bindings) {
    std::lock_guard<std::mutex> lock(m_fast_pair_mutex);
    m_fast_pair = std::move(bindings);
}

bool CWDBatteryPlugin::SaveConfig() {
    const std::wstring path = ConfigPath();
    if (path.empty()) return false;
    m_config_path = path;
    return SaveConfigFile(path, m_config);
}

}  // namespace wdbm

// The host looks this export up by name.
extern "C" __declspec(dllexport) ITMPlugin* TMPluginGetInstance() {
    return &wdbm::CWDBatteryPlugin::Instance();
}
