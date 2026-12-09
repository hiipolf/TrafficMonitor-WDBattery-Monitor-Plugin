// The plugin shell: the object the host talks to.
//
// The host freezes the set of display items when it loads the plugin, so this shell always
// exposes exactly eight items (ADR 0002). Everything the host reads comes from the latest
// snapshot; the device layer is only reached from the background poller (ADR 0001).
#pragma once

#include "PluginInterface.h"
#include "WDBatteryItem.h"
#include "fast_pair.h"
#include "options_dialog.h"
#include "plugin_config.h"
#include "poll_worker.h"
#include "slot_model.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace wdbm {

class CWDBatteryPlugin final : public ITMPlugin {
public:
    static CWDBatteryPlugin& Instance();

    // ITMPlugin
    IPluginItem* GetItem(int index) override;
    void DataRequired() override;
    const wchar_t* GetInfo(PluginInfoIndex index) override;
    const wchar_t* GetTooltipInfo() override;
    void OnInitialize(ITrafficMonitor* pApp) override;
    void OnExtenedInfo(ExtendedInfoIndex index, const wchar_t* data) override;
    ITMPlugin::OptionReturn ShowOptionsDialog(void* hParent) override;

    // The state of one slot, as the host last read it.
    const SlotState& SlotStateAt(int index) const;

    // The configuration of the plugin: the slot bindings, the names the user gave the
    // devices and the devices they ignore.
    const PluginConfig& Config() const { return m_config; }

    // The slot bindings as they are stored.
    const SlotBindings& Bindings() const { return m_config.slots; }

    // The bindings as they are shown: a device the user ignores fills no slot.
    SlotBindings EffectiveBindings() const;

    // The devices of the latest snapshot, for the options dialog.
    std::vector<DeviceReading> DevicesForDialog() const;

    // The names the user gave the Fast Pair broadcast groups. The poll worker reads them
    // from its own thread, so they are handed over under a lock.
    std::vector<FastPairBinding> FastPairBindings() const;
    void SetFastPairBindings(std::vector<FastPairBinding> bindings);

    // Test seam: the tests replace the device reader with a fake one, so the test never
    // touches a real device. Call before OnInitialize.
    void SetPollFunctionForTesting(PollFunction poll);
    // Test seam: the tests shorten the poll interval and the poll deadline.
    void SetPollTimingForTesting(unsigned interval_ms, unsigned timeout_ms);
    // Test seam: the tests replace the options dialog with a fake one.
    void SetOptionsDialogForTesting(std::function<OptionsDialogResult(void*)> dialog);
    // Reads the configuration file again, as a restart of the host would.
    bool ReloadConfig();

private:
    CWDBatteryPlugin();

    void LoadConfig();
    bool SaveConfig();
    std::wstring ConfigPath() const;

    ITrafficMonitor* m_app = nullptr;
    std::wstring m_config_dir;
    std::wstring m_config_path;
    bool m_config_loaded = false;
    bool m_auto_bound = false;
    PluginConfig m_config{};
    mutable std::mutex m_fast_pair_mutex;
    std::vector<FastPairBinding> m_fast_pair;
    std::array<SlotState, kSlotCount> m_slots{};
    LastReadTimes m_last_read{};         // when each device was last read
    std::uint64_t m_last_snapshot_tick = 0;  // the snapshot the last read times came from
    std::array<CWDBatteryItem, kSlotCount> m_items{};
    std::unique_ptr<PollWorker> m_worker;
    PollFunction m_poll_override;
    std::function<OptionsDialogResult(void*)> m_options_dialog;
    unsigned m_interval_ms = 15000;
    unsigned m_timeout_ms = 20000;
};

}  // namespace wdbm
