// The Materia & Equipment screen: what the active implementation does with each hook call (rui_screen.cpp).
#pragma once
#include "rui_registry.h"

namespace rui {

const char* CurrentBuildName();
void ScreenRowsChanged(Registry* r);
void ScreenRowValueChanged(Registry* r, int slot);
void* ScreenWindow(Registry* r);
bool ScreenFocusRow(Registry* r, uint32_t handle);
void ScreenExec(Registry* r, int32_t slot, void* context, void* stack, void* result, void* original);
void* ScreenKeyDown(Registry* r, int32_t slot, void* window, void* reply, const void* geometry, const void* event, void* original);
void ScreenCategoryRefresh(Registry* r, int32_t slot, void* window, void* original);
void ScreenAdopt(Registry* r);

// Game object layout this screen relies on (header dump; the same in both 1.005 builds).
namespace layout {
constexpr uint32_t kFrameCode = 0x20, kFrameLocals = 0x28;           // FFrame
constexpr uint32_t kWindowListTitle = 0x520;                         // UEndEquipWindow::Txt_ListTitle_Category
constexpr uint32_t kWindowCategoryList = 0x538;                      // Equip_CategoryList
constexpr uint32_t kWindowEquipList = 0x540;                         // EquipList (the item list; scrolls)
constexpr uint32_t kWindowMember = 0x7A0;                            // selected member (int32, not reflected)
constexpr uint32_t kWindowState = 0x590;                             // the window's state (uint8, not reflected)
constexpr uint8_t kWindowStateCategories = 4;                        // the category list has the input
constexpr uint32_t kListAutoSetting = 0x3E0, kListRemove = 0x3E8;    // UEndEquipCategoryList prompts
constexpr uint32_t kListBox = 0x3D0;                                 // UEndEquipCategoryList::EquipCategoryList
constexpr uint32_t kBoxItemCount = 0x838;                            // UEndVirtualScrollBox::ItemCount (int32)
constexpr uint32_t kBoxDesiredCount = 0x83C;                         // UEndVirtualScrollBox::DesiredCount (int32)
constexpr uint32_t kBoxSlotPadding = 0x840;                          // UEndVirtualScrollBox::SlotPadding (FMargin)
constexpr uint32_t kEquipListBox = 0x3D0;                            // UEndEquipList::SelectList
// UEndVirtualScrollBox's scroll bar: WidgetBarStyle (FScrollBarStyle, 0x4D0), then Orientation, ScrollBarVisibility,
// ScrollbarThickness, AlwaysShowScrollbar, ScrollBarPosition; SupportsPageScroll, SupportsKeyDown.
constexpr uint32_t kBoxBarStyle = 0x330, kBoxBarStyleSize = 0x4D0;
constexpr uint32_t kBoxBarFields = 0x800, kBoxBarFieldsSize = 0x22;
constexpr uint32_t kCellText = 0x3C8, kCellNotUsed = 0x3D0, kCellIcon = 0x3D8;          // UEndEquipCategoryCell
constexpr uint32_t kCellBaseBlue = 0x408, kCellBaseRing = 0x410, kCellLock = 0x428;     // Equip_CategoryCell_C
constexpr uint32_t kIconImages = 0x3C8;                              // UEndIconItem: 14 UEndImageSet*, 8 apart
constexpr uint32_t kWidgetVisibility = 0xC3;                         // UWidget::Visibility (uint8)
constexpr uint32_t kWidgetRenderScale = 0x98;                        // UWidget::RenderTransform.Scale (FVector2D)
constexpr int kIconCount = 14;
}  // namespace layout

extern const char* const kIconImageNames[layout::kIconCount];

}  // namespace rui
