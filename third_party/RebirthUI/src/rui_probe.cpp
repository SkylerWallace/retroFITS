// Dev probe (built only with RUI_DEV_PROBE, into the in-game test client G): logs the layout facts the 1.2 left column
// and gear chain rely on, read from the running game. Read only. The slots say where the game lays a widget out; the
// cached geometry says where it was last drawn, in screen pixels, so a frame can be checked against the log.
// tests/game_client/PROBES.md says what each line answers.
#ifdef RUI_DEV_PROBE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "rui_game.h"
#include "rui_internal.h"
#include "rui_probe.h"
#include "rui_screen.h"

namespace rui {
namespace {

namespace L = layout;

constexpr ULONGLONG kSettleMs = 100;           // a few frames: the change has been drawn
// The reflected offsets only the probe reads (rui_layout_table.inc, as in rui_screen.h).
constexpr LayoutOffset kEquipLine1{LayoutId::EquipLine1};   // UEquip_C::Line1, Line2: separators of the window's left column
constexpr LayoutOffset kEquipLine2{LayoutId::EquipLine2};
constexpr LayoutOffset kEquipMateriaSet{LayoutId::EquipMateriaSet};         // UEquip_C::MateriaSet_All
constexpr LayoutOffset kBoxClippingPadding{LayoutId::BoxClippingPadding};   // UEndVirtualScrollBox::ClippingPadding (FMargin)
constexpr LayoutOffset kBoxCursorBounds{LayoutId::BoxCursorBounds};         // UEndVirtualScrollBox::CursorBoundsExtension (FMargin)
constexpr LayoutOffset kEquipListBg{LayoutId::EquipListBg};   // UEquipList_C::Bg (turn 4: could the item list grow into the room?)
constexpr LayoutOffset kEquipListBg2{LayoutId::EquipListBg2}; // UEquipList_C::ListBg2
constexpr int kMaxParents = 6;

void LogWidget(const char* what, const void* widget)
{
    void* slot = ReadPtr(widget, L::kWidgetSlot);
    AnchorData a{};
    Vec2 t{}, scale{};
    uint8_t vis = 0xff, clip = 0xff, auto_size = 0xff;
    float opacity = -1.0f;
    ReadBytes(slot, L::kSlotLayout, &a, sizeof a);
    ReadBytes(widget, L::kWidgetTranslation, &t, sizeof t);
    ReadBytes(widget, L::kWidgetRenderScale, &scale, sizeof scale);
    ReadBytes(widget, L::kWidgetRenderOpacity, &opacity, sizeof opacity);
    ReadU8(widget, L::kWidgetVisibility, &vis);
    ReadU8(widget, L::kWidgetClipping, &clip);
    ReadU8(slot, L::kSlotAutoSize, &auto_size);
    Log("probe %s: widget %p class %p vis %u opacity %.2f clip %u translation (%.1f, %.1f) scale (%.3f, %.3f); slot %p "
        "class %p parent %p auto %u; offsets (%.1f, %.1f, %.1f, %.1f) anchors (%.2f, %.2f)-(%.2f, %.2f) alignment "
        "(%.2f, %.2f)",
        what, widget, ReadPtr(widget, L::kObjectClass), vis, opacity, clip, t.x, t.y, scale.x, scale.y, slot,
        ReadPtr(slot, L::kObjectClass), ReadPtr(slot, L::kSlotParent), auto_size, a.left, a.top, a.right, a.bottom,
        a.min.x, a.min.y, a.max.x, a.max.y, a.alignment.x, a.alignment.y);
    Geometry g{};
    if (widget && Game().cached_geometry(const_cast<void*>(widget), &g))
        Log("probe %s: drawn at (%.1f, %.1f) px, size (%.1f, %.1f) at scale (%.3f, %.3f); layout scale %.3f", what,
            g.translation.x, g.translation.y, g.size.x, g.size.y, g.matrix[0], g.matrix[3], g.scale);
}

void LogIndexed(const char* format, int i, const void* widget)
{
    char what[64];
    wsprintfA(what, format, i);
    LogWidget(what, widget);
}

void LogStatCell(int i, void* cell)
{
    void* value = ReadPtr(cell, L::kStatCellValue);
    LogIndexed("Attributes cell %d", i, cell);
    LogIndexed("Attributes cell %d icon", i, ReadPtr(cell, L::kStatCellIcon));
    LogIndexed("Attributes cell %d title", i, ReadPtr(cell, L::kStatCellTitle));
    LogIndexed("Attributes cell %d value", i, value);
    LogIndexed("Attributes cell %d value's panel", i, ReadPtr(ReadPtr(value, L::kWidgetSlot), L::kSlotParent));
    LogIndexed("Attributes cell %d difference", i, ReadPtr(cell, L::kStatCellDifference));
}

// A scroll box's counts and the margins it builds, culls and clips its cells by (turn 3: the category box's rows).
void LogBox(const char* what, const void* box)
{
    int32_t count = -1, desired = -1;
    Margin pad{}, clip_pad{}, cursor{}, culling{};
    ReadI32(box, L::kBoxItemCount, &count);
    ReadI32(box, L::kBoxDesiredCount, &desired);
    ReadBytes(box, L::kBoxSlotPadding, &pad, sizeof pad);
    ReadBytes(box, kBoxClippingPadding, &clip_pad, sizeof clip_pad);
    ReadBytes(box, kBoxCursorBounds, &cursor, sizeof cursor);
    ReadBytes(box, L::kBoxCulling, &culling, sizeof culling);
    Log("probe %s: items %d, desired %d, padding (%.1f, %.1f, %.1f, %.1f), clipping padding (%.1f, %.1f, %.1f, %.1f), "
        "cursor bounds (%.1f, %.1f, %.1f, %.1f), culling (%.1f, %.1f, %.1f, %.1f)", what, count, desired, pad.left,
        pad.top, pad.right, pad.bottom, clip_pad.left, clip_pad.top, clip_pad.right, clip_pad.bottom, cursor.left,
        cursor.top, cursor.right, cursor.bottom, culling.left, culling.top, culling.right, culling.bottom);
}

// A widget's panels up to its user widget's root: where the game's fade of the categories' content runs (turn 3: every
// widget of the column logged opacity 1.00 through it, so the fade is on an ancestor or in the paint).
void LogParents(const char* what, const void* widget)
{
    char text[96];
    for (int depth = 1; depth <= kMaxParents; ++depth) {
        widget = ReadPtr(ReadPtr(widget, L::kWidgetSlot), L::kSlotParent);
        if (!widget) return;
        wsprintfA(text, "%s parent %d", what, depth);
        LogWidget(text, widget);
    }
}

void LogLeft(void* window)
{
    const struct { const char* what; uint32_t offset; } fields[] = {
        {"Materia title (ListTitle_MateriaList)", L::kEquipMateriaTitle},
        {"Materia title text (Txt_ListTitle_Category_1)", L::kWindowMateriaTitleText},
        {"Materia block (Materia_List_All)", L::kWindowMateriaBlock},
        {"Materia background (Bg_MateriaList)", L::kEquipBgMateria},
        {"Materia sockets (MateriaSet_All)", kEquipMateriaSet},
        {"Line1", kEquipLine1},
        {"Line2", kEquipLine2},
        {"Attributes title (ListTitle_Status)", L::kEquipStatusTitle},
        {"Attributes title text (Txt_ListTitle_Status)", L::kEquipStatusTitleText},
        {"Attributes (StatusList)", L::kWindowStatusList},
        {"window Attributes box (Bg)", L::kEquipBg},
        {"category list (Equip_CategoryList)", L::kWindowCategoryList},
        {"member list (MemberList)", L::kWindowMemberList},
        {"member title (CategoryTitle_Member)", L::kWindowMemberTitle},
    };
    uint8_t state = 0xff;
    ReadU8(window, L::kWindowState, &state);
    Log("probe left column: window state %u", state);
    for (const auto& f : fields) LogWidget(f.what, ReadPtr(window, f.offset));
    void* category_box = ReadPtr(ReadPtr(window, L::kWindowCategoryList), L::kListBox);
    void* item_box = ReadPtr(ReadPtr(window, L::kWindowEquipList), L::kEquipListBox);
    LogWidget("category box", category_box);
    LogBox("category box", category_box);
    LogWidget("item list box", item_box);
    LogBox("item list box", item_box);
    void* equip_list = ReadPtr(window, L::kWindowEquipList);
    LogWidget("item list (EquipList)", equip_list);
    LogWidget("item list background (Bg)", ReadPtr(equip_list, kEquipListBg));
    LogWidget("item list background (ListBg2)", ReadPtr(equip_list, kEquipListBg2));
    LogParents("Materia block", ReadPtr(window, L::kWindowMateriaBlock));
    LogParents("Attributes", ReadPtr(window, L::kWindowStatusList));
    for (int k = 0; k < 10; ++k)
        LogIndexed("window ruler line %d", k + 1, ReadPtr(window, L::kEquipLines + 8u * uint32_t(k)));
    void* status = ReadPtr(window, L::kWindowStatusList);
    void* box = ReadPtr(status, L::kStatusBox);
    LogWidget("Attributes box", box);
    LogWidget("Attributes box's panel", ReadPtr(ReadPtr(box, L::kWidgetSlot), L::kSlotParent));
    LogWidget("Attributes background (Bg)", ReadPtr(status, L::kStatusBg));
    LogBox("Attributes box", box);
    for (int k = 0; k < 10; ++k)
        LogIndexed("Attributes line %d", k + 1, ReadPtr(status, L::kStatusLines + 8u * uint32_t(k)));
    for (int i = 0; i < 10; ++i) {
        void* cell = Game().child_at(box, i);
        if (i <= 1 || i >= 8) {
            LogStatCell(i, cell);     // the corners of the two columns
        } else {
            LogIndexed("Attributes cell %d", i, cell);
        }
    }
}

void LogChain(void* window)
{
    void* list = ReadPtr(window, L::kWindowChain);
    LogWidget("chain (MemberEquipList)", list);
    for (int k = 0; k < L::kChainVanillaEntries; ++k) {
        void* entry = ReadPtr(list, L::kChainEntries + 8u * uint32_t(k));
        LogIndexed("chain entry %d", k + 1, entry);
        void* materia = ReadPtr(entry, L::kEntryMateria);
        void* box = ReadPtr(materia, L::kMateriaBox);
        int32_t sockets = -1;
        ReadI32(box, L::kBoxItemCount, &sockets);
        Log("probe chain entry %d: sockets box %p items %d, first socket cell %p", k + 1, box, sockets, Game().child_at(box, 0));
        LogWidget("  its sockets (Materia_ListNew2)", materia);
        LogWidget("  its Ability line", ReadPtr(entry, L::kEntryAbility));
    }
    void* panel = ReadPtr(ReadPtr(ReadPtr(list, L::kChainEntries + 16), L::kWidgetSlot), L::kSlotParent);
    struct { void** data; int32_t num, max; } slots{};
    ReadBytes(panel, L::kPanelSlots, &slots, sizeof slots);
    Log("probe chain canvas %p class %p: %d children", panel, ReadPtr(panel, L::kObjectClass), slots.num);
    for (int32_t i = 0; i < slots.num && i < 64; ++i)
        LogIndexed("chain canvas child %d", i, ReadPtr(ReadPtr(slots.data, 8u * uint32_t(i)), L::kSlotContent));
}

}  // namespace

void ProbeScreen(void* window, int32_t member, bool arranged)
{
    static void* last_window = nullptr;
    static int32_t last_member = -1;
    static bool last_arranged = false, settled = true;
    static ULONGLONG changed_at = 0;
    const ULONGLONG now = GetTickCount64();
    if (window != last_window) {
        Log("probe: window %p class %p, member %d (the left column as the game has it)", window,
            ReadPtr(window, L::kObjectClass), member);
        LogLeft(window);
        last_arranged = arranged;
        settled = true;
    } else if (arranged != last_arranged) {
        last_arranged = arranged;
        settled = false;
        changed_at = now;
    } else if (!settled && now - changed_at >= kSettleMs) {
        settled = true;
        Log("probe: the left column %s, as drawn", arranged ? "rearranged" : "back as the game has it");
        LogLeft(window);
    }
    if (window == last_window && member == last_member) return;
    // every member once: the chain's spacing may follow the gear (in-game check C2)
    last_window = window;
    last_member = member;
    LogChain(window);
}

}  // namespace rui
#endif
