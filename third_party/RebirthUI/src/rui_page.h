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
constexpr uint32_t kImageSetImages = 0x108;       // UEndImageSet::Images (TArray<FEndMenuImage>)
constexpr uint32_t kImageSetColor = 0x118;        // UEndImageSet::ColorAndOpacity (FLinearColor)
constexpr uint32_t kUserWidgetColor = 0x110;      // UUserWidget::ColorAndOpacity (FLinearColor)
constexpr uint32_t kObjectClass = 0x10, kObjectName = 0x18;   // UObjectBase::ClassPrivate, NamePrivate
constexpr uint32_t kStructSize = 0x58;            // UStruct::PropertiesSize
constexpr uint32_t kItemCellBpSize = 0x5F0;       // Item_Cell_C (the BP class the item list's cells are)
constexpr uint32_t kCellBaseHover = 0x560, kCellBaseSelected = 0x568;   // Item_Cell_C::Base_Hover, Base_Selected
constexpr uint32_t kCellAnims = 0x4E8;            // Item_Cell_C's 12 UWidgetAnimation pointers (BtnHover_Gray .. BtnHover)
constexpr uint32_t kCellBtnHover = 0x540;         // Item_Cell_C::BtnHover: the selected row's blue (Highlight)
constexpr uint32_t kAnimationDuplication = 0x261;   // UEndUserWidget::bAnimationDuplication
constexpr uint32_t kSharedAnimations = 0x378;     // UEndUserWidget::SharedAnimations (TMap<FName, UWidgetAnimation*>)
constexpr uint32_t kCellButton = 0x5C8;           // Item_Cell_C::MainMenu_Btn (UEndButton)
constexpr uint32_t kButtonOnHoveredNum = 0x430;   // UEndButton::OnHovered's binding count (0x428 + 8): the game's setup
                                                  // empties it when it puts its own hover callback on the button
constexpr uint32_t kButtonOnHovered = 0x428, kButtonOnUnhovered = 0x438;   // their TArray<FScriptDelegate> data: each
                                                  // delegate {FWeakObjectPtr, FName FunctionName}, 16 bytes
constexpr uint32_t kButtonOnUnhoveredNum = 0x440; // UEndButton::OnUnhovered's binding count (0x438 + 8)
constexpr uint32_t kButtonIsFocusable = 0x3BB;    // UEndButton::IsFocusable (bool): read when its Slate button is built
constexpr int kCellAnimCount = 12;
constexpr uint32_t kActivePlayers = 0x1A0, kStoppedPlayers = 0x1B8;   // UUserWidget::Active/StoppedSequencePlayers (TArray)
constexpr uint32_t kPlayerAnimation = 0x410;      // UUMGSequencePlayer::Animation
constexpr uint32_t kInfoStatusCell = 0x3C8;       // UEndEquipInfo::Pnl_StatusCell (the materia "Lv." row and its bar)
constexpr uint32_t kStructSuper = 0x40;           // UStruct::SuperStruct
constexpr uint32_t kClassAnimations = 0x348;      // UWidgetBlueprintGeneratedClass::Animations (TArray; dev probe)
constexpr uint32_t kFunctionOuter = 0x20;         // UObjectBase::OuterPrivate: a UFunction's class
constexpr uint32_t kStructChildren = 0x48;        // UStruct::Children (a class's UFunctions)
constexpr uint32_t kFieldNext = 0x28;             // UField::Next
constexpr uint32_t kFunctionParmsSize = 0xB6;     // UFunction::ParmsSize
constexpr uint32_t kInfoBpSize = 0x588;           // EquipInfo_C (the BP class the info panel is): its own parts below
constexpr uint32_t kInfoBaseBlack = 0x498;        // EquipInfo_C::Base_Black (64 x 64 at 0, 0: the ring behind the icon)
constexpr uint32_t kInfoAnims = 0x440;            // EquipInfo_C's 11 mode animations (Craft .. Weapon; dev probe)
constexpr int kInfoAnimCount = 11;
constexpr uint32_t kKeyCharacterCode = 0x30, kKeyCode = 0x34;   // FKeyEvent::CharacterCode, KeyCode
// The Materia panel's socket cells ("materia.empty_socket"): UEndMateriaListAll::Materia_List1/2 (UEndMateriaListNew),
// its Materia_List_Box, and UEndMateriaListCellNew's parts (turn 7: an empty socket is the cell with its orb collapsed)
constexpr uint32_t kMateriaList1 = 0x3E8, kMateriaList2 = 0x400, kMateriaListBox = 0x3C8;
constexpr uint32_t kSocketBase = 0x3C8, kSocketLine = 0x3D0, kSocketOrb = 0x3D8, kSocketLight = 0x3E0;
constexpr uint32_t kSocketLightBase = 0x3E8, kSocketLightLine = 0x3F0, kSocketCursor = 0x3F8;
constexpr uint32_t kSocketCellSize = 0x400;       // UEndMateriaListCellNew's size: a socket cell class is at least this
constexpr uint8_t kStateListA = 34, kStateListB = 35;   // window state: the item list shows (Materia Loadouts, turn 1/7)
constexpr uint8_t kStateListClosing = 36, kStateListClosed = 37;   // window state: Back from the item list, on its
                                                                  // way to the overview (35 -> 36 -> 37 -> 4)
}  // namespace page_layout

}  // namespace rui
