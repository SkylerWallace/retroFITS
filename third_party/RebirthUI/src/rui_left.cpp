// The left column rearranged for a long category list (rui_left.h).
//
// - Measures, not constants: the Attributes panel (UStatusList_C) has ten evenly spaced lines; their width is the
//   ruled width the two columns split (turn 1: 460 wide at x 20). Its stat rows are drawn on the window's own ruler
//   (UEquip_C::Line_1..10), not on the panel's lines: turn 2 drew the cells 35 apart where the panel's (undrawn) lines
//   are 32 apart, which put the right column 2 px below the left. So a stat row is the window ruler's pitch, in the
//   panel's units through the scale the panel is drawn at (the cached geometry, else the render scales on the way),
//   and the room freed is five of the window ruler's rows.
// - Two columns: each stat cell moves as a whole by render translation (row-major: Attack | Magic Attack, ...). Each
//   column keeps the game's icon margin inside its edges; the right one, which has the long labels, starts two margins
//   before the middle (StatColumnShift). Each line's label, value and difference are fitted into its column
//   (FitStatLine): the line ends a margin in from the column's edge, the label stays at the game's size, and numbers
//   too long for what is left (a comparison's "411 (-13)" beside "Magic Attack") shrink on their own row rather than
//   run over the next column's icon (turn 2) or shrink the label with them (turn 3). The texts are measured (ForceLayoutPrepass, GetDesiredSize) only when the game
//   has written new ones. The cells reach past the list's right edge, so the list's own clipping is off meanwhile.
// - The five rows that frees go to the category list: the Materia block (header bar, title, sockets, its dark
//   background) and the Attributes (header bar, title, panel) move down through their canvas slots; the panel's
//   background and the window's ruled box lose those five rows at the top of what they cover, and the separators
//   below the last row hide. Playtime and gil stay put. A list that scrolls is sized to the rows it shows, at the item
//   list's width, and culls the rows outside them (turn 2: the auto-sized box ran 623 wide, a scrolled row showed
//   through the header bar and half of the 7th row below the list).
// - The stage follows the way the window goes (StageOf; turn 4's vanilla log): 1 and 2 are the member list, 3 the
//   way into the categories, 4 the categories; leaving 4 after a category press the game took is an item list until 4
//   again (the categories still show until the game fades it in, at its third state), and any other way off 4 is the
//   member list (Back: 4 -> 5 -> 2). States seen at the item list's own hooks are an item list's too. Each slot change
//   is a SetLayout to a layout worked out once from the game's own; putting things back is the same call with the
//   game's layout.
// - What a player sees through the game's fades: the categories' content (the list and the Materia block) fades and
//   slides with the screen, the Attributes don't. So the Attributes move inside a dip of their own opacity, out and back
//   in, from the game's fade (the window's tick gives the frames; without it they move at once). The Materia block
//   stays moved on every stage (the member list collapses it, an item list hides it) and its canvas shows it only while
//   the Attributes are rearranged under it, at the dip's opacity: turn 4 had it over the game's one-column Attributes
//   for the length of each fade.
// - An item list keeps the game's Attributes, one column right under the list (turn 1 vanilla a1-05; turn 3 left a
//   gap there): the Attributes dip as the game swaps the categories for the item list and back.
// - The game's Set Materia screen (R on the categories: states 9-19, rui_screen.h) shows its own Materia panel over
//   the game's Attributes. 1.2.6 took it for the member list and left the panel moved down and its canvas at 0: the
//   owner saw no panel there (2026-12-05). There the Materia block goes back to the game's place inside the Attributes'
//   dip and shows at the dip's opacity, then fully; on the way back to the categories it fades out with the game's
//   column and moves down with the Attributes at the dip's middle, as it does everywhere else.
// - The roomy category list's rows past the game's three sit where Set Materia lays the Materia block out (the sockets2
//   turn: its header over the lower half of the fourth row). They fade out with the dip that carries the block there,
//   show none of themselves while it is there, and fade back in with the dip that brings it down (LeftLowerRows; the
//   screen applies it to their cells), so the column there is the game's: three rows, then the Materia block.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "rui_left.h"
#include "rui_game.h"
#include "rui_internal.h"
#include "rui_screen.h"

