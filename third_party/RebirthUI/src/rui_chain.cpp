// The gear chain's framework entries (rui_chain.h).
//
// - The entries are the game's own: each is a new widget of the class of the game's third entry (the accessory,
//   UMemberEquipList_Cell_C), made with UWidgetBlueprintLibrary::Create and added to the canvas the game's entries
//   sit in (AddChildToCanvas), with the third entry's slot layout. Its fonts, icon image sets, socket cells and
//   animations are that class's. The framework sets its title, its icon image set, its sockets, and hides its Ability
//   line.
// - The curve: the circle through the three game entries' positions (slot position plus render translation). The
//   framework's entries follow the furthest entry already on it (the game's third, or one another mod added itself:
//   a visible widget of the entry class in the same canvas that isn't the game's or the framework's), one step apart,
//   the step being the game's own from its second entry to its third.
// - An entry is repainted when its row, the member or the row's record changes, and moved only when its spot does.
//   Entries no row needs for this member are collapsed, not removed: the canvas keeps them for the window's life.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <math.h>
#include <string.h>
#include "rui_chain.h"
#include "rui_game.h"
#include "rui_internal.h"
#include "rui_rows.h"
#include "rui_screen.h"

namespace rui {
namespace {

namespace L = layout;

// A row's entry for one member, copied out of the registry.
struct Wanted {
    uint32_t handle;
    int32_t order;
    long seq;
    char id[64];
    ChainMemberRecord entry;
};

int CollectWanted(Registry* r, int32_t member, Wanted* out)
{
    int n = 0;
    LockRegistry(r);
    for (const RowRecord& row : r->rows) {
        const ChainRecord* chain = row.used ? row.chain : nullptr;
        if (!chain || chain->magic != kChainMagic || !chain->members[member].used) continue;
        Wanted& w = out[n++];
        w.handle = row.handle;
        w.order = row.order;
        w.seq = chain->seq;
        memcpy(w.id, row.id, sizeof w.id);
        w.entry = chain->members[member];
    }
    UnlockRegistry(r);
    for (int a = 1; a < n; ++a)                 // the rows' order (MapCells): order, then id
        for (int b = a; b > 0 && RowAfter(out[b - 1].order, out[b - 1].id, out[b].order, out[b].id); --b) {
            Wanted t = out[b];
            out[b] = out[b - 1];
            out[b - 1] = t;
        }
    return n;
}

bool Layout(const void* slot, AnchorData* out) { return ReadBytes(slot, L::kSlotLayout, out, sizeof *out); }

// Where an entry shows: its slot position plus its render translation.
bool Position(const void* widget, Vec2* out)
{
    AnchorData a;
    Vec2 t{};
    if (!Layout(ReadPtr(widget, L::kWidgetSlot), &a) || !ReadBytes(widget, L::kWidgetTranslation, &t, sizeof t)) return false;
    *out = {a.left + t.x, a.top + t.y};
    return true;
}

bool Visible(const void* widget)
{
    uint8_t v = VisCollapsed;
    return ReadU8(widget, L::kWidgetVisibility, &v) && v != VisCollapsed && v != VisHidden;
}

struct Curve {
    void* game[L::kChainVanillaEntries];
    void* entry_class;
    void* panel;
    AnchorData third;          // the game's third entry's slot layout: the framework's entries copy it
    Arc arc;
    float second, third_at;    // the game's second and third entries along the curve
};

// The game's three entries, their canvas and their curve; false when the chain isn't as the header dump has it.
bool ReadCurve(void* list, Curve* c)
{
    Vec2 p[L::kChainVanillaEntries];
    for (int k = 0; k < L::kChainVanillaEntries; ++k) {
        c->game[k] = ReadPtr(list, L::kChainEntries + 8u * uint32_t(k));
        if (!Position(c->game[k], &p[k])) return false;
    }
    c->entry_class = ReadPtr(c->game[2], L::kObjectClass);
    void* slot = ReadPtr(c->game[2], L::kWidgetSlot);
    c->panel = ReadPtr(slot, L::kSlotParent);
    if (!c->entry_class || !c->panel || !Layout(slot, &c->third)) return false;
    for (void* g : c->game)
        if (ReadPtr(g, L::kObjectClass) != c->entry_class || ReadPtr(ReadPtr(g, L::kWidgetSlot), L::kSlotParent) != c->panel)
            return false;
    c->arc = FitArc(p[0], p[1], p[2]);
    c->second = ArcParam(c->arc, p[1]);
    c->third_at = ArcParam(c->arc, p[2]);
    return c->third_at > c->second;
}

bool Ours(const ChainState* st, const void* widget)
{
    for (int i = 0; i < st->made; ++i)
        if (st->entries[i].widget == widget) return true;
    return false;
}

// The furthest entry on the curve: the game's third, or a visible entry another mod added to the same canvas.
float LastOnCurve(const ChainState* st, const Curve& c)
{
    float last = c.third_at;
    struct { void** data; int32_t num, max; } slots{};
    if (!ReadBytes(c.panel, L::kPanelSlots, &slots, sizeof slots) || slots.num < 0 || slots.num > 256) return last;
    for (int32_t i = 0; i < slots.num; ++i) {
        void* widget = ReadPtr(ReadPtr(slots.data, 8u * uint32_t(i)), L::kSlotContent);
        if (!widget || ReadPtr(widget, L::kObjectClass) != c.entry_class || Ours(st, widget) || !Visible(widget)) continue;
        if (widget == c.game[0] || widget == c.game[1] || widget == c.game[2]) continue;
        Vec2 p;
        if (!Position(widget, &p)) continue;
        const float at = ArcParam(c.arc, p);
        if (at > last) last = at;
    }
    return last;
}

void PaintSockets(void* materia, const ChainMemberRecord& e)
{
    const GameOps& g = Game();
    if (!materia) return;
    if (e.socket_count == 0) {
        g.set_visibility(materia, VisCollapsed);
        return;
    }
    g.set_visibility(materia, VisSelfHitTestInvisible);
    if (void* summon = ReadPtr(materia, L::kMateriaSummon)) g.set_visibility(summon, VisCollapsed);
    void* box = ReadPtr(materia, L::kMateriaBox);
    if (!box || !g.set_item_count(box, e.socket_count)) return;
    g.refresh_items(box);
    for (int k = 0; k < e.socket_count; ++k) {
        void* cell = g.child_at(box, k);
        if (!cell) continue;
        const ChainIcon& held = e.sockets[k];
        ShowIconImage(ReadPtr(cell, L::kSocketIcon), held.kind == RUI_ICON_IMAGE_SET ? held.name : nullptr, held.index);
        // A linked pair's line belongs to its first socket.
        const bool linked = k % 2 == 0 && k + 1 < e.socket_count && ((e.linked >> (k / 2)) & 1u);
        if (void* line = ReadPtr(cell, L::kSocketLine)) g.set_visibility(line, linked ? VisHitTestInvisible : VisCollapsed);
    }
}

void Paint(void* widget, const ChainMemberRecord& e)
{
    const GameOps& g = Game();
    if (void* title = ReadPtr(widget, L::kEntryTitle)) g.set_text(title, e.text);
    ShowIconImage(ReadPtr(widget, L::kEntryIcon), e.icon.name, e.icon.index);
    if (void* ability = ReadPtr(widget, L::kEntryAbility)) g.set_visibility(ability, VisCollapsed);
    PaintSockets(ReadPtr(widget, L::kEntryMateria), e);
}

// The i-th framework entry, made now if it doesn't exist yet.
ChainEntryState* Entry(ChainState* st, const Curve& c, void* window, int i)
{
    if (i < st->made) return &st->entries[i];
    if (i != st->made || i >= kMaxRows) return nullptr;
    const GameOps& g = Game();
    void* widget = g.create_widget(window, c.entry_class);
    void* slot = widget ? g.add_to_canvas(c.panel, widget) : nullptr;
    if (!slot) {
        Log("chain: a new entry couldn't be %s; the framework's chain entries are off for this window",
            widget ? "added to the chain's canvas" : "made");
        if (widget) g.set_visibility(widget, VisCollapsed);
        st->refused = 1;
        return nullptr;
    }
    ChainEntryState& e = st->entries[st->made++];
    memset(&e, 0, sizeof e);
    e.widget = widget;
    e.slot = slot;
    e.member = -1;
    e.spot = {NAN, NAN};
    return &e;
}

void Place(ChainEntryState* e, const Curve& c, Vec2 spot)
{
    if (fabsf(spot.x - e->spot.x) < 0.5f && fabsf(spot.y - e->spot.y) < 0.5f) return;
    AnchorData want = c.third;
    want.left = spot.x;
    want.top = spot.y;
    if (Game().set_layout(e->slot, want)) e->spot = spot;
}

}  // namespace

void ChainUpdate(Registry* r, ChainState* st, void* window)
{
    void* list = ReadPtr(window, L::kWindowChain);
    if (!list) return;
    if (list != st->list) {             // a new window's chain: the entries made for the last one aren't in it
        memset(st, 0, sizeof *st);
        st->list = list;
    }
    if (st->refused) return;
    const int32_t member = WindowMember(window);
    static Wanted wanted[kMaxRows];     // game thread only
    const int n = CollectWanted(r, member, wanted);
    if (n == 0 && st->made == 0) return;
    Curve c{};
    if (!ReadCurve(list, &c)) {
        Log("chain: the game's three entries aren't one class in one canvas on a curve; no framework entries for this window");
        st->refused = 1;
        return;
    }
    const float last = LastOnCurve(st, c);
    for (int i = 0; i < n; ++i) {
        ChainEntryState* e = Entry(st, c, window, i);
        if (!e) return;
        Place(e, c, ChainSpot(c.arc, c.second, c.third_at, last, i));
        if (e->shown && e->handle == wanted[i].handle && e->member == member && e->seq == wanted[i].seq) continue;
        Paint(e->widget, wanted[i].entry);
        if (!e->shown) Game().set_visibility(e->widget, VisSelfHitTestInvisible);
        e->handle = wanted[i].handle;
        e->member = member;
        e->seq = wanted[i].seq;
        e->shown = 1;
    }
    for (int i = n; i < st->made; ++i) {
        ChainEntryState& e = st->entries[i];
        if (!e.shown) continue;
        Game().set_visibility(e.widget, VisCollapsed);
        e.shown = 0;
        e.handle = 0;
    }
}

}  // namespace rui
