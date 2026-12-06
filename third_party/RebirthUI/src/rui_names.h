// FName text without UE4SS: the game's own name pool (FNamePool), at the address the site table gives (rui_names.cpp).
// Used by pages to compare key names (swallow_keys) and to check a cell's class.
//
// The pool is a static object: the allocator's lock (8 bytes), current block and byte cursor (4 each), then a table of
// 8192 block pointers at +0x10. This game's FName::ToString decodes an entry the way tools/find_sites.py pins:
// comparison index = (block << 16) | (offset / 4); 4 bytes the decode skips, a 2-byte header (bIsWide:1,
// LowercaseProbeHash:5, Len:10) at +4, and the characters at +6. The pool is trusted only when index 0 decodes to
// "None" and UEndEquipWindow's class name decodes to "EndEquipWindow", checked once; every read runs under SEH.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace rui {

constexpr int kNameMaxBlocks = 8192;
constexpr uint32_t kNameStride = 4;          // bytes per index step in a block
constexpr uint32_t kNameHeader = 4;          // the header's offset in an entry (its characters follow it)
constexpr uint32_t kNameBlocksAt = 0x10;     // the block table's offset in the pool

struct NamePool {
    const uint64_t* blocks;   // the block table (null: not found)
};

// The pool at `pool`, accepted when index 0 decodes to "None" and `check_index` to `check_text`. Read only; under SEH.
bool NamePoolAt(const uint8_t* pool, uint32_t check_index, const char* check_text, NamePool* out);

// The text of a comparison index (ANSI entries only; a wide entry or a bad index gives false), with "_<n-1>" for a
// nonzero number as FName::ToString does.
bool DecodeName(const NamePool& pool, uint32_t index, uint32_t number, char* out, size_t out_size);

// The pool for this process, from the site table, cross-checked with UEndEquipWindow's class name (the class must
// exist), once. Null pool (blocks == null) when it doesn't check out (logged).
const NamePool& GameNamePool();

#ifdef RUI_TESTING
void SetNamePoolForTesting(const NamePool* pool);
#endif

}  // namespace rui
