// FName text without UE4SS: the game's own name pool (UE 4.26 FNamePool), found by what it decodes rather than by an
// address (rui_names.cpp). Used by pages to compare key names (swallow_keys) and to check a cell's class.
//
// The pool's block table is a static array of 8192 block pointers inside the game image's writable data, after the
// allocator's lock (8 bytes), current block and byte cursor (4 each). An FName's comparison index is (block << 16) |
// (offset / 2); each entry is a 2-byte header (bIsWide:1, LowercaseProbeHash:5, Len:10) and its characters. The table
// is accepted only when index 0 decodes to "None" and a known index decodes to its known text (UEndEquipWindow's class
// name), checked once; every read runs under SEH.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace rui {

constexpr int kNameMaxBlocks = 8192;

struct NamePool {
    const uint64_t* blocks;   // the block table (null: not found)
};

// Searches [begin, end) (8-aligned qwords) for the block table that decodes index 0 to "None" and `check_index` to
// `check_text`. Read only; under SEH.
bool FindNamePool(const uint8_t* begin, const uint8_t* end, uint32_t check_index, const char* check_text, NamePool* out);

// The text of a comparison index (ANSI entries only; a wide entry or a bad index gives false), with "_<n-1>" for a
// nonzero number as FName::ToString does.
bool DecodeName(const NamePool& pool, uint32_t index, uint32_t number, char* out, size_t out_size);

// The pool for this process: searched once in the game image's writable sections, cross-checked with UEndEquipWindow's
// class name (the class must exist). Logged with its cost. Null pool (blocks == null) when not found.
const NamePool& GameNamePool();

#ifdef RUI_TESTING
void SetNamePoolForTesting(const NamePool* pool);
#endif

}  // namespace rui
