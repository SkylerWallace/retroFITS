// Dev probe (built only with RUI_DEV_PROBE, into the in-game test client G): logs, once per window, the layout facts
// the 1.2 left column and gear chain rely on, read from the running game. Read only, except one measure call that the
// left column makes anyway. tests/game_client/PROBES.md says what each line answers.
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

void LogWidget(const char* what, const void* widget)
{
    void* slot = ReadPtr(widget, L::kWidgetSlot);
    AnchorData a{};
    Vec2 t{};
    uint8_t vis = 0xff, auto_size = 0xff;
    int32_t z = -1;
    ReadBytes(slot, L::kSlotLayout, &a, sizeof a);
    ReadBytes(widget, L::kWidgetTranslation, &t, sizeof t);
    ReadU8(widget, L::kWidgetVisibility, &vis);
    ReadU8(slot, L::kSlotAutoSize, &auto_size);
    ReadI32(slot, L::kSlotAutoSize + 4, &z);
    Log("probe %s: widget %p class %p vis %u translation (%.1f, %.1f); slot %p class %p parent %p auto %u z %d; offsets "
        "(%.1f, %.1f, %.1f, %.1f) anchors (%.2f, %.2f)-(%.2f, %.2f) alignment (%.2f, %.2f)",
        what, widget, ReadPtr(widget, L::kObjectClass), vis, t.x, t.y, slot, ReadPtr(slot, L::kObjectClass),
        ReadPtr(slot, L::kSlotParent), auto_size, z, a.left, a.top, a.right, a.bottom, a.min.x, a.min.y, a.max.x, a.max.y,
        a.alignment.x, a.alignment.y);
}

void LogLeft(void* window)
{
    const struct { const char* what; uint32_t offset; } fields[] = {
        {"Materia title (ListTitle_MateriaList)", L::kEquipMateriaTitle},
        {"Materia title text (Txt_ListTitle_Category_1)", L::kWindowMateriaTitleText},
        {"Materia block (Materia_List_All)", L::kWindowMateriaBlock},
        {"Attributes title (ListTitle_Status)", L::kEquipStatusTitle},
        {"Attributes title text (Txt_ListTitle_Status)", L::kEquipStatusTitleText},
        {"Attributes (StatusList)", L::kWindowStatusList},
        {"category list (Equip_CategoryList)", L::kWindowCategoryList},
    };
    for (const auto& f : fields) LogWidget(f.what, ReadPtr(window, f.offset));
    void* list = ReadPtr(window, L::kWindowCategoryList);
    LogWidget("category box", ReadPtr(list, L::kListBox));
    void* status = ReadPtr(window, L::kWindowStatusList);
    void* box = ReadPtr(status, L::kStatusBox);
    LogWidget("Attributes box", box);
    LogWidget("Attributes background (Bg)", ReadPtr(status, L::kStatusBg));
    int32_t count = -1, desired = -1;
    Margin pad{};
    Vec2 size{};
    ReadI32(box, L::kBoxItemCount, &count);
    ReadI32(box, L::kBoxDesiredCount, &desired);
    ReadBytes(box, L::kBoxSlotPadding, &pad, sizeof pad);
    const bool measured = Game().measure_status(status, 0, &size);
    Log("probe Attributes box: items %d, desired %d, padding (%.1f, %.1f, %.1f, %.1f), measure %s (%.1f, %.1f)", count,
        desired, pad.left, pad.top, pad.right, pad.bottom, measured ? "ok" : "FAILED", size.x, size.y);
    for (int i = 0; i < 10; ++i) {
        char what[48];
        wsprintfA(what, "Attributes line %d", i + 1);
        LogWidget(what, ReadPtr(status, L::kStatusLines + 8u * uint32_t(i)));
        void* cell = Game().child_at(box, i);
        wsprintfA(what, "Attributes cell %d", i);
        LogWidget(what, cell);
        wsprintfA(what, "Attributes cell %d value", i);
        LogWidget(what, ReadPtr(cell, L::kStatCellValue));
    }
}

void LogChain(void* window)
{
    void* list = ReadPtr(window, L::kWindowChain);
    LogWidget("chain (MemberEquipList)", list);
    for (int k = 0; k < L::kChainVanillaEntries; ++k) {
        char what[32];
        wsprintfA(what, "chain entry %d", k + 1);
        void* entry = ReadPtr(list, L::kChainEntries + 8u * uint32_t(k));
        LogWidget(what, entry);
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
    for (int32_t i = 0; i < slots.num && i < 64; ++i) {
        char what[32];
        wsprintfA(what, "chain canvas child %d", i);
        LogWidget(what, ReadPtr(ReadPtr(slots.data, 8u * uint32_t(i)), L::kSlotContent));
    }
}

}  // namespace

void ProbeScreen(void* window, int32_t member)
{
    static void* last_window = nullptr;
    static int32_t last_member = -1;
    if (window == last_window && member == last_member) return;
    // every member once: the chain's spacing may follow the gear (in-game check C2)
    const bool first = window != last_window;
    last_window = window;
    last_member = member;
    Log("probe: window %p class %p, member %d", window, ReadPtr(window, L::kObjectClass), member);
    if (first) LogLeft(window);
    LogChain(window);
}

}  // namespace rui
#endif
