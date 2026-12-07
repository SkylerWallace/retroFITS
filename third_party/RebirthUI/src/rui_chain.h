// The gear chain beside the character on Materia & Equipment (UEndEquipWindow::MemberEquipList): the game's weapon,
// armour and accessory entries on a curve, then one entry per framework row that has one for the member shown (1.2).
#pragma once
#include <stdint.h>
#include "rui_panels.h"
#include "rui_registry.h"

namespace rui {

// An entry the framework made: a new instance of the game's own entry widget, in the same canvas.
struct ChainEntryState {
    void* widget;
    void* slot;
    uint32_t handle;           // the row it shows (0: hidden)
    int32_t member;            // the member it was painted for
    long seq;                  // the row's chain record as painted
    Vec2 spot;                 // where it was placed
    uint8_t shown;
};

struct ChainState {
    void* list;                // the chain widget these entries belong to
    uint8_t refused;           // logged once for this list: it isn't as the header dump has it
    int32_t made;
    ChainEntryState entries[kMaxRows];
};

// Shows each row's entry for the window's member, after the game's entries and any another mod added, in the rows'
// order; hides the framework's entries no row needs. Reads memory and calls the game only for what changed.
void ChainUpdate(Registry* r, ChainState* st, void* window);

}  // namespace rui