namespace rui {
namespace {

namespace L = layout;

constexpr int kRulerLines = kStatRows;   // one separator under each stat row: the panel's and the window's
constexpr int kMaxDepth = 6;             // panels between a widget and the user widget's root

// The widgets that move down with the Attributes, as fields of the window (UEndEquipWindow, or its blueprint UEquip_C).
// The last is optional: the Materia block's dark background, when it has a canvas slot.
constexpr LayoutOffset kMovedWidgets[] = {
    L::kEquipMateriaTitle, L::kWindowMateriaTitleText, L::kWindowMateriaBlock,    // Materia
    L::kEquipStatusTitle, L::kEquipStatusTitleText, L::kWindowStatusList,         // Attributes
    L::kEquipBgMateria,
};
constexpr uint8_t kMovedGroups[] = {GroupMateria, GroupMateria, GroupMateria, GroupAttributes, GroupAttributes,
                                    GroupAttributes, GroupMateria};
// The Attributes' widgets the dip fades (the window's ruler lines follow, kEquipLines).
constexpr LayoutOffset kFadedFields[] = {L::kEquipStatusTitle, L::kEquipStatusTitleText, L::kWindowStatusList, L::kEquipBg};

// The game's fades (turn 4 at 30 fps, the window's states from its vanilla log): A on a member cross-fades the member
// list into the categories from the key (state 3, ~0.25 s; a1-d t 188.89-189.03), Back the categories into the member
// list (state 5, ~0.2 s; a1-b t 182.75-182.85), and an item list swaps with the categories in its third state (22 of
// 20, 21, 22, 23: the categories stay as they are for the first ~0.67 s; a0-V6 t 147.82-148.06, a1-c t 160.92) and
// from the key that closes it (24; a1-a t 176.74-176.84). Each dip starts with the fade and lasts 0.2 s.
constexpr float kDipLength = 0.2f;
constexpr uint8_t kItemFadeStep = 3;     // the item list's state that fades it in, counted from the categories
constexpr int kSettleTicks = 30;         // about a second: the list sets its cells up as it draws them
constexpr int kPressTicks = 10;          // a category press that left the categories in for this long opened nothing
constexpr int kMovedRequired = int(sizeof kMovedWidgets / sizeof kMovedWidgets[0]) - 1;

void* SlotOf(const void* widget) { return ReadPtr(widget, L::kWidgetSlot); }
void* ParentOf(const void* widget) { return ReadPtr(SlotOf(widget), L::kSlotParent); }
bool LayoutOf(const void* slot, AnchorData* a) { return ReadBytes(slot, L::kSlotLayout, a, sizeof *a); }
bool StretchedX(const AnchorData& a) { return a.min.x != a.max.x; }
void* StatusList(void* window) { return ReadPtr(window, L::kWindowStatusList); }
void* StatusBox(void* window) { return ReadPtr(StatusList(window), L::kStatusBox); }

bool Shown(const void* widget)
{
    uint8_t vis = VisCollapsed;
    return ReadU8(widget, L::kWidgetVisibility, &vis) && vis != VisCollapsed && vis != VisHidden;
}

// A text block with something written in it (its FString holds more than the terminator). Turn 3: an empty
// difference showed with a width of 1.0, logged as a comparison at every stage change.
bool HasText(const void* text)
{
    int32_t num = 0;
    return ReadI32(text, L::kTextString + 8, &num) && num > 1;
}

// A fixed-size slot (not auto-sized, not stretched): the size is in its offsets.
bool FixedSlot(const void* slot, AnchorData* a)
{
    uint8_t auto_size = 1;
    return slot && LayoutOf(slot, a) && ReadU8(slot, L::kSlotAutoSize, &auto_size) && !auto_size && !StretchedX(*a) &&
           !StretchedY(*a);
}

// The left edge of a widget in the root of the user widget it belongs to: its slots' left edges summed up the tree,
// with the render translations of the panels on the way (the widget's own is the framework's to set). Every slot on
// the way must be anchored at its parent's left and place its left edge itself (not auto-sized unless left-aligned).
bool LeftInRoot(const void* widget, float* x)
{
    *x = 0.0f;
    for (int depth = 0; depth < kMaxDepth && widget; ++depth) {
        void* slot = SlotOf(widget);
        if (!slot) return depth > 0;    // the root
        AnchorData a;
        uint8_t auto_size = 1;
        if (!LayoutOf(slot, &a) || !ReadU8(slot, L::kSlotAutoSize, &auto_size) || StretchedX(a) || a.min.x != 0.0f ||
            (auto_size && a.alignment.x != 0.0f))
            return false;
        *x += a.left - a.alignment.x * a.right;
        if (depth > 0) {
            Vec2 t{};
            ReadBytes(widget, L::kWidgetTranslation, &t, sizeof t);
            *x += t.x;
        }
        widget = ReadPtr(slot, L::kSlotParent);
    }
    return false;
}

// Ten lines in one canvas, evenly spaced and the same width: their pitch, left edge and width, in that canvas's units.
struct Ruler {
    float pitch, left, width;
    void* parent;
};

bool ReadRuler(void* const* lines, Ruler* out)
{
    float tops[kRulerLines];
    AnchorData first{};
    for (int k = 0; k < kRulerLines; ++k) {
        void* slot = SlotOf(lines[k]);
        AnchorData a;
        if (!FixedSlot(slot, &a)) return false;
        if (k == 0) {
            first = a;
            out->parent = ReadPtr(slot, L::kSlotParent);
        } else if (ReadPtr(slot, L::kSlotParent) != out->parent || a.min.y != first.min.y || a.right != first.right) {
            return false;
        }
        tops[k] = a.top - a.alignment.y * a.bottom;
    }
    out->pitch = RulerPitch(tops, kRulerLines);
    out->left = first.left - first.alignment.x * first.right;
    out->width = first.right;
    return out->pitch > 0.0f && out->width > 0.0f && out->parent;
}

void PanelLines(void* status, void* lines[kRulerLines])
{
    for (int k = 0; k < kRulerLines; ++k) lines[k] = ReadPtr(status, L::kStatusLines + 8u * uint32_t(k));
}

void WindowLines(void* window, void* lines[kRulerLines])
{
    for (int k = 0; k < kRulerLines; ++k) lines[k] = ReadPtr(window, L::kEquipLines + 8u * uint32_t(k));
}

bool ScaleOk(float s) { return s > 0.5f && s < 2.0f; }

// The scale the Attributes panel is drawn at in the window's canvas, from what the game last drew: a line's vertical
// scale beside that of the Attributes title, which sits in the same canvas as the panel.
float ScaleFromGeometry(void* line, void* title)
{
    Geometry a{}, b{};
    if (!Game().cached_geometry(line, &a) || !Game().cached_geometry(title, &b)) return 0.0f;
    if (a.size.y <= 0.0f || b.size.y <= 0.0f || b.matrix[3] <= 0.0f) return 0.0f;   // not drawn yet
    return a.matrix[3] / b.matrix[3];
}

// The same from the render scales between a line's canvas and the window's: the panels up to the user widget's root,
// then the user widget (the root's outer is its widget tree, whose outer is the user widget).
float ScaleFromTransforms(void* line, void* status)
{
    float s = 1.0f;
    const void* widget = ParentOf(line);
    for (int depth = 0; depth < kMaxDepth && widget; ++depth) {
        Vec2 scale{};
        if (!ReadBytes(widget, L::kWidgetRenderScale, &scale, sizeof scale)) return 0.0f;
        s *= scale.y;
        if (!SlotOf(widget)) {
            if (ReadPtr(ReadPtr(widget, L::kObjectOuter), L::kObjectOuter) != status) return 0.0f;
            Vec2 own{};
            if (!ReadBytes(status, L::kWidgetRenderScale, &own, sizeof own)) return 0.0f;
            return s * own.y;
        }
        widget = ParentOf(widget);
    }
    return 0.0f;
}

SlotRecord* Record(LeftState* st, void* slot, uint8_t group)
{
    for (int i = 0; i < st->slot_count; ++i)
        if (st->slots[i].slot == slot) return &st->slots[i];
    if (!slot || st->slot_count == kLeftSlots) return nullptr;
    SlotRecord& rec = st->slots[st->slot_count];
    memset(&rec, 0, sizeof rec);
    rec.slot = slot;
    rec.group = group;
    if (!LayoutOf(slot, &rec.vanilla)) return nullptr;
    rec.moved = rec.vanilla;
    ++st->slot_count;
    return &rec;
}

bool SameLayout(void* slot, const AnchorData& want)
{
    AnchorData now;
    return LayoutOf(slot, &now) && memcmp(&now, &want, sizeof now) == 0;
}

// A group's slots to their vanilla or moved layouts. False when a call couldn't be made.
bool LayGroup(LeftState* st, uint8_t group, bool moved)
{
    bool ok = true;
    for (int i = 0; i < st->slot_count; ++i) {
        const SlotRecord& rec = st->slots[i];
        const AnchorData& want = moved ? rec.moved : rec.vanilla;
        if (rec.group == group && !SameLayout(rec.slot, want)) ok = Game().set_layout(rec.slot, want) && ok;
    }
    return ok;
}

void HideLines(LeftState* st, bool hide)
{
    for (int k = 0; k < kLeftLines; ++k)
        if (st->lines[k]) Game().set_visibility(st->lines[k], hide ? uint8_t(VisCollapsed) : st->line_vis[k]);
}

bool Translation(const void* widget, Vec2* out) { return ReadBytes(widget, L::kWidgetTranslation, out, sizeof *out); }

void MoveTo(void* widget, Vec2 want)
{
    Vec2 now;
    if (widget && Translation(widget, &now) && (now.x != want.x || now.y != want.y)) Game().set_translation(widget, want.x, want.y);
}

// ---- the Materia widgets' canvas ----
// Its opacity is the framework's lever over the Materia block (turn 4: the block, moved down, drew over the game's
// one-column Attributes for the length of a fade, and over the item list's for 0.67 s before it). The game animates
// the block itself (its translation slides 10 with each fade) and collapses the canvas on the member list, but leaves
// the canvas's opacity at 1, so the framework's share of it multiplies the game's own fade.

// The canvas holding the Materia bar, title and block, if the Attributes aren't in it; its own opacity recorded.
void RecordMateriaCanvas(LeftState* st, void* window)
{
    void* canvas = ParentOf(ReadPtr(window, L::kWindowMateriaBlock));
    const bool theirs = canvas && SlotOf(canvas) && ParentOf(ReadPtr(window, L::kEquipMateriaTitle)) == canvas &&
                        ParentOf(ReadPtr(window, L::kWindowMateriaTitleText)) == canvas &&
                        ParentOf(StatusList(window)) != canvas;
    st->materia_canvas = theirs ? canvas : nullptr;
    st->materia_opacity = 1.0f;
    st->materia_written = -1.0f;
    if (canvas) ReadBytes(canvas, L::kWidgetRenderOpacity, &st->materia_opacity, sizeof(float));
    int children = 0;
    while (theirs && children < 32 && Game().child_at(canvas, children)) ++children;
    if (theirs)
        Log("left column: the Materia widgets' canvas holds %d widgets, opacity %.2f: it fades the Materia block where it "
            "would cover the Attributes", children, st->materia_opacity);
    else
        Log("left column: the Materia widgets don't share a canvas of their own; the Materia block isn't faded");
}

// The Materia block at a share of the canvas's own opacity. Something else changing it is logged once: the game
// fights the share then.
void ShowMateria(LeftState* st, float share)
{
    void* canvas = st->materia_canvas;
    if (!canvas) return;
    const float want = st->materia_opacity * share;
    float now = want;
    ReadBytes(canvas, L::kWidgetRenderOpacity, &now, sizeof now);
    if (st->materia_written >= 0.0f && fabsf(now - st->materia_written) > 1e-3f && !st->materia_fought) {
        st->materia_fought = 1;
        Log("left column: the Materia canvas's opacity changed under the framework (%.2f, set %.2f)", now,
            st->materia_written);
    }
    if (now != want) Game().set_opacity(canvas, want);
    st->materia_written = want;
}

// A built cell's icon and value, from the cell's left edge (the list builds its cells as it draws them: turn 1 had
// cells 2-8 null at the refresh, so this waits for the first one).
bool ReadCell(LeftState* st, void* cell)
{
    void* value = ReadPtr(cell, L::kStatCellValue);
    AnchorData a;
    float icon_left = 0.0f, value_left = 0.0f;
    if (!LeftInRoot(ReadPtr(cell, L::kStatCellIcon), &icon_left) || !LeftInRoot(value, &value_left) ||
        !FixedSlot(SlotOf(value), &a)) {
        if (!st->cells_refused)
            Log("left column: a stat cell's icon or value isn't laid out at a fixed place; the stats stay in one column");
        st->cells_refused = 1;
        return false;
    }
    st->stats.icon_left = icon_left;
    st->stats.value_right = value_left + a.right;
    st->cells_read = 1;
    uint8_t justify_value = 0xff, justify_difference = 0xff;
    ReadU8(value, L::kTextJustification, &justify_value);
    ReadU8(ReadPtr(cell, L::kStatCellDifference), L::kTextJustification, &justify_difference);
    Log("left column: stat cell icon at %.1f, value ends at %.1f (justification %u, difference %u): column 1 starts "
        "at %.1f, lines end at %.1f and %.1f in their cells", icon_left, st->stats.value_right, justify_value,
        justify_difference, StatColumnShift(1, st->stats), StatValueEnd(0, st->stats), StatValueEnd(1, st->stats));
    return true;
}

// ---- each stat line fitted into its column ----

// A text's FString folded into an FNV-1a hash, up to its first 64 characters.
uint32_t HashText(const void* text, uint32_t h)
{
    struct { const wchar_t* data; int32_t num, max; } str{};
    wchar_t chars[64];
    if (!ReadBytes(text, L::kTextString, &str, sizeof str) || !str.data || str.num <= 0) return (h ^ 0xffu) * 16777619u;
    const int n = str.num < 64 ? str.num : 64;
    if (!ReadBytes(str.data, 0, chars, sizeof(wchar_t) * size_t(n))) return (h ^ 0xfeu) * 16777619u;
    for (int i = 0; i < n; ++i) h = (h ^ uint32_t(chars[i])) * 16777619u;
    return h;
}

enum { TextLabel = 0, TextValue = 1, TextDifference = 2, kLineTexts = 3 };

void LineTexts(void* cell, void* texts[kLineTexts])
{
    texts[TextLabel] = ReadPtr(cell, L::kStatCellTitle);
    texts[TextValue] = ReadPtr(cell, L::kStatCellValue);
    texts[TextDifference] = ReadPtr(cell, L::kStatCellDifference);
}

// What the game last wrote on a line: its texts and whether its difference shows (never 0).
uint32_t LineSignature(void* const texts[kLineTexts])
{
    uint32_t h = 2166136261u;
    for (int k = 0; k < kLineTexts; ++k) h = HashText(texts[k], h);
    return (h ^ (Shown(texts[TextDifference]) ? 1u : 2u)) | 1u;
}

// A text's span in its cell as the game just wrote it, or false when it can't be measured (not laid out at a fixed
// place, no desired size). A hidden or empty text has no width.
bool MeasureText(void* text, TextSpan* out)
{
    void* slot = SlotOf(text);
    AnchorData a;
    float left = 0.0f;
    uint8_t auto_size = 1, justification = 0;
    Vec2 desired{};
    if (!text || !LeftInRoot(text, &left) || !LayoutOf(slot, &a) || !ReadU8(slot, L::kSlotAutoSize, &auto_size) ||
        !Game().layout_prepass(text) || !Game().desired_size(text, &desired))
        return false;
    ReadU8(text, L::kTextJustification, &justification);
    *out = SpanOf(left, auto_size ? desired.x : a.right, Shown(text) && HasText(text) ? desired.x : 0.0f, justification);
    return true;
}

// A text's render scale, set about its pivot when it shrinks. At scale 1 the pivot changes nothing, so the game's
// isn't kept.
void ScaleText(void* text, float scale, float pivot)
{
    Vec2 now{1.0f, 1.0f};
    ReadBytes(text, L::kWidgetRenderScale, &now, sizeof now);
    if (now.x == scale && now.y == scale) return;
    if (scale != 1.0f) Game().set_render_pivot(text, pivot, 0.5f);
    Game().set_render_scale(text, scale, scale);
}

// A cell's line as the game lays it out: no shift, no scale, no longer fitted as any row.
void UnfitCell(LeftState* st, void* cell)
{
    void* texts[kLineTexts];
    LineTexts(cell, texts);
    for (void* text : texts) {
        MoveTo(text, {0.0f, 0.0f});
        if (text) ScaleText(text, 1.0f, 0.0f);
    }
    for (StatLine& line : st->fit)
        if (line.cell == cell) line = StatLine{};
}

// Line `index` fitted into its column, once per text the game writes: the label as the game has it, the numbers
// shrunk only when they don't fit after it. A line whose texts can't be measured keeps the game's size and ends at the
// column's edge, as the value's box says.
void FitLine(LeftState* st, int index, void* cell)
{
    StatLine& line = st->fit[index];
    void* texts[kLineTexts];
    LineTexts(cell, texts);
    const uint32_t signature = LineSignature(texts);
    if (line.cell == cell && line.signature == signature) return;
    line.cell = cell;
    line.signature = signature;
    const int column = index % kStatColumns;
    TextSpan spans[kLineTexts];
    bool measured = true;
    for (int k = 0; k < kLineTexts && measured; ++k) measured = MeasureText(texts[k], &spans[k]);
    if (!measured) {
        if (!st->fit_refused)
            Log("left column: stat line %d's texts can't be measured; its value ends at the column's edge, unscaled",
                index + 1);
        st->fit_refused = 1;
        const Vec2 shift = StatValueShift(column, st->stats);
        MoveTo(texts[TextLabel], {0.0f, 0.0f});
        MoveTo(texts[TextValue], shift);
        MoveTo(texts[TextDifference], shift);
        for (void* text : texts)
            if (text) ScaleText(text, 1.0f, 0.0f);
        line.scale = 1.0f;
        memset(line.widths, 0, sizeof line.widths);
        return;
    }
    const LineFit fit = FitStatLine(spans[TextLabel], spans[TextValue], spans[TextDifference],
                                    StatValueEnd(column, st->stats), StatGap(st->stats));
    const float x[kLineTexts] = {0.0f, fit.value_x, fit.difference_x};
    const float scale[kLineTexts] = {1.0f, fit.scale, fit.scale};
    const float pivot[kLineTexts] = {0.0f, fit.value_pivot, fit.difference_pivot};
    for (int k = 0; k < kLineTexts; ++k) {
        if (!texts[k]) continue;
        MoveTo(texts[k], {x[k], 0.0f});
        ScaleText(texts[k], scale[k], pivot[k]);
        line.widths[k] = spans[k].width;
    }
    line.scale = fit.scale;
}

// One line when the fitted lines change and a comparison shows, stops showing, or a line's numbers shrank: each such
// line's measured widths (label, value, difference, in the panel's units) and the numbers' scale.
void LogFits(LeftState* st)
{
    uint32_t all = 0;
    bool compare = false, scaled = false;
    for (int i = 0; i < kStatRows; ++i) {
        all = (all ^ st->fit[i].signature) * 16777619u;
        compare = compare || st->fit[i].widths[TextDifference] > 0.0f;
        scaled = scaled || (st->fit[i].cell && st->fit[i].scale < 1.0f);
    }
    if (all == st->fit_signature) return;
    st->fit_signature = all;
    if (!compare && !scaled && !st->comparison) return;
    char text[1024];
    int n = sprintf_s(text, "left column: comparison %s", compare ? "on" : "off");
    for (int i = 0; i < kStatRows && n < int(sizeof text) - 120; ++i) {
        const StatLine& line = st->fit[i];
        if (!line.cell || (line.widths[TextDifference] <= 0.0f && line.scale >= 1.0f)) continue;
        n += sprintf_s(text + n, sizeof text - size_t(n), "; line %d: label %.1f, value %.1f, difference %.1f, scale %.2f",
                       i + 1, line.widths[TextLabel], line.widths[TextValue], line.widths[TextDifference], line.scale);
    }
    Log("%s", text);
    st->comparison = compare ? 1 : 0;
}

int32_t StatCount(void* window)
{
    int32_t count = -1;
    ReadI32(StatusBox(window), L::kBoxItemCount, &count);
    return count;
}

// A cell's label, hashed, or false when it has none.
bool LabelOf(void* cell, uint32_t* out)
{
    void* title = ReadPtr(cell, L::kStatCellTitle);
    if (!HasText(title)) return false;
    *out = HashText(title, 2166136261u) | 1u;
    return true;
}

// The stat a cell shows (-1: not one of the ten). The list's own order says it (cell i, stat i) until View More first
// shows other items; after that the list reuses its cells in another order (turn 3: View More off put Spirit on
// Vitality's line and Luck on Spirit's until the window was left), so each stat is known by the label it was first
// seen with.
int RowOfCell(LeftState* st, void* cell, int index)
{
    uint32_t label = 0;
    if (!LabelOf(cell, &label)) return st->labels_frozen ? -1 : index;
    for (int k = 0; k < kStatRows; ++k)
        if (st->labels[k] == label) return k;
    if (st->labels_frozen || st->labels[index]) return -1;
    st->labels[index] = label;
    return index;
}

// The stat cells in two columns, their lines fitted, or back where the list puts them. "View More" fills the same
// list with other items: they stay where the list puts them.
void Columns(LeftState* st, void* window, bool want)
{
    void* box = StatusBox(window);
    if (!box) return;
    const GameOps& g = Game();
    if (st->cells_refused) want = false;
    for (int i = 0; i < kStatRows; ++i) {
        void* cell = g.child_at(box, i);
        if (!cell) continue;
        if (want && !st->cells_read && !ReadCell(st, cell)) want = false;
        const int row = want ? RowOfCell(st, cell, i) : -1;
        MoveTo(cell, row >= 0 ? StatCellShift(row, st->stats) : Vec2{0.0f, 0.0f});
        if (row >= 0) FitLine(st, row, cell);
        else UnfitCell(st, cell);
    }
    if (want && !st->box_unclipped) {
        uint8_t clipping = ClipInherit;
        ReadU8(box, L::kWidgetClipping, &clipping);
        st->box_clipping = clipping;
        st->box_unclipped = clipping == ClipInherit || g.set_clipping(box, ClipInherit);
    } else if (!want && st->box_unclipped) {
        if (st->box_clipping != ClipInherit) g.set_clipping(box, st->box_clipping);
        st->box_unclipped = 0;
    }
    st->columns = want ? 1 : 0;
    LogFits(st);
}

// A call couldn't be made: everything goes back and the window stays as the game has it; its next category refresh
// squeezes the rows.
void Refuse(LeftState* st, void* window)
{
    Log("left column: SetLayout couldn't be called on every slot; everything goes back and stays as the game has it");
    Columns(st, window, false);
    LayGroup(st, GroupMateria, false);
    LayGroup(st, GroupAttributes, false);
    HideLines(st, false);
    st->materia_applied = st->attrs_applied = st->at_home = 0;
    st->refused = 1;
    st->measured = 0;
}

void LayMateria(LeftState* st, void* window, bool on)
{
    if ((st->materia_applied != 0) == on) return;
    if (!LayGroup(st, GroupMateria, on) && on) return Refuse(st, window);
    st->materia_applied = on ? 1 : 0;
}

// The Attributes moved (their separators hidden, the stats in two columns) or as the game has them.
void LayAttributes(LeftState* st, void* window, bool on)
{
    if ((st->attrs_applied != 0) == on) return;
    if (!on) Columns(st, window, false);
    if (!LayGroup(st, GroupAttributes, on) && on) return Refuse(st, window);
    HideLines(st, on);
    st->attrs_applied = on ? 1 : 0;
    if (on) Columns(st, window, StatCount(window) == kStatRows);
}

uint8_t WindowState(const void* window)
{
    uint8_t state = 0xff;
    ReadU8(window, L::kWindowState, &state);
    return state;
}

// The stage the window's state and its way say: the categories (4, or 3 on the way in from the member list), Set
// Materia (its states, whichever way they came: the owner's 1.2.6 log has them only after R on the categories), an item
// list (the way a category press took, or a state seen at the item list's hooks; the categories still show until the
// game fades it in), else the member list or the way to it (1 and 2 are the member list: turn 4 took 2 for the way in
// and showed the rearranged column on every settled member list).
LeftStage StageOf(const LeftState* st, uint8_t state)
{
    if (state == L::kWindowStateCategories) return StageCategories;
    if (state >= L::kWindowStateSetMateriaFirst && state <= L::kWindowStateSetMateriaLast) return StageSetMateria;
    if (st->item_path) return st->item_fading ? StageItemList : StageItemWait;
    if (state == L::kWindowStateToCategories) return StageCategories;
    for (int k = 0; k < st->item_state_count; ++k)
        if (st->item_states[k] == state) return StageItemList;
    return StageMemberList;
}

// The way the window goes, at each change of its state: off the categories after a press the game took is an item
// list's until the categories again; any other way off them (Back) is the member list's.
// On an item list's way, its third state is the game's fade into it (kItemFadeStep), and a change off a state seen at
// its own hooks is the list closing, whatever closed it (a page's handback, turn 4: 35 -> 36 with no key).
void FollowState(LeftState* st, uint8_t state)
{
    const bool from_categories = st->have_state && st->state == L::kWindowStateCategories;
    if (state == L::kWindowStateCategories || state == st->open_state) {
        st->item_path = st->item_leaving = st->item_fading = st->item_steps = 0;
    } else if (from_categories) {
        st->item_path = st->press_pending;
        st->item_steps = 1;
        st->item_fading = st->item_leaving = 0;
    } else if (st->item_path) {
        if (st->item_steps < 0xff) ++st->item_steps;
        if (st->item_steps >= kItemFadeStep) st->item_fading = 1;
        for (int k = 0; k < st->item_state_count && st->have_state; ++k)
            if (st->item_states[k] == st->state && !st->item_leaving) {
                st->item_leaving = 1;
                Log("left column: the item list closes (window state %u -> %u)", st->state, state);
            }
    }
    if (state != L::kWindowStateCategories) st->press_pending = 0;
}

// One line per change of the window's state or the stage, with what the member list's widgets say.
void LogStage(LeftState* st, void* window, uint8_t state, uint8_t stage)
{
    static const char* const kStages[] = {"no extra rows", "member list: the column as the game has it",
                                          "categories: rearranged",
                                          "item list: the game's Attributes, the Materia block moved (hidden)",
                                          "item list on its way in: the categories as they are until the game's fade",
                                          "Set Materia: the game's Attributes and Materia panel, the panel in its place"};
    uint8_t list_vis = 0xff, title_vis = 0xff;
    ReadU8(ReadPtr(window, L::kWindowMemberList), L::kWidgetVisibility, &list_vis);
    ReadU8(ReadPtr(window, L::kWindowMemberTitle), L::kWidgetVisibility, &title_vis);
    char from[8] = "none";
    if (st->have_state) sprintf_s(from, "%u", st->state);
    Log("left column: window state %s -> %u, stage %s (member list vis %u, member title vis %u)", from, state,
        kStages[stage], list_vis, title_vis);
    st->state = state;
    st->have_state = 1;
    st->stage = stage;
}

// View More shows other items in the Attributes list: logged as it comes and goes.
void TrackViewMore(LeftState* st, void* window)
{
    const int32_t count = StatCount(window);
    const uint8_t on = count != kStatRows ? 1 : 0;
    if (on == st->view_more) return;
    st->view_more = on;
    if (on) st->labels_frozen = 1;
    if (on)
        Log("left column: View More on (%d items): they stay where the list puts them", count);
    else
        Log("left column: View More off: the ten stats in two columns again");
}

// The rulers, the scale and the room; false (logged) when they can't be read.
bool MeasureRulers(LeftState* st, void* window, Ruler* panel, Ruler* outer)
{
    void* status = StatusList(window);
    void* lines[kRulerLines];
    PanelLines(status, lines);
    if (!ReadRuler(lines, panel)) {
        Log("left column: the Attributes panel's lines aren't ten evenly spaced lines in one canvas; the column stays as "
            "the game has it");
        return false;
    }
    void* outer_lines[kRulerLines];
    WindowLines(window, outer_lines);
    if (!ReadRuler(outer_lines, outer)) {
        Log("left column: the window's ruler isn't ten evenly spaced lines in one canvas; the column stays as the game "
            "has it");
        return false;
    }
    float line_left = 0.0f, cell_left = 0.0f;
    Margin pad{};
    if (!LeftInRoot(lines[0], &line_left) || !LeftInRoot(StatusBox(window), &cell_left) ||
        !ReadBytes(StatusBox(window), L::kBoxSlotPadding, &pad, sizeof pad)) {
        Log("left column: the Attributes list's place in its panel can't be read; the column stays as the game has it");
        return false;
    }
    const char* source = "the drawn geometry";
    float s = ScaleFromGeometry(lines[0], ReadPtr(window, L::kEquipStatusTitleText));
    if (!ScaleOk(s)) {
        source = "the render scales";
        s = ScaleFromTransforms(lines[0], status);
    }
    if (!ScaleOk(s)) {
        Log("left column: the Attributes panel's scale can't be read (%.3f); the column stays as the game has it", s);
        return false;
    }
    st->stats.pitch = outer->pitch / s;
    st->stats.line_left = line_left;
    st->stats.line_width = panel->width;
    st->stats.cell_left = cell_left + pad.left;
    st->room = float(kStatRowsFreed) * outer->pitch;
    Log("left column: Attributes lines %.1f apart, %.1f wide at %.1f, cells at %.1f; window ruler %.1f apart (%s the "
        "panel's canvas); the panel drawn at %.3f (from %s): stat rows %.1f apart in it; %.1f freed below the category "
        "list", panel->pitch, panel->width, line_left, st->stats.cell_left, outer->pitch,
        outer->parent == ParentOf(status) ? "in" : "beside", s, source, st->stats.pitch, st->room);
    return true;
}

// A slot of the same class as the first recorded (SetLayout runs on its exact class only), recorded, or null.
SlotRecord* RecordLike(LeftState* st, void* slot, uint8_t group)
{
    if (!slot || (st->slot_count && ReadPtr(slot, L::kObjectClass) != ReadPtr(st->slots[0].slot, L::kObjectClass)))
        return nullptr;
    return Record(st, slot, group);
}

// The window's ruled box (behind the Attributes: turn 1 left it empty at the old place): its top five rows go with
// the five freed, its lines below them move down, its last five lines hide. Left alone when it isn't all in one canvas.
void RecordWindowRuler(LeftState* st, void* window, const Ruler& outer)
{
    void* lines[kRulerLines];
    WindowLines(window, lines);
    for (void* line : lines)
        if (ReadPtr(SlotOf(line), L::kObjectClass) != ReadPtr(st->slots[0].slot, L::kObjectClass)) {
            Log("left column: the window's ruler lines aren't canvas slots like the others; they stay put");
            return;
        }
    const float outer_room = float(kStatRowsFreed) * outer.pitch;
    for (int k = 0; k < kStatRows - kStatRowsFreed; ++k)
        if (SlotRecord* rec = RecordLike(st, SlotOf(lines[k]), GroupAttributes))
            rec->moved = MovedDown(rec->vanilla, outer_room);
    for (int k = 0; k < kStatRowsFreed; ++k) st->lines[kStatRowsFreed + k] = lines[kStatRows - kStatRowsFreed + k];
    void* bg = ReadPtr(window, L::kEquipBg);
    if (ParentOf(bg) == outer.parent)
        if (SlotRecord* rec = RecordLike(st, SlotOf(bg), GroupAttributes)) rec->moved = ShrunkTop(rec->vanilla, outer_room);
}

// The Attributes' widgets the dip fades, with their own opacity.
void RecordFaded(LeftState* st, void* window)
{
    int k = 0;
    for (uint32_t offset : kFadedFields) st->faded[k++] = ReadPtr(window, offset);
    void* lines[kRulerLines];
    WindowLines(window, lines);
    for (void* line : lines) st->faded[k++] = line;
    for (k = 0; k < kFadedWidgets; ++k) {
        st->faded_opacity[k] = 1.0f;
        if (st->faded[k]) ReadBytes(st->faded[k], L::kWidgetRenderOpacity, &st->faded_opacity[k], sizeof(float));
    }
}

// Every slot that moves, recorded with its moved layout; false (logged) when a required one is missing.
bool RecordStage(LeftState* st, void* window, const Ruler& outer)
{
    void* status = StatusList(window);
    int i = 0;
    for (uint32_t offset : kMovedWidgets) {
        SlotRecord* rec = RecordLike(st, SlotOf(ReadPtr(window, offset)), kMovedGroups[i]);
        if (!rec && i < kMovedRequired) {
            Log("left column: widget %d of %d has no canvas slot to move; the column stays as the game has it", i + 1,
                kMovedRequired);
            return false;
        }
        if (rec) rec->moved = MovedDown(rec->vanilla, st->room);
        ++i;
    }
    SlotRecord* bg = RecordLike(st, SlotOf(ReadPtr(status, L::kStatusBg)), GroupAttributes);
    if (!bg) {
        Log("left column: the Attributes background has no canvas slot; the column stays as the game has it");
        return false;
    }
    bg->moved = GrownBottom(bg->vanilla, -float(kStatRowsFreed) * st->stats.pitch);
    void* lines[kRulerLines];
    PanelLines(status, lines);
    for (int k = 0; k < kStatRowsFreed; ++k) st->lines[k] = lines[kStatRows - kStatRowsFreed + k];
    RecordWindowRuler(st, window, outer);
    for (int k = 0; k < kLeftLines; ++k) {
        st->line_vis[k] = VisVisible;
        if (st->lines[k]) ReadU8(st->lines[k], L::kWidgetVisibility, &st->line_vis[k]);
    }
    RecordFaded(st, window);
    RecordMateriaCanvas(st, window);
    // The call proven with a layout unchanged, before the window depends on it.
    if (!Game().set_layout(st->slots[0].slot, st->slots[0].vanilla)) {
        Log("left column: SetLayout can't be called; the column stays as the game has it");
        return false;
    }
    return true;
}

// The category box's scroll shadows tinted as the item list box's. Turn 4 logged both boxes' brushes: the same draw
// type (Box) on both, tint alpha 1 on the category box and 0 on the item list's, which draws no shadow; the category
// box drew a dark rule under its 6th row while rows were below and a band under the header while rows were above
// (a1-02 rule-x3 y 298; a1-rows9-10 y 97-99). So the tints' alpha is what differs; the draw types stay the game's.
void CopyShadows(LeftState* st, void* box, void* items)
{
    const uint32_t alpha[2] = {L::kBoxTopShadowAlpha, L::kBoxBottomShadowAlpha};
    float want[2] = {-1.0f, -1.0f};
    bool read = true;
    for (int k = 0; k < 2; ++k) {
        st->shadow_alpha[k] = -1.0f;
        read = ReadBytes(box, alpha[k], &st->shadow_alpha[k], sizeof(float)) &&
               ReadBytes(items, alpha[k], &want[k], sizeof(float)) && read;
    }
    st->shadows_set = read && WriteF32(box, alpha[0], want[0]) && WriteF32(box, alpha[1], want[1]);
    Log("left column: scroll shadows' tint alpha: category box top %.2f, bottom %.2f; the item list box's top %.2f, "
        "bottom %.2f: %s", st->shadow_alpha[0], st->shadow_alpha[1], want[0], want[1],
        st->shadows_set ? "the category box takes the item list's" : "left as they are");
}

void RestoreShadows(LeftState* st, void* box)
{
    if (!st->shadows_set) return;
    WriteF32(box, L::kBoxTopShadowAlpha, st->shadow_alpha[0]);
    WriteF32(box, L::kBoxBottomShadowAlpha, st->shadow_alpha[1]);
    st->shadows_set = 0;
}

// The scrolling category box at `rows` whole rows of `pitch`, as wide as the item list's box (a fixed slot), and culled
// to them. A row's cell reaches past its pitch by the padding's overlap, so the box is that much taller than the rows
// (turn 3: at rows x pitch the 6th row was cut at the bottom, and at the list's middle positions the top row's ring),
// and the culling bounds come in by one more than the overlap (no sliver of a 7th row). The box scrolls a row at a
// time into view, so every resting position is a whole number of rows. False (logged) when the box's or the item
// list's layout isn't what that needs.
bool SizeListBox(LeftState* st, void* window, void* box, int rows, float pitch)
{
    void* slot = SlotOf(box);
    const SlotRecord* rec = slot ? Record(st, slot, GroupList) : nullptr;
    if (!st->list_sized) {
        uint8_t auto_size = 0;
        if (!rec || !ReadU8(slot, L::kSlotAutoSize, &auto_size) || StretchedX(rec->vanilla) ||
            StretchedY(rec->vanilla) || rec->vanilla.alignment.x != 0.0f || rec->vanilla.alignment.y != 0.0f ||
            !ReadBytes(box, L::kBoxCulling, &st->list_culling, sizeof(Margin))) {
            Log("left column: the category box isn't laid out from its top left corner; it keeps the game's size");
            return false;
        }
        st->list_slot = slot;
        st->list_auto = auto_size;
    }
    void* items_box = ReadPtr(ReadPtr(window, L::kWindowEquipList), L::kEquipListBox);
    AnchorData items;
    if (!FixedSlot(SlotOf(items_box), &items)) {
        Log("left column: the item list's box isn't a fixed size; the category box keeps the game's size");
        return false;
    }
    Margin pad{};
    ReadBytes(box, L::kBoxSlotPadding, &pad, sizeof pad);
    const float overlap = fmaxf(0.0f, -(pad.top + pad.bottom));
    AnchorData want = rec->vanilla;
    want.right = items.right;
    want.bottom = float(rows) * pitch + overlap;
    const Margin culling{st->list_culling.left, -(overlap + 1.0f), st->list_culling.right, -(overlap + 1.0f)};
    const GameOps& g = Game();
    if ((st->list_auto && !g.set_auto_size(slot, false)) || !g.set_layout(slot, want) || !g.set_culling(box, culling)) {
        Log("left column: the category box couldn't be sized; it keeps the game's size");
        g.set_layout(slot, rec->vanilla);
        if (st->list_auto) g.set_auto_size(slot, true);
        g.set_culling(box, st->list_culling);
        st->list_sized = 0;
        return false;
    }
    Log("left column: the category box shows %d rows: %.1f x %.1f (%d x %.1f and the cells' %.1f overlap; the game's %s, "
        "%.1f x %.1f), culling top and bottom %.1f (the game's %.1f, %.1f)", rows, want.right, want.bottom, rows, pitch,
        overlap, st->list_auto ? "auto-sized" : "fixed", rec->vanilla.right, rec->vanilla.bottom, culling.top,
        st->list_culling.top, st->list_culling.bottom);
    if (!st->list_sized) CopyShadows(st, box, items_box);
    st->list_sized = 1;
    st->list_pitch = pitch;
    st->list_overlap = overlap;
    st->have_scroll = 0;
    return true;
}

// The scrolling box back to the game's layout, auto-size, culling and shadows. Only a box this sized (a list that
// scrolled): turn 3's 6-row launch never scrolled, so it logged no line here.
void UnsizeListBox(LeftState* st, void* box)
{
    if (!st->list_sized) return;
    const GameOps& g = Game();
    if (const SlotRecord* rec = Record(st, st->list_slot, GroupList)) g.set_layout(st->list_slot, rec->vanilla);
    if (st->list_auto) g.set_auto_size(st->list_slot, true);
    g.set_culling(box, st->list_culling);
    RestoreShadows(st, box);
    st->list_sized = 0;
    st->list_rows = 0;
    Log("left column: the category box back to the game's size, culling and shadows");
}

// One line per change of the category box's scroll position: the rows it shows whole, and how far the first one sits
// below a row boundary, with what shows above it. The offset is the box's own GetScrollOffset, in the rows' units.
// Turn 4: the box ends 8 short of a boundary (its content is 49n + 1 tall, the box 6 x 49 + 9), and turn 4 logged that
// end as "the row above it cut (mid-step)" where the frames showed six whole rows under an empty strip.
void TrackScroll(LeftState* st, void* window)
{
    float offset = 0.0f;
    void* box = ReadPtr(ReadPtr(window, L::kWindowCategoryList), L::kListBox);
    if (!Game().scroll_offset || !Game().scroll_offset(box, &offset)) return;
    if (st->have_scroll && fabsf(offset - st->scroll) < 0.01f) return;
    st->scroll = offset;
    st->have_scroll = 1;
    if (st->list_pitch <= 0.0f) return;
    const int first = int(ceilf(offset / st->list_pitch - 1e-3f));     // 0-based: the first row whose top shows
    const float below = float(first) * st->list_pitch - offset;
    if (below < 0.5f)
        Log("left column: category list scrolled to %.1f: rows %d-%d whole, on a row boundary", offset, first + 1,
            first + st->list_rows);
    else if (below <= st->list_overlap)
        Log("left column: category list scrolled to %.1f: rows %d-%d whole, %.1f below a row boundary (an empty strip "
            "above row %d: the bottom %.1f of row %d's pitch)", offset, first + 1, first + st->list_rows, below,
            first + 1, below, first);
    else
        Log("left column: category list scrolled to %.1f: row %d cut at the top (mid-step), %.1f of it shown", offset,
            first, below);
}

float MateriaShift(void* window)
{
    Vec2 t{};
    ReadBytes(ReadPtr(window, L::kWindowMateriaBlock), L::kWidgetTranslation, &t, sizeof t);
    return t.x;
}

// The Materia block's share of its canvas at the Attributes' opacity: with them while they are rearranged (under it)
// or while it is in the game's own place (Set Materia); none where the moved block would cover the game's Attributes.
float MateriaShare(const LeftState* st, float opacity)
{
    return st->attrs_applied || st->at_home ? opacity : 0.0f;
}

// The Materia block to the game's place (Set Materia) or moved down. Leaving the game's place inside a dip waits for
// its middle (StepDip), where the Attributes move: the block fades out there with the game's column first.
void PlaceMateria(LeftState* st, void* window, bool home)
{
    if (home) {
        LayMateria(st, window, false);
        st->at_home = st->materia_applied ? 0 : 1;
    } else {
        LayMateria(st, window, true);
        if (st->materia_applied) st->at_home = 0;
    }
}

// Every slot of a group at its vanilla or moved layout.
bool GroupAt(const LeftState* st, uint8_t group, bool moved)
{
    for (int i = 0; i < st->slot_count; ++i)
        if (st->slots[i].group == group && !SameLayout(st->slots[i].slot, moved ? st->slots[i].moved : st->slots[i].vanilla))
            return false;
    return true;
}

// Once per visit to Set Materia, when the Materia block has settled there: where it is and its canvas's share (the
// game turn checks this line: the game's layout and Materia 1.00).
void NoteHome(LeftState* st, void* window)
{
    if (!st->materia_home || st->home_logged || st->dipping) return;
    st->home_logged = 1;
    float canvas = -1.0f;
    if (st->materia_canvas) ReadBytes(st->materia_canvas, L::kWidgetRenderOpacity, &canvas, sizeof canvas);
    Log("left column: Set Materia: the Materia block at %s, Materia %.2f (its canvas's opacity %.2f), window state %u, "
        "Materia block shifted %.1f", GroupAt(st, GroupMateria, false) ? "the game's layout" : "a moved layout (not put back)",
        st->materia_written, canvas, WindowState(window), MateriaShift(window));
}

// The Attributes' widgets at a share of their own opacity, and the Materia block with them (MateriaShare).
void Fade(LeftState* st, float opacity)
{
    for (int k = 0; k < kFadedWidgets; ++k)
        if (st->faded[k]) Game().set_opacity(st->faded[k], st->faded_opacity[k] * opacity);
    st->dip_opacity = opacity;
    ShowMateria(st, MateriaShare(st, opacity));
}

// A dip towards attrs_target, from the game's fade: out over the first half of kDipLength, moved, back in over the
// second. A dip already under way goes on from the opacity it has.
void StartDip(LeftState* st, void* window)
{
    const float from = st->dipping ? st->dip_opacity : 1.0f;
    if (!st->dipping) st->rows_dip = 0;
    if (st->materia_home || st->at_home) st->rows_dip = 1;   // the block goes to the game's place or leaves it
    st->dip_time = 0.5f * (1.0f - from) * kDipLength;
    st->dipping = 1;
    st->dip_switched = 0;
    Log("left column: the Attributes dip to %s over %.2f s (window state %u, Materia block shifted %.1f)",
        st->attrs_target ? "the rearranged column" : "the game's column", kDipLength, WindowState(window),
        MateriaShift(window));
}

// One frame of the dip; logged per frame so the next turn can line it up with the game's fade.
void StepDip(LeftState* st, void* window, float delta)
{
    st->dip_time += delta;
    const float p = st->dip_time / kDipLength;
    if (p >= 0.5f && !st->dip_switched) {
        st->dip_switched = 1;
        LayAttributes(st, window, st->attrs_target != 0);
        if (st->measured && (st->materia_home || st->at_home)) PlaceMateria(st, window, st->materia_home != 0);
    }
    const float opacity = st->measured && p < 1.0f ? fabsf(1.0f - 2.0f * p) : 1.0f;
    Fade(st, opacity);
    Log("left column: dip %.3f s: opacity %.2f, Materia %.2f, window state %u, Materia block shifted %.1f",
        st->dip_time, opacity, st->materia_written, WindowState(window), MateriaShift(window));
    if (!st->measured || p >= 1.0f) st->dipping = 0;
    if (!st->dipping) NoteHome(st, window);
}

// The column towards the stage. The Materia block stays moved on every stage but Set Materia (the member list
// collapses it, an item list hides it); the Attributes are rearranged on the categories, on an item list's way in until
// the game's fade, and on its way out. They dip through the game's fade while the tick runs, else move at once. On Set
// Materia the game shows its Materia panel over its own Attributes: the block goes back to the game's place with the
// Attributes (at the dip's middle) and shows there.
void Steer(LeftState* st, void* window, LeftStage stage)
{
    const bool on = stage != StageNone;
    const bool attrs = stage == StageCategories || stage == StageItemWait || (stage == StageItemList && st->item_leaving);
    const bool home = stage == StageSetMateria;
    if (home != (st->materia_home != 0)) {
        st->materia_home = home ? 1 : 0;
        st->home_logged = 0;
    }
    if (st->measured && attrs != (st->attrs_target != 0)) {
        st->attrs_target = attrs ? 1 : 0;
        if (st->ticking && on) {
            StartDip(st, window);
        } else {
            LayAttributes(st, window, attrs);
            if (st->dipping) Fade(st, 1.0f);
            st->dipping = 0;
        }
    }
    if (st->measured && on && !(st->dipping && (home || st->at_home)))
        PlaceMateria(st, window, home);                       // else at the dip's middle
    if (st->measured && !st->dipping) ShowMateria(st, on ? MateriaShare(st, 1.0f) : 1.0f);
    if (st->measured && !on && !st->dipping) {
        LayMateria(st, window, false);
        st->at_home = 0;                                       // the game's layout without rows: not Set Materia's share
    }
    if (st->measured) NoteHome(st, window);
}

// The cells kept in their columns and fitted (the list sets them up and writes them as it draws).
void KeepCells(LeftState* st, void* window)
{
    if (st->attrs_applied) TrackViewMore(st, window);
    if (st->attrs_applied || st->columns) Columns(st, window, st->attrs_applied && StatCount(window) == kStatRows);
}

// Everything back as the game has it, at once.
void Undo(LeftState* st, void* window)
{
    if (st->dipping) Fade(st, 1.0f);
    st->dipping = 0;
    Columns(st, window, false);
    LayGroup(st, GroupMateria, false);
    LayGroup(st, GroupAttributes, false);
    HideLines(st, false);
    st->materia_applied = st->attrs_applied = st->attrs_target = st->at_home = 0;
    ShowMateria(st, 1.0f);
}

}  // namespace

float LeftMeasure(LeftState* st, void* window)
{
    if (st->window != window) {
        memset(st, 0, sizeof *st);
        st->window = window;
        st->open_state = WindowState(window);
    }
    if (st->measured) return st->room;
    if (st->refused) return 0.0f;
    st->refused = 1;                    // until everything below is done
    const int32_t count = StatCount(window);
    if (count != kStatRows) {
        Log("left column: the Attributes list has %d items, not the %d stats; the column stays as the game has it", count,
            kStatRows);
        return 0.0f;
    }
    Ruler panel{}, outer{};
    if (!MeasureRulers(st, window, &panel, &outer)) return 0.0f;
    if (!RecordStage(st, window, outer)) {
        st->slot_count = 0;
        memset(st->lines, 0, sizeof st->lines);
        return 0.0f;
    }
    st->measured = 1;
    st->refused = 0;
    return st->room;
}

void LeftSync(LeftState* st, void* window, bool want)
{
    if (st->window != window || !st->measured) return;
    const uint8_t state = WindowState(window);
    const bool changed = !st->have_state || state != st->state;
    if (changed) FollowState(st, state);
    const uint8_t stage = want ? StageOf(st, state) : StageNone;
    if (changed || stage != st->stage) LogStage(st, window, state, stage);
    Steer(st, window, LeftStage(stage));
    if (!st->measured) return;
    st->settle = kSettleTicks;
    KeepCells(st, window);
}

void LeftTick(LeftState* st, void* window, bool want, float delta)
{
    if (st->window != window || !st->measured) return;
    if (!st->ticking) {
        st->ticking = 1;
        Log("left column: the window's tick runs: the Attributes dip through the game's fades");
    }
    if (st->press_pending && WindowState(window) == L::kWindowStateCategories && ++st->press_ticks > kPressTicks)
        st->press_pending = 0;
    if (!st->have_state || WindowState(window) != st->state) {
        LeftSync(st, window, want);
    } else if (st->settle > 0) {
        --st->settle;
        KeepCells(st, window);
    }
    if (st->dipping) StepDip(st, window, delta);
    if (st->list_sized) TrackScroll(st, window);
}

void LeftItemListState(LeftState* st, void* window)
{
    if (st->window != window) return;
    const uint8_t state = WindowState(window);
    if (state == 0xff || state == L::kWindowStateCategories || state == L::kWindowStateToCategories ||
        state == st->open_state)
        return;
    if (st->item_path) st->item_fading = 1;     // the list has the input: the game has faded it in
    for (int k = 0; k < st->item_state_count; ++k)
        if (st->item_states[k] == state) return;
    if (st->item_state_count == kItemListStates) return;
    st->item_states[st->item_state_count++] = state;
    Log("left column: window state %u is an item list's (the window opened in %u)", state, st->open_state);
}

void LeftCategoryPress(LeftState* st, void* window)
{
    if (st->window != window) return;
    st->press_pending = 1;
    st->press_ticks = 0;
}

uint8_t LeftBeforeInput(LeftState* st, void* window, bool key)
{
    if (st->window != window) return 0xff;
    if (key) st->press_pending = 0;      // a category press this key makes sets it again
    return WindowState(window);
}

void LeftAfterInput(LeftState* st, void* window, uint8_t before)
{
    if (st->window != window || !st->item_path || st->item_leaving || before == 0xff) return;
    const uint8_t now = WindowState(window);
    if (now == before) return;
    st->item_leaving = 1;
    Log("left column: the item list closes (window state %u -> %u)", before, now);
}

void LeftGrowList(LeftState* st, void* window, float px, bool scrolls, int rows, float pitch)
{
    if (st->window != window) return;
    void* list = ReadPtr(window, L::kWindowCategoryList);
    void* box = ReadPtr(list, L::kListBox);
    if (!scrolls) UnsizeListBox(st, box);
    // A fixed slot grows by px; an auto-sized one takes the widget's desired size, which the desired count gives.
    void* widgets[2] = {list, scrolls ? nullptr : box};
    for (void* widget : widgets) {
        void* slot = SlotOf(widget);
        uint8_t auto_size = 0;
        if (!slot || !ReadU8(slot, L::kSlotAutoSize, &auto_size) || auto_size) continue;
        const SlotRecord* rec = Record(st, slot, GroupList);
        if (rec && !SameLayout(slot, GrownBottom(rec->vanilla, px))) Game().set_layout(slot, GrownBottom(rec->vanilla, px));
    }
    st->list_grown = px;
    if (scrolls && box && (!st->list_sized || rows != st->list_rows) && SizeListBox(st, window, box, rows, pitch))
        st->list_rows = rows;
}

float LeftLowerRows(const LeftState* st)
{
    if (!st->measured) return 1.0f;
    if (st->at_home) return 0.0f;
    return st->dipping && st->rows_dip ? st->dip_opacity : 1.0f;
}

int LeftFirstRow(const LeftState* st)
{
    if (!st->list_sized || !st->have_scroll || st->list_pitch <= 0.0f) return 0;
    const int first = int(ceilf(st->scroll / st->list_pitch - 1e-3f));
    return first > 0 ? first : 0;
}

void LeftRestore(LeftState* st, void* window)
{
    // What the window's states are stays known: the next rearrangement needs it.
    uint8_t open_state = 0, item_states[kItemListStates] = {}, item_state_count = 0, refused = 0, ticking = 0;
    if (st->window == window) {
        if (st->measured) Undo(st, window);
        UnsizeListBox(st, ReadPtr(ReadPtr(window, L::kWindowCategoryList), L::kListBox));
        for (int i = 0; i < st->slot_count; ++i)
            if (st->slots[i].group == GroupList && !SameLayout(st->slots[i].slot, st->slots[i].vanilla))
                Game().set_layout(st->slots[i].slot, st->slots[i].vanilla);
        if (st->measured) Log("left column: back as the game has it");
        refused = st->refused;           // a window that refused once isn't tried again
        ticking = st->ticking;
        open_state = st->open_state;
        item_state_count = st->item_state_count;
        memcpy(item_states, st->item_states, sizeof item_states);
    } else {
        open_state = WindowState(window);    // the category refresh first runs as the window opens
    }
    memset(st, 0, sizeof *st);
    st->window = window;
    st->refused = refused;
    st->ticking = ticking;
    st->open_state = open_state;
    st->item_state_count = item_state_count;
    memcpy(st->item_states, item_states, sizeof item_states);
}

}  // namespace rui
