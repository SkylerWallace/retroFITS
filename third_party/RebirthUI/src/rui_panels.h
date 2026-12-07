// Pure geometry for the left column and the gear chain (ABI 1.2): canvas slot moves, the two-column Attributes, its
// rulers and the curve the chain's entries sit on. No Windows, no game: tested offline (tests/panels_test.cpp).
#pragma once
#include <math.h>

namespace rui {

struct Vec2 { float x, y; };

// FAnchorData, as UEndCanvasPanelSlot::LayoutData holds it and SetLayout takes it.
struct AnchorData {
    float left, top, right, bottom;     // Offsets: position and size, or margins on a stretched axis
    Vec2 min, max;                      // Anchors
    Vec2 alignment;
};
static_assert(sizeof(AnchorData) == 0x28, "FAnchorData");

inline bool StretchedY(const AnchorData& a) { return a.min.y != a.max.y; }

// The slot's widget moved down by d, keeping its size.
inline AnchorData MovedDown(AnchorData a, float d)
{
    a.top += d;
    if (StretchedY(a)) a.bottom -= d;   // a margin from the parent's bottom
    return a;
}

// The slot's bottom edge moved down by d (up when d < 0), its top edge where it was.
inline AnchorData GrownBottom(AnchorData a, float d)
{
    if (StretchedY(a)) {
        a.bottom -= d;
    } else {
        a.bottom += d;                  // the size; the position is the alignment point, so keep the top edge
        a.top += a.alignment.y * d;
    }
    return a;
}

// The slot's top edge moved down by d, its bottom edge where it was.
inline AnchorData ShrunkTop(AnchorData a, float d) { return GrownBottom(MovedDown(a, d), -d); }

// The Attributes list in two columns (owner, 2026-12-04): its ten stats, which the game lists in pairs (Attack, Magic
// Attack, Defense, Magic Defense, ...), go row-major into two columns of five. Each cell keeps its own layout and is
// moved as a whole; its value and difference move left so the line ends at its column's right edge.
constexpr int kStatRows = 10;
constexpr int kStatColumns = 2;
constexpr int kStatRowsFreed = kStatRows - kStatRows / kStatColumns;

// The Attributes panel's ruled width and its cells, in the panel's canvas units, all read from the game's widget tree.
struct StatGeometry {
    float pitch;        // one stat row as the cells are drawn (turn 2: 35, where the panel's own lines are 32 apart)
    float line_left;    // the separators' left edge and width: the panel's ruled width, split into the two columns
    float line_width;
    float cell_left;    // a cell's left edge, where the list puts it
    float icon_left;    // the cell's icon and the right edge of its value, from the cell's left edge
    float value_right;
};

// The space a column keeps inside its edges: as far in as the game's icon is from the ruled left edge.
inline float StatMargin(const StatGeometry& g) { return g.cell_left + g.icon_left - g.line_left; }

// Where column 1 starts, from the ruled left edge. Both columns keep a margin inside their edges, so the right column
// starts two margins before the middle: the long labels are in it (Magic Attack, Magic Defense), and turn 2's split at
// the middle left "Magic Defense" almost touching its value.
inline float StatColumnShift(int column, const StatGeometry& g)
{
    return column ? g.line_width / kStatColumns - 2.0f * StatMargin(g) : 0.0f;
}

// Where stat cell `index` moves (render translation): row-major into the two columns.
inline Vec2 StatCellShift(int index, const StatGeometry& g)
{
    const int column = index % kStatColumns, row = index / kStatColumns;
    return {StatColumnShift(column, g), float(row - index) * g.pitch};
}

// Where a line in `column` ends, in its cell's own units (before the cell's shift): a margin in from the column's
// right edge, which is column 1's left edge for column 0 and the ruled right edge for column 1.
inline float StatValueEnd(int column, const StatGeometry& g)
{
    const float right = column ? g.line_left + g.line_width : g.line_left + StatColumnShift(1, g);
    return right - StatMargin(g) - g.cell_left - StatColumnShift(column, g);
}

// The shift of a cell's value (and its difference, right after it) when the texts can't be measured: the value's box
// ends where the line does.
inline Vec2 StatValueShift(int column, const StatGeometry& g) { return {StatValueEnd(column, g) - g.value_right, 0.0f}; }

// The least space between a stat's label and its value: half a row, a clear gap at the game's text size (turn 2's 10 px
// between "Magic Defense" and "106", a third of a row, read as touching).
inline float StatGap(const StatGeometry& g) { return 0.5f * g.pitch; }

// A text's glyphs in its cell's units: its box (the slot's left edge and width) and where the text sits in it, from
// its desired width and its justification (ETextJustify: 0 left, 1 centre, 2 right).
struct TextSpan { float box_left, box_width, left, width; };

inline TextSpan SpanOf(float box_left, float box_width, float desired, int justification)
{
    const float j = justification == 1 ? 0.5f : justification == 2 ? 1.0f : 0.0f;
    return {box_left, box_width, box_left + (box_width - desired) * j, desired};
}

// One stat line fitted into its column: label | value [difference]. The difference (a comparison's "(-13)") ends at
// the line's end and the value right before it, the game's own space between them kept; the label stays where it is,
// at the game's size (turn 3: a whole line shrunk to 0.80 left "Magic Attack" visibly smaller than the labels beside
// it). When the numbers don't fit between the label (and `gap`) and the line's end, the value and the difference shrink
// together, each about its right edge, so they stay on the row and end where they would have.
struct LineFit {
    float scale;                                         // the value's and the difference's
    float value_x, difference_x;                         // translations
    float value_pivot, difference_pivot;                 // render pivots (x, as a fraction of the box)
};

inline float PivotAt(const TextSpan& t, float x) { return t.box_width > 0.0f ? (x - t.box_left) / t.box_width : 0.0f; }

inline LineFit FitStatLine(const TextSpan& label, const TextSpan& value, const TextSpan& difference, float end, float gap)
{
    const bool compare = difference.width > 0.0f;
    const float value_end = value.left + value.width;
    const float join = compare ? fmaxf(0.0f, difference.left - value_end) : 0.0f;
    const float tail = compare ? join + difference.width : 0.0f;
    const float needed = value.width + tail, room = end - (label.left + label.width + gap);
    LineFit fit{};
    fit.scale = needed > room && room > 0.0f ? room / needed : 1.0f;
    fit.value_x = end - fit.scale * tail - value_end;
    fit.difference_x = compare ? end - (difference.left + difference.width) : fit.value_x;
    fit.value_pivot = PivotAt(value, value_end);
    fit.difference_pivot = PivotAt(difference, difference.left + difference.width);
    return fit;
}

// The pitch of n ruler lines from their tops, top to bottom, or 0 when they aren't evenly spaced (to half a unit).
inline float RulerPitch(const float* tops, int n)
{
    if (n < 2) return 0.0f;
    const float pitch = (tops[n - 1] - tops[0]) / float(n - 1);
    if (pitch <= 0.0f) return 0.0f;
    for (int i = 1; i < n; ++i)
        if (fabsf(tops[i] - tops[i - 1] - pitch) > 0.5f) return 0.0f;
    return pitch;
}

// Category rows that fit at the normal pitch once the left column frees `freed` px below the list.
inline int RowsThatFit(int vanilla_rows, float freed, float pitch)
{
    if (pitch <= 0.0f || freed <= 0.0f) return vanilla_rows;
    return vanilla_rows + int(floorf(freed / pitch + 1e-3f));
}

// The curve the chain's entries sit on: the circle through the game's three entries, or their line when they are in
// a line. Positions along it are arc lengths from the first entry, growing towards the third.
struct Arc {
    bool circle;
    Vec2 centre;
    float radius;
    float angle0;   // the first entry's angle
    float sense;    // +1 or -1: the direction from the first entry to the others
    Vec2 origin, dir;   // the line, when it isn't a circle
};

inline Arc FitArc(Vec2 a, Vec2 b, Vec2 c)
{
    Arc arc{};
    const float d = 2.0f * (a.x * (b.y - c.y) + b.x * (c.y - a.y) + c.x * (a.y - b.y));
    const float span = hypotf(c.x - a.x, c.y - a.y);
    arc.origin = a;
    arc.dir = span > 0.0f ? Vec2{(c.x - a.x) / span, (c.y - a.y) / span} : Vec2{0.0f, 1.0f};
    arc.sense = 1.0f;
    // Nearly straight (the circle would be far larger than the entries' span): a line.
    if (fabsf(d) < 1e-6f * span * span) return arc;
    const float a2 = a.x * a.x + a.y * a.y, b2 = b.x * b.x + b.y * b.y, c2 = c.x * c.x + c.y * c.y;
    arc.centre = {(a2 * (b.y - c.y) + b2 * (c.y - a.y) + c2 * (a.y - b.y)) / d,
                  (a2 * (c.x - b.x) + b2 * (a.x - c.x) + c2 * (b.x - a.x)) / d};
    arc.radius = hypotf(a.x - arc.centre.x, a.y - arc.centre.y);
    if (arc.radius > 100.0f * span) return arc;
    arc.circle = true;
    arc.angle0 = atan2f(a.y - arc.centre.y, a.x - arc.centre.x);
    // a, b, c clockwise or not: the cross product of (b - a) and (c - b)
    arc.sense = ((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x)) > 0.0f ? 1.0f : -1.0f;
    return arc;
}

inline float ArcParam(const Arc& arc, Vec2 p)
{
    if (!arc.circle) return (p.x - arc.origin.x) * arc.dir.x + (p.y - arc.origin.y) * arc.dir.y;
    const float kPi = 3.14159265f;
    float delta = (atan2f(p.y - arc.centre.y, p.x - arc.centre.x) - arc.angle0) * arc.sense;
    while (delta < -kPi) delta += 2.0f * kPi;    // the entries span well under half a turn
    while (delta > kPi) delta -= 2.0f * kPi;
    return delta * arc.radius;
}

inline Vec2 ArcPoint(const Arc& arc, float s)
{
    if (!arc.circle) return {arc.origin.x + s * arc.dir.x, arc.origin.y + s * arc.dir.y};
    const float angle = arc.angle0 + arc.sense * s / arc.radius;
    return {arc.centre.x + arc.radius * cosf(angle), arc.centre.y + arc.radius * sinf(angle)};
}

// Where the framework's k-th entry (0-based) goes: after the furthest entry already on the curve (`last`, the game's
// third or another mod's), one step apart, the step being the game's own between its second and third entries.
inline Vec2 ChainSpot(const Arc& arc, float second, float third, float last, int k)
{
    return ArcPoint(arc, last + float(k + 1) * (third - second));
}

}  // namespace rui
