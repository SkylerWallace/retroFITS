// Pages: a mod's page inside the game's own item-list page of Materia & Equipment (rui_page.cpp).
//
// rui_screen.cpp and rui_impl.cpp call in only through the hooks below (each call site is marked "pages:").
#pragma once
#include "rui_registry.h"

namespace rui {

// ---- what the game calls the page needs beyond GameOps (rui_game.h), as a table so the offline tests can stand in ----
struct PageOps {
    uint64_t (*back_name)();                                   // Virtual_Back's FName value, or 0
    void* (*reply_handled)(void* reply);                       // FReply::Handled on the key handler's reply; null: can't
    bool (*member_select)(void* window, int32_t index);        // UEndEquipWindow::OnMemberListSelectedIndexChanged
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
#endif

// ---- game object layout the page relies on (header dump, both 1.005 builds) ----
namespace page_layout {
constexpr uint32_t kWindowMateriaList = 0x530;    // UEndEquipWindow::Materia_List_All
constexpr uint32_t kWindowEquipInfo = 0x550;      // EquipInfo
constexpr uint32_t kWindowInfoAccessory = 0x560;  // EquipInfoDetail_Accessory
constexpr uint32_t kMateriaIcon03 = 0x410;        // UEndMateriaListAll::Icon_Item_03 (the weapon-skills row's icon)
constexpr uint32_t kCellTitle = 0x460;            // UEndItemCell::Txt_Title
constexpr uint32_t kCellNum = 0x3F8;              // Txt_Num: the row's value
constexpr uint32_t kCellNew = 0x420;              // Icon_New
constexpr uint32_t kCellIcon = 0x468;             // Icon_Item (UEndIconItem)
constexpr uint32_t kInfoIcon = 0x3D0, kInfoTitle = 0x3D8, kInfoText = 0x418;   // UEndEquipInfo
constexpr uint32_t kUserWidgetTree = 0x1D8;       // UUserWidget::WidgetTree
constexpr uint32_t kTreeRoot = 0x28;              // UWidgetTree::RootWidget
constexpr uint32_t kWidgetOpacity = 0xC4;         // UWidget::RenderOpacity
constexpr uint32_t kImageSetIndex = 0x13C;        // UEndImageSet::SelectedIndex
constexpr uint32_t kObjectClass = 0x10, kObjectName = 0x18;   // UObjectBase::ClassPrivate, NamePrivate
constexpr uint32_t kStructSize = 0x58;            // UStruct::PropertiesSize
constexpr uint32_t kItemCellBpSize = 0x5F0;       // Item_Cell_C (the BP class the item list's cells are)
constexpr uint8_t kStateListA = 34, kStateListB = 35;   // window state: the item list shows (Materia Loadouts, turn 1/7)
}  // namespace page_layout

}  // namespace rui
