// Pages: a mod's page inside the game's own item-list page of Materia & Equipment (rui_page.cpp).
//
// rui_screen.cpp and rui_impl.cpp call in only through the hooks below (each call site is marked "pages:").
#pragma once
#include "rui_layout.h"
#include "rui_registry.h"

namespace rui {

// ---- what the game calls the page needs beyond GameOps (rui_game.h), as a table so the offline tests can stand in ----
struct PageOps {
    uint64_t (*back_name)();                                   // Virtual_Back's FName value, or 0
    void* (*reply_handled)(void* reply);                       // FReply::Handled on the key handler's reply; null: can't
    bool (*member_select)(void* window, int32_t index);        // UEndEquipWindow::OnMemberListSelectedIndexChanged
                                                               // (also the gear rows' redraw back on the overview, L16)
    bool (*set_color)(void* widget, int call, const float rgba[4]);   // SetColorAndOpacity (PageCall)
    bool (*play_animation)(void* widget, void* animation, uint8_t mode);   // UUserWidget::PlayAnimation, once, from 0
    bool (*hold_icon_color)(void* icon);   // the icon colour filter into UUserWidget::SetColorAndOpacity (once)
    bool (*play_cell_animation)(void* widget, void* animation, uint8_t mode);   // UEndUserWidget::PlayAnimationEx
    bool (*call_event)(void* object, void* function);   // a Blueprint event of the object's class, its parms zeroed
};
const PageOps& PageGame();
void SetPageOpsForTesting(const PageOps* ops);

// ---- hooks from rui_screen.cpp ----
// Every exec hook call, first. True when the page handled the call completely (the caller does nothing more).
bool PageExec(Registry* r, int32_t slot, void* context, void* stack, void* result, void* original);
// After the screen handled a category hook call (the screen may have rewritten the list title).
void PageAfterExec(Registry* r, int32_t slot, void* context);
// Around a framework row's on_press: open_page is allowed only in between. PageEndPress: whether a page opened.
void PageBeginPress(Registry* r, uint32_t row, int32_t client, void* window, int32_t member);
bool PageEndPress(Registry* r);
// After the game's press ran as the accessory row for a page: did the game open its list?
void PageAfterGamePress(Registry* r, void* window);
// The window's key handler. True when the page answered (*out is the reply to return).
bool PageKeyDown(Registry* r, void* window, void* reply, const void* geometry, const void* event, void* original, void** out);
// The window's category refresh (it runs when the overview is built).
void PageCategoryRefresh(Registry* r, void* window);
// The window's tick (rui_impl.cpp, after the screen's, page open or not): a live page's cells kept as painted, and the
// overview's gear rows redrawn once the window is back on it (L16).
void PageTick(Registry* r, void* window);
// A row's icon for painting: the image set (index into kIconImageNames) and its SelectedIndex, or false for none.
// Resolves RUI_ICON_BORROWED names against the window's own widgets.
bool PageResolveIcon(void* window, uint32_t kind, const char* name, int32_t index, int* set_out, int32_t* index_out);

// ---- the API entries (rui_impl.cpp) ----
RuiResult PageOpen(Registry* r, int32_t client, RuiRow row, uint32_t flags, const RuiPageCallbacks* cb, RuiPage* out);
RuiResult PageSetRows(Registry* r, int32_t client, RuiPage page, const RuiPageRow* rows, int32_t count, int32_t cursor);
RuiResult PageSetInfo(Registry* r, int32_t client, RuiPage page, const wchar_t* title, const wchar_t* text);
RuiResult PageSetHeader(Registry* r, int32_t client, RuiPage page, const wchar_t* text);
RuiResult PageSetPrompts(Registry* r, int32_t client, RuiPage page, const RuiPrompt* prompts, int32_t count);
RuiResult PageSwallowKeys(Registry* r, int32_t client, RuiPage page, const char* const* keys, int32_t count);
RuiResult PageClose(Registry* r, int32_t client, RuiPage page);
RuiResult PageRefreshMember(Registry* r, int32_t member);   // refresh_stats(member); refresh_overview with -1
void PageDisconnect(Registry* r, int32_t client);
#ifdef RUI_TESTING
void PageResetForTesting();    // closes nothing: forgets the page, its records and the game thread
void* PageFindFunctionForTesting(void* object, int call);   // a PageCall's UFunction looked up by name (rui_page.cpp)
void PageIconColorSetForTesting(void* widget);   // what the icon colour filter does after the game's setter
#endif

// ---- game object layout the page relies on (header dump) ----
// 1.3.0: the reflected offsets come from the game's own reflection at runtime (rui_layout.h: each is read at its use
// from its entry in rui_layout_table.inc, which has the 1.005 value, and is 0 until the layout is ready). Engine layout,
// counts and the game's state values stay constants.
namespace page_layout {
constexpr LayoutOffset kWindowMateriaList{LayoutId::WindowMateriaBlock};    // UEndEquipWindow::Materia_List_All
constexpr LayoutOffset kWindowEquipInfo{LayoutId::WindowEquipInfo};         // EquipInfo
constexpr LayoutOffset kWindowInfoAccessory{LayoutId::WindowInfoAccessory}; // EquipInfoDetail_Accessory
constexpr LayoutOffset kMateriaIcon03{LayoutId::MateriaIcon03};     // UEndMateriaListAll::Icon_Item_03 (the weapon-skills row's icon)
constexpr LayoutOffset kCellTitle{LayoutId::ItemCellTitle};         // UEndItemCell::Txt_Title
constexpr LayoutOffset kCellNum{LayoutId::ItemCellNum};             // Txt_Num: the row's value
constexpr LayoutOffset kCellNew{LayoutId::ItemCellNew};             // Icon_New
constexpr LayoutOffset kCellIcon{LayoutId::ItemCellIcon};           // Icon_Item (UEndIconItem)
constexpr LayoutOffset kInfoIcon{LayoutId::InfoIcon}, kInfoTitle{LayoutId::InfoTitle}, kInfoText{LayoutId::InfoText};   // UEndEquipInfo
constexpr LayoutOffset kUserWidgetTree{LayoutId::UserWidgetTree};   // UUserWidget::WidgetTree
constexpr LayoutOffset kTreeRoot{LayoutId::TreeRoot};               // UWidgetTree::RootWidget
constexpr LayoutOffset kWidgetOpacity{LayoutId::WidgetRenderOpacity};   // UWidget::RenderOpacity
constexpr LayoutOffset kImageSetIndex{LayoutId::ImageSetIndex};     // UEndImageSet::SelectedIndex
constexpr LayoutOffset kImageSetImages{LayoutId::ImageSetImages};   // UEndImageSet::Images (TArray<FEndMenuImage>)
constexpr LayoutOffset kImageSetColor{LayoutId::ImageSetColor};     // UEndImageSet::ColorAndOpacity (FLinearColor)
constexpr LayoutOffset kUserWidgetColor{LayoutId::UserWidgetColor}; // UUserWidget::ColorAndOpacity (FLinearColor)
constexpr uint32_t kObjectClass = 0x10, kObjectName = 0x18;   // UObjectBase::ClassPrivate, NamePrivate
constexpr uint32_t kStructSize = 0x58;            // UStruct::PropertiesSize
constexpr LayoutOffset kItemCellBpSize{LayoutId::ItemCellBpSize};   // Item_Cell_C's size (the BP class the item list's cells are)
constexpr LayoutOffset kCellAnims{LayoutId::ItemCellAnims};         // Item_Cell_C's 12 UWidgetAnimation pointers (BtnHover_Gray .. BtnHover)
constexpr LayoutOffset kCellBtnHover{LayoutId::ItemCellBtnHover};   // Item_Cell_C::BtnHover: the selected row's blue (Highlight)
constexpr LayoutOffset kAnimationDuplication{LayoutId::UserWidgetAnimationDuplication};   // UEndUserWidget::bAnimationDuplication
constexpr LayoutOffset kSharedAnimations{LayoutId::UserWidgetSharedAnimations};   // UEndUserWidget::SharedAnimations (TMap<FName, UWidgetAnimation*>)
constexpr LayoutOffset kCellButton{LayoutId::ItemCellButton};       // Item_Cell_C::MainMenu_Btn (UEndButton)
constexpr LayoutOffset kButtonOnHoveredNum{LayoutId::ButtonOnHoveredNum};   // UEndButton::OnHovered's binding count (OnHovered + 8):
                                                  // the game's setup empties it when it puts its own hover callback on the button
constexpr LayoutOffset kButtonOnHovered{LayoutId::ButtonOnHovered}, kButtonOnUnhovered{LayoutId::ButtonOnUnhovered};   // their
                                                  // TArray<FScriptDelegate> data: each delegate {FWeakObjectPtr, FName FunctionName}, 16 bytes
constexpr LayoutOffset kButtonOnUnhoveredNum{LayoutId::ButtonOnUnhoveredNum};   // UEndButton::OnUnhovered's binding count (OnUnhovered + 8)
constexpr LayoutOffset kButtonIsFocusable{LayoutId::ButtonIsFocusable};   // UEndButton::IsFocusable (bool): read when its Slate button is built
constexpr int kCellAnimCount = 12;
constexpr LayoutOffset kActivePlayers{LayoutId::UserWidgetActivePlayers}, kStoppedPlayers{LayoutId::UserWidgetStoppedPlayers};   // UUserWidget::Active/StoppedSequencePlayers (TArray)
constexpr LayoutOffset kPlayerAnimation{LayoutId::PlayerAnimation}; // UUMGSequencePlayer::Animation
constexpr LayoutOffset kInfoStatusCell{LayoutId::InfoStatusCell};   // UEndEquipInfo::Pnl_StatusCell (the materia "Lv." row and its bar)
constexpr uint32_t kStructSuper = 0x40;           // UStruct::SuperStruct
constexpr LayoutOffset kClassAnimations{LayoutId::ClassAnimations}; // UWidgetBlueprintGeneratedClass::Animations (TArray; dev probe)
constexpr uint32_t kFunctionOuter = 0x20;         // UObjectBase::OuterPrivate: a UFunction's class
constexpr uint32_t kStructChildren = 0x48;        // UStruct::Children (a class's UFunctions)
constexpr uint32_t kFieldNext = 0x28;             // UField::Next
constexpr uint32_t kFunctionParmsSize = 0xB6;     // UFunction::ParmsSize
constexpr LayoutOffset kInfoBpSize{LayoutId::InfoBpSize};           // EquipInfo_C's size (the BP class the info panel is): its own parts below
constexpr LayoutOffset kInfoBaseBlack{LayoutId::InfoBaseBlack};     // EquipInfo_C::Base_Black (64 x 64 at 0, 0: the ring behind the icon)
constexpr LayoutOffset kInfoAnims{LayoutId::InfoAnims};             // EquipInfo_C's 11 mode animations (Craft .. Weapon; dev probe)
constexpr int kInfoAnimCount = 11;
constexpr uint32_t kKeyCharacterCode = 0x30, kKeyCode = 0x34;   // FKeyEvent::CharacterCode, KeyCode
// The Materia panel's socket cells ("materia.empty_socket"): UEndMateriaListAll::Materia_List1/2 (UEndMateriaListNew),
// its Materia_List_Box, and UEndMateriaListCellNew's parts (turn 7: an empty socket is the cell with its orb collapsed)
constexpr LayoutOffset kMateriaList1{LayoutId::MateriaList1}, kMateriaList2{LayoutId::MateriaList2};
constexpr LayoutOffset kMateriaListBox{LayoutId::MateriaBox};
constexpr LayoutOffset kSocketBase{LayoutId::SocketBase}, kSocketLine{LayoutId::SocketLine};
constexpr LayoutOffset kSocketOrb{LayoutId::SocketIcon}, kSocketLight{LayoutId::SocketLight};
constexpr LayoutOffset kSocketLightBase{LayoutId::SocketLightBase}, kSocketLightLine{LayoutId::SocketLightLine};
constexpr LayoutOffset kSocketCursor{LayoutId::SocketCursor};
constexpr LayoutOffset kSocketCellSize{LayoutId::SocketCellSize};   // UEndMateriaListCellNew's size: a socket cell class is at least this
constexpr uint8_t kStateListA = 34, kStateListB = 35;   // window state: the item list shows (Materia Loadouts, turn 1/7)
constexpr uint8_t kStateListClosing = 36, kStateListClosed = 37;   // window state: Back from the item list, on its
                                                                  // way to the overview (35 -> 36 -> 37 -> 4)
}  // namespace page_layout

}  // namespace rui
