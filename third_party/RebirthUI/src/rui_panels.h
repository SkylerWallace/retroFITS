// Pure geometry for the left column and the gear chain (ABI 1.2): canvas slot moves, the two-column Attributes and
// the curve the chain's entries sit on. No Windows, no game: tested offline (tests/panels_test.cpp).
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

// The Attributes list in two columns (owner, 2026-12-04): its ten stats, which the game lists in pairs (Attack, Magic
// Attack, Defense, Magic Defense, ...), go row-major into two columns of five. Each cell keeps its own layout and is
// moved as a whole; its value and difference move left by half a column so they end at the column's right edge.
constexpr int kStatRows = 10;
constexpr int kStatColumns = 2;
constexpr int kStatRowsFreed = kStatRows - kStatRows / kStatColumns;

// Where stat cell `index` moves (render translation), for cells `width` wide and `pitch` apart.
inline Vec2 StatCellShift(int index, float width, float pitch)
{
    const int column = index % kStatColumns, row = index / kStatColumns;
    return {float(column) * width / kStatColumns, float(row - index) * pitch};
}

// The shift of a stat cell's value and difference inside the cell.
inline Vec2 StatValueShift(float width) { return {-width / kStatColumns, 0.0f}; }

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
