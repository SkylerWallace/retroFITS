#pragma once

#include <cstddef>
#include <cstdint>

namespace rebirth_addresses {

enum class Binding {
    none,
#define REBIRTH_BINDING(name) name,
#include "RebirthBindingNames.inc"
#undef REBIRTH_BINDING
    count,
};

// These are offsets within class vtables for the selected game layout.
namespace steam104 {
inline constexpr std::size_t widgetRemoveFromParentSlot = 0x290;
inline constexpr std::size_t canvasSlotSynchronizePropertiesSlot = 0x278;
}

namespace steam105 {
inline constexpr std::size_t widgetRemoveFromParentSlot = 0x298;
inline constexpr std::size_t canvasSlotSynchronizePropertiesSlot = 0x280;
inline constexpr std::size_t platformFileGetLowerLevelSlot = 0x58;
inline constexpr std::size_t platformFileGetNameSlot = 0x68;
}

struct EquipmentCall {
    Binding site;
    Binding target;
};

struct EquipmentRuntime {
    EquipmentCall setupCategory;
    EquipmentCall selectCategory;
    EquipmentCall pressCategory;
    EquipmentCall refreshCategories;
    EquipmentCall setupPicker;
    EquipmentCall selectPicker;
    EquipmentCall pressPicker;
    Binding setScrollEnabled;
    Binding setVisibleRows;
    Binding setItemCount;
    Binding measureCategorySlot;
    Binding measureCategory;
    Binding setWidgetOpacity;
    Binding findWidget;
};

inline constexpr EquipmentRuntime kEquipment{
    {Binding::equipmentSetupCategorySite, Binding::equipmentSetupCategory},
    {Binding::equipmentSelectCategorySite, Binding::equipmentSelectCategory},
    {Binding::equipmentPressCategorySite, Binding::equipmentPressCategory},
    {Binding::equipmentRefreshCategoriesSite, Binding::equipmentRefreshCategories},
    {Binding::equipmentSetupPickerSite, Binding::equipmentSetupPicker},
    {Binding::equipmentSelectPickerSite, Binding::equipmentSelectPicker},
    {Binding::equipmentPressPickerSite, Binding::equipmentPressPicker},
    Binding::equipmentSetScrollEnabled,
    Binding::equipmentSetVisibleRows,
    Binding::equipmentSetItemCount,
    Binding::equipmentMeasureCategorySlot,
    Binding::equipmentMeasureCategory,
    Binding::equipmentSetWidgetOpacity,
    Binding::equipmentFindWidget,
};

enum class RuntimeLayout { Rebirth104, Rebirth105 };

// Resolve all required bindings for this layout before installing any hooks.
bool BindAddressMap(RuntimeLayout layout, void (*log)(const char*), bool hosted=false);
std::uintptr_t FindBinding(Binding binding);
void* RequireBinding(Binding binding);
struct MissingBinding {};

} // namespace rebirth_addresses
