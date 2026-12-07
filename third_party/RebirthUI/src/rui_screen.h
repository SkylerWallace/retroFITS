// The Materia & Equipment screen: what the active implementation does with each hook call (rui_screen.cpp).
#pragma once
#include "rui_layout.h"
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
void ScreenTick(Registry* r, int32_t slot, void* window, const void* geometry, float delta, void* original);
void ScreenAdopt(Registry* r);
void ScreenArmReturn(Registry* r, uint32_t handle);   // pages: the row the highlight goes back to

// The window, before the screen or the pages do anything with it: the first window resolves the reflected layout
// (LayoutResolveFrom, once per session). False while the layout isn't complete, or the build's window member and state
// offsets are unknown: the hooks then leave the window to the game.
bool ScreenLayoutReady(const void* window);

// Game object layout this screen relies on. 1.3.0: the reflected offsets come from the game's own reflection at
// runtime (rui_layout.h: each is read at its use from its entry in rui_layout_table.inc, which has the 1.005 value, and
// is 0 until the layout is ready); the two window fields the game doesn't reflect come from the build's sites. Engine
// layout, counts and the game's state values stay constants.
namespace layout {
constexpr uint32_t kFrameCode = 0x20, kFrameLocals = 0x28;           // FFrame
constexpr LayoutOffset kWindowListTitle{LayoutId::WindowListTitle};          // UEndEquipWindow::Txt_ListTitle_Category
constexpr LayoutOffset kWindowCategoryList{LayoutId::WindowCategoryList};    // Equip_CategoryList
constexpr LayoutOffset kWindowEquipList{LayoutId::WindowEquipList};          // EquipList (the item list; scrolls)
constexpr WindowOffset kWindowMember{WindowMemberOffset};            // selected member (int32, not reflected)
constexpr WindowOffset kWindowState{WindowStateOffset};              // the window's state (uint8, not reflected)
constexpr uint8_t kWindowStateCategories = 4;                        // the category list has the input
constexpr LayoutOffset kListAutoSetting{LayoutId::ListAutoSetting};  // UEndEquipCategoryList prompts
constexpr LayoutOffset kListRemove{LayoutId::ListRemove};
constexpr LayoutOffset kListBox{LayoutId::ListBox};                  // UEndEquipCategoryList::EquipCategoryList
constexpr LayoutOffset kBoxItemCount{LayoutId::BoxItemCount};        // UEndVirtualScrollBox::ItemCount (int32)
constexpr LayoutOffset kBoxDesiredCount{LayoutId::BoxDesiredCount};  // UEndVirtualScrollBox::DesiredCount (int32)
constexpr LayoutOffset kBoxSlotPadding{LayoutId::BoxSlotPadding};    // UEndVirtualScrollBox::SlotPadding (FMargin)
constexpr LayoutOffset kEquipListBox{LayoutId::EquipListBox};        // UEndEquipList::SelectList
// UEndVirtualScrollBox's scroll bar: WidgetBarStyle (FScrollBarStyle) and its size, then the fields from Orientation
// (ScrollBarVisibility, ScrollbarThickness, AlwaysShowScrollbar, ScrollBarPosition; SupportsPageScroll) to the end of
// SupportsKeyDown.
constexpr LayoutOffset kBoxBarStyle{LayoutId::BoxBarStyle}, kBoxBarStyleSize{LayoutId::BoxBarStyleSize};
constexpr LayoutOffset kBoxBarFields{LayoutId::BoxBarFields}, kBoxBarFieldsEnd{LayoutId::BoxBarFieldsEnd};
constexpr LayoutOffset kCellText{LayoutId::CategoryCellText};        // UEndEquipCategoryCell::Txt_EquipCategory
constexpr LayoutOffset kCellNotUsed{LayoutId::CategoryCellNotUsed};  // Txt_NotUsed
constexpr LayoutOffset kCellIcon{LayoutId::CategoryCellIcon};        // Icon_Item
constexpr LayoutOffset kCellBaseBlue{LayoutId::CategoryCellBaseBlue};   // Equip_CategoryCell_C::Base_Blue
constexpr LayoutOffset kCellBaseRing{LayoutId::CategoryCellBaseRing};   // Base_Ring
constexpr LayoutOffset kCellLock{LayoutId::CategoryCellLock};        // Icon_Lock
constexpr LayoutOffset kIconImages{LayoutId::IconImages};            // UEndIconItem: 14 UEndImageSet*, 8 apart
constexpr LayoutOffset kWidgetVisibility{LayoutId::WidgetVisibility};       // UWidget::Visibility (uint8)
constexpr LayoutOffset kWidgetRenderScale{LayoutId::WidgetRenderScale};     // UWidget::RenderTransform.Scale (FVector2D)
constexpr int kIconCount = 14;

// 1.2: the left column and the gear chain (CXXHeaderDump: EndGame.hpp, UMG.hpp, Equip.hpp, StatusList.hpp,
// MemberEquipList.hpp).
constexpr uint32_t kObjectClass = 0x10;                              // UObjectBase::ClassPrivate
constexpr LayoutOffset kWidgetSlot{LayoutId::WidgetSlot};            // UWidget::Slot
constexpr LayoutOffset kWidgetTranslation{LayoutId::WidgetTranslation};     // UWidget::RenderTransform.Translation (FVector2D)
constexpr LayoutOffset kSlotParent{LayoutId::PanelSlotParent};       // UPanelSlot::Parent
constexpr LayoutOffset kSlotContent{LayoutId::PanelSlotContent};     // UPanelSlot::Content
constexpr LayoutOffset kSlotLayout{LayoutId::CanvasSlotLayout};      // UEndCanvasPanelSlot::LayoutData
constexpr LayoutOffset kSlotAutoSize{LayoutId::CanvasSlotAutoSize};  // UEndCanvasPanelSlot::bAutoSize
constexpr LayoutOffset kPanelSlots{LayoutId::PanelSlots};            // UPanelWidget::Slots (TArray<UPanelSlot*>)
constexpr LayoutOffset kWindowStatusList{LayoutId::WindowStatusList};       // UEndEquipWindow::StatusList (the Attributes)
constexpr LayoutOffset kWindowChain{LayoutId::WindowChain};          // UEndEquipWindow::MemberEquipList (the chain)
constexpr LayoutOffset kWindowMateriaTitleText{LayoutId::WindowMateriaTitleText};   // Txt_ListTitle_Category_1 ("Materia")
constexpr LayoutOffset kWindowMateriaBlock{LayoutId::WindowMateriaBlock};   // Materia_List_All (the socket rows)
constexpr LayoutOffset kEquipMateriaTitle{LayoutId::EquipMateriaTitle};     // UEquip_C::ListTitle_MateriaList
constexpr LayoutOffset kEquipStatusTitle{LayoutId::EquipStatusTitle};       // UEquip_C::ListTitle_Status
constexpr LayoutOffset kEquipStatusTitleText{LayoutId::EquipStatusTitleText};   // UEquip_C::Txt_ListTitle_Status ("Attributes")
constexpr LayoutOffset kStatusBox{LayoutId::StatusBox};              // UEndStatusList::StatusList (UEndVirtualScrollBox)
constexpr LayoutOffset kStatusBg{LayoutId::StatusBg};                // UStatusList_C::Bg
constexpr LayoutOffset kStatusLines{LayoutId::StatusLines};          // UStatusList_C::Line_1 .. Line_10, 8 apart
constexpr LayoutOffset kStatCellValue{LayoutId::StatCellValue};      // UEndStatusListCell::Txt_Value
constexpr LayoutOffset kStatCellDifference{LayoutId::StatCellDifference};   // Txt_Difference
constexpr LayoutOffset kChainEntries{LayoutId::ChainEntries};        // UEndMemberEquipList::Equip_01 .. Equip_03
constexpr LayoutOffset kEntryTitle{LayoutId::EntryTitle};            // UEndMemberEquipListCell::Txt_Title
constexpr LayoutOffset kEntryMateria{LayoutId::EntryMateria};        // Materia_ListNew2
constexpr LayoutOffset kEntryIcon{LayoutId::EntryIcon};              // Icon_Item
constexpr LayoutOffset kEntryAbility{LayoutId::EntryAbility};        // AbilityName
constexpr LayoutOffset kMateriaBox{LayoutId::MateriaBox};            // UEndMateriaListNew::Materia_List_Box
constexpr LayoutOffset kMateriaSummon{LayoutId::MateriaSummon};      // SummonPnl
constexpr LayoutOffset kSocketLine{LayoutId::SocketLine};            // UEndMateriaListCellNew::Line
constexpr LayoutOffset kSocketIcon{LayoutId::SocketIcon};            // Icon_Item
constexpr int kChainVanillaEntries = 3;
// 1.2, turn 2: the stage, the window's own rulers and the clipping (the same header dump).
constexpr uint32_t kObjectOuter = 0x20;                              // UObjectBase::OuterPrivate
constexpr LayoutOffset kWidgetClipping{LayoutId::WidgetClipping};    // UWidget::Clipping (EWidgetClipping)
constexpr LayoutOffset kWidgetRenderOpacity{LayoutId::WidgetRenderOpacity};   // UWidget::RenderOpacity (float)
constexpr LayoutOffset kWindowMemberList{LayoutId::WindowMemberList};       // UEndEquipWindow::MemberList
constexpr LayoutOffset kWindowMemberTitle{LayoutId::WindowMemberTitle};     // UEndEquipWindow::CategoryTitle_Member
constexpr LayoutOffset kEquipBg{LayoutId::EquipBg};                  // UEquip_C::Bg (the window's Attributes box)
constexpr LayoutOffset kEquipBgMateria{LayoutId::EquipBgMateria};    // UEquip_C::Bg_MateriaList
constexpr LayoutOffset kEquipLines{LayoutId::EquipLines};            // UEquip_C::Line_1 .. Line_10, 8 apart
constexpr LayoutOffset kStatCellIcon{LayoutId::StatCellIcon};        // UEndStatusListCell::Icon_Item
constexpr LayoutOffset kTextJustification{LayoutId::TextJustification};     // UEndTextBlock::Justification
// 1.2, turn 3: the scrolling category box, the stage and the comparison (the same header dump).
constexpr LayoutOffset kBoxCulling{LayoutId::BoxCulling};            // UEndVirtualScrollBox::CullingBoundsExtension (FMargin)
constexpr LayoutOffset kStatCellTitle{LayoutId::StatCellTitle};      // UEndStatusListCell::Txt_Title
constexpr LayoutOffset kTextString{LayoutId::TextString};            // UEndTextBlock::Text (FString)
// 1.2, turn 4: the way into the categories, and the scrolling box's shadows (EndGame.hpp UEndVirtualScrollBox::
// WidgetStyle, an FScrollBoxStyle; SlateCore.hpp: its TopShadowBrush and BottomShadowBrush, each an FSlateBrush, and
// their TintColor's alpha: WidgetStyle.TopShadowBrush.TintColor.SpecifiedColor.A, 0x13C on 1.005, and 0x1C4).
// Turn 4's vanilla log (a0): opening none -> 1 -> 2, A on a member 2 -> 3 -> 4, Back 4 -> 5 -> 2, closing 2 -> 39 -> 0.
constexpr uint8_t kWindowStateToCategories = 3;                      // the member list fading to the categories
// The game's Set Materia screen (R on the categories; RebirthUI 1.2.6's owner log, 2026-12-05): in 4 -> 9 -> 10 -> 11,
// the screen 12 (12 -> 11, and 12 -> 17 -> 18 [-> 19] -> 12 choosing a materia), out 12 -> 13 -> 14 -> 15 -> 16 -> 4.
constexpr uint8_t kWindowStateSetMateriaFirst = 9, kWindowStateSetMateriaLast = 19;
// Its way out, from Back on its screen (12 -> 13; the sockets2 turn's logs: 12 -> 13 only ever went on to 14, 15, 16
// and 4, and 16 -> 4 came 0.7-1.1 s after 12 -> 13, the last 0.3-0.4 s of it after 15 -> 16).
constexpr uint8_t kWindowStateSetMateriaExitFirst = 13, kWindowStateSetMateriaExitLast = 16;
constexpr LayoutOffset kBoxTopShadowAlpha{LayoutId::BoxTopShadowAlpha};
constexpr LayoutOffset kBoxBottomShadowAlpha{LayoutId::BoxBottomShadowAlpha};
}  // namespace layout

extern const char* const kIconImageNames[layout::kIconCount];

// Shows one image set of an icon item (UEndIconItem), at an index, and hides the others.
void ShowIconImage(void* icon_item, const char* image_set, int32_t index);

}  // namespace rui
