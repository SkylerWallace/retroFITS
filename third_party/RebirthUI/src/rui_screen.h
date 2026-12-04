// The Materia & Equipment screen: what the active implementation does with each hook call (rui_screen.cpp).
#pragma once
#include "rui_registry.h"

namespace rui {

const char* CurrentBuildName();
int32_t WindowMember(const void* window);   // the member Materia & Equipment shows (0 when unreadable)
void ScreenRowsChanged(Registry* r);
void ScreenRowValueChanged(Registry* r, int slot);
void* ScreenWindow(Registry* r);
bool ScreenFocusRow(Registry* r, uint32_t handle);
void ScreenExec(Registry* r, int32_t slot, void* context, void* stack, void* result, void* original);
void* ScreenKeyDown(Registry* r, int32_t slot, void* window, void* reply, const void* geometry, const void* event, void* original);
void ScreenCategoryRefresh(Registry* r, int32_t slot, void* window, void* original);
void ScreenAdopt(Registry* r);
void ScreenArmReturn(Registry* r, uint32_t handle);   // pages: the row the highlight goes back to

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

// 1.2: the left column and the gear chain (CXXHeaderDump: EndGame.hpp, UMG.hpp, Equip.hpp, StatusList.hpp,
// MemberEquipList.hpp; the same in both 1.005 builds, as above).
constexpr uint32_t kObjectClass = 0x10;                              // UObjectBase::ClassPrivate
constexpr uint32_t kWidgetSlot = 0x28;                               // UWidget::Slot
constexpr uint32_t kWidgetTranslation = 0x90;                        // UWidget::RenderTransform.Translation (FVector2D)
constexpr uint32_t kSlotParent = 0x28, kSlotContent = 0x30;          // UPanelSlot
constexpr uint32_t kSlotLayout = 0x38, kSlotAutoSize = 0x60;         // UEndCanvasPanelSlot::LayoutData, bAutoSize
constexpr uint32_t kPanelSlots = 0x108;                              // UPanelWidget::Slots (TArray<UPanelSlot*>)
constexpr uint32_t kWindowStatusList = 0x4F0;                        // UEndEquipWindow::StatusList (the Attributes)
constexpr uint32_t kWindowChain = 0x510;                             // UEndEquipWindow::MemberEquipList (the chain)
constexpr uint32_t kWindowMateriaTitleText = 0x528;                  // Txt_ListTitle_Category_1 ("Materia")
constexpr uint32_t kWindowMateriaBlock = 0x530;                      // Materia_List_All (the socket rows)
constexpr uint32_t kEquipMateriaTitle = 0x21E8;                      // UEquip_C::ListTitle_MateriaList
constexpr uint32_t kEquipStatusTitle = 0x21F0;                       // UEquip_C::ListTitle_Status
constexpr uint32_t kEquipStatusTitleText = 0x2210;                   // UEquip_C::Txt_ListTitle_Status ("Attributes")
constexpr uint32_t kStatusBox = 0x400;                               // UEndStatusList::StatusList (UEndVirtualScrollBox)
constexpr uint32_t kStatusBg = 0x4F0;                                // UStatusList_C::Bg
constexpr uint32_t kStatusLines = 0x510;                             // UStatusList_C::Line_1 .. Line_10, 8 apart
constexpr uint32_t kStatCellValue = 0x3D8, kStatCellDifference = 0x3E0;   // UEndStatusListCell
constexpr uint32_t kChainEntries = 0x3C8;                            // UEndMemberEquipList::Equip_01 .. Equip_03
constexpr uint32_t kEntryTitle = 0x3C8, kEntryMateria = 0x3D8;       // UEndMemberEquipListCell::Txt_Title, Materia_ListNew2
constexpr uint32_t kEntryIcon = 0x3E0, kEntryAbility = 0x3E8;        // Icon_Item, AbilityName
constexpr uint32_t kMateriaBox = 0x3C8, kMateriaSummon = 0x3D0;      // UEndMateriaListNew::Materia_List_Box, SummonPnl
constexpr uint32_t kSocketLine = 0x3D0, kSocketIcon = 0x3D8;         // UEndMateriaListCellNew::Line, Icon_Item
constexpr int kChainVanillaEntries = 3;
}  // namespace layout

extern const char* const kIconImageNames[layout::kIconCount];

// Shows one image set of an icon item (UEndIconItem), at an index, and hides the others.
void ShowIconImage(void* icon_item, const char* image_set, int32_t index);

}  // namespace rui
