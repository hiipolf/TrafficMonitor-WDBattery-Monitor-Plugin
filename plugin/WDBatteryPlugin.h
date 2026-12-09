// The plugin shell: the object the host talks to.
//
// The host freezes the set of display items when it loads the plugin, so this shell always
// exposes exactly eight items (ADR 0002). Everything the host reads comes from the latest
// snapshot; the device layer is only reached from the background poller (ADR 0001).
#pragma once

#include "PluginInterface.h"
#include "WDBatteryItem.h"
#include "poll_worker.h"
#include "slot_model.h"

#include <array>
#include <memory>
#include <string>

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

    // Test seam: the tests replace the device reader with a fake one, so the test never
    // touches a real device. Call before OnInitialize.
    void SetPollFunctionForTesting(PollFunction poll);
    // Test seam: the tests shorten the poll interval and the poll deadline.
    void SetPollTimingForTesting(unsigned interval_ms, unsigned timeout_ms);

private:
    CWDBatteryPlugin();

    ITrafficMonitor* m_app = nullptr;
    std::wstring m_config_dir;
    std::array<SlotState, kSlotCount> m_slots{};
    std::array<CWDBatteryItem, kSlotCount> m_items{};
    std::array<SlotBinding, kSlotCount> m_bindings{};
    bool m_auto_bound = false;
    std::unique_ptr<PollWorker> m_worker;
    PollFunction m_poll_override;
    unsigned m_interval_ms = 15000;
    unsigned m_timeout_ms = 20000;
};

}  // namespace wdbm
