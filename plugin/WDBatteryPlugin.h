// The plugin shell: the object the host talks to.
//
// The host freezes the set of display items when it loads the plugin, so this shell
// always exposes exactly eight items (ADR 0002). Everything the host reads comes from
// the in-memory slot states; the device layer is only reached from a background poll
// (ADR 0001).
#pragma once

#include "PluginInterface.h"
#include "WDBatteryItem.h"
#include "slot_model.h"

#include <array>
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

    // The snapshot the items read from.
    const SlotState& SlotStateAt(int index) const;
    void SetSlotState(int index, const SlotState& state);

private:
    CWDBatteryPlugin();

    ITrafficMonitor* m_app = nullptr;
    std::wstring m_config_dir;
    std::array<SlotState, kSlotCount> m_slots{};
    std::array<CWDBatteryItem, kSlotCount> m_items{};
};

}  // namespace wdbm
