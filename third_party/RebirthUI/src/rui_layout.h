// Reflected field offsets, read from the game's own reflection at runtime instead of fixed per-build constants
// (rui_layout.cpp). Once, on the first equipment window the screen sees, the walk collects the classes reachable from
// that window (each live object's class, its supers and metaclass, the declared types of its object, class, struct
// and array properties, and the objects its object properties hold), then finds every entry of rui_layout_table.inc
// by class and property name. Until every entry is found the layout is not ready, and the screen leaves the window
// alone; LayoutStatus() names what is missing.
//
// Engine layout the walk relies on (UE 4.26, checked as it goes; see LayoutEngine below): UObjectBase ClassPrivate
// +0x10, NamePrivate +0x18; UStruct SuperStruct +0x40, ChildProperties +0x50, PropertiesSize +0x58; FField
// ClassPrivate +0x08, Next +0x20, NamePrivate +0x28; FFieldClass Name +0x00; FProperty ArrayDim +0x38, ElementSize
// +0x3C, Offset_Internal +0x4C; FObjectPropertyBase PropertyClass, FStructProperty Struct, FArrayProperty Inner +0x78;
// FClassProperty MetaClass +0x80; FBoolProperty ByteOffset +0x79.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace rui {

// One reflected value. cls is the class or struct as the game names it (no U/A/F prefix: "EndEquipWindow",
// "Equip_C", "ScrollBoxStyle"). path is a property name, or names joined by '.' through struct properties
// ("WidgetStyle.TopShadowBrush.TintColor"); the value is the sum of their offsets (a bool property adds its byte
// offset). A path ending in ":size" gives the last property's size (ElementSize x ArrayDim) instead, and ":end" its
// offset plus that size. An empty path gives the class's PropertiesSize. add is added to the result. expect is the
// 1.005 value, for the comparison log only.
struct LayoutEntry {
    const char* id;
    const char* cls;
    const char* path;
    int32_t add;
    uint32_t expect;
};

// Turns an FName (comparison index, number) into text; false when it can't.
using LayoutNameText = bool (*)(uint32_t index, uint32_t number, char* out, size_t out_size);

struct LayoutResult {
    int found = 0;      // entries resolved
    int missing = 0;    // entries not resolved (their values stay 0)
    int differ = 0;     // resolved entries whose value isn't the 1.005 one (used anyway: that's the point)
    int classes = 0;    // classes and structs the walk collected
    int objects = 0;    // live objects it visited
    char status[640] = "";
};

// The core walk, for any entry list (tests feed it a fake reflection graph). out[k] gets entry k's value, 0 if missing.
// Every read is guarded (a bad pointer ends that branch of the walk, not the process). Returns true when every entry
// was found.
bool ResolveLayout(const void* root, const LayoutEntry* entries, int count, uint32_t* out, LayoutNameText names,
                   LayoutResult* result);

// The game's table (rui_layout_table.inc).
enum class LayoutId : int {
#define RUI_LAYOUT(id, cls, path, add, expect) id,
#include "rui_layout_table.inc"
#undef RUI_LAYOUT
    Count
};
extern const LayoutEntry kLayoutEntries[int(LayoutId::Count)];
extern uint32_t g_layout[int(LayoutId::Count) ? int(LayoutId::Count) : 1];

// A layout value (0 until the layout is ready).
inline uint32_t LayoutValue(LayoutId id) { return g_layout[int(id)]; }

// The two window fields the game doesn't reflect, from the build's sites (rui_resolve finds them in the code that
// uses them; 1.005: 0x7A0 and 0x590). 0 when there is no resolved build.
uint32_t WindowMemberOffset();
uint32_t WindowStateOffset();

// A named offset that reads its value at each use, so the code keeps its offset names (rui_screen.h layout::,
// rui_page.h page_layout::) where it had per-build constants: LayoutValue(id), 0 until the layout is ready.
struct LayoutOffset {
    LayoutId id;
    operator uint32_t() const { return LayoutValue(id); }
};
// The same for the two window fields the game doesn't reflect (WindowMemberOffset, WindowStateOffset).
struct WindowOffset {
    uint32_t (*get)();
    operator uint32_t() const { return get(); }
};

// True once every entry has been found.
bool LayoutReady();
// True once a walk has run and the layout still isn't complete (the screen leaves windows alone meanwhile).
bool LayoutFailed();
// Walks from the live equipment window (Equip_C), logs one line ("layout: N of N found, ..., all equal to 1.005" or
// what differs and what is missing), and returns LayoutReady(). Once ready, later calls return at once. A walk that
// missed something is tried again on another window, or on the same one 120 calls later, up to 6 walks a session.
bool LayoutResolveFrom(const void* window);
// One line for status(): "layout ready (N entries, ...)" or what is missing.
const char* LayoutStatus();

#ifdef RUI_TESTING
// Tests that build fake windows at the 1.005 offsets: every value set to its expect, and ready.
void SetLayoutToExpectedForTesting();
void ResetLayoutForTesting();
#endif

}  // namespace rui
