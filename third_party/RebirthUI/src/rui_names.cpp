// FName text from the game's own name pool (see rui_names.h).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "rui_internal.h"
#include "rui_build.h"
#include "rui_names.h"
#include "rui_sites.h"

namespace rui {
namespace {

constexpr uint32_t kBlockBytes = kNameStride * 65536u;   // 64K index steps per block
constexpr uint32_t kNameOffset = 0x18;                    // UObjectBase::NamePrivate
constexpr int kMaxNameChars = 1023;                       // FNameEntryHeader::Len is 10 bits

// The entry's characters (ANSI only), under SEH.
bool ReadEntry(const uint64_t* blocks, uint32_t index, char* out, size_t out_size, int* len_out)
{
    const uint32_t block = index >> 16, offset = (index & 0xffffu) * kNameStride;
    if (block >= uint32_t(kNameMaxBlocks) || !out || out_size == 0) return false;
    __try {
        const auto* base = reinterpret_cast<const volatile uint8_t*>(blocks[block]);
        if (!base) return false;
        const uint32_t at = offset + kNameHeader;
        const uint16_t header = uint16_t(base[at] | (base[at + 1] << 8));
        if (header & 1u) return false;                 // wide entry: no key or class name the framework compares
        const int len = header >> 6;
        if (len <= 0 || len > kMaxNameChars || at + 2u + uint32_t(len) > kBlockBytes || size_t(len) >= out_size)
            return false;
        for (int i = 0; i < len; ++i) out[i] = char(base[at + 2u + uint32_t(i)]);
        out[len] = 0;
        *len_out = len;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Decodes(const uint64_t* blocks, uint32_t index, const char* want)
{
    char text[128];
    int len = 0;
    return ReadEntry(blocks, index, text, sizeof text, &len) && strcmp(text, want) == 0;
}

NamePool g_pool{};
bool g_searched = false;
#ifdef RUI_TESTING
const NamePool* g_test_pool = nullptr;
#endif

}  // namespace

bool NamePoolAt(const uint8_t* pool, uint32_t check_index, const char* check_text, NamePool* out)
{
    if (!out) return false;
    out->blocks = nullptr;
    if (!pool || !check_text) return false;
    const auto* blocks = reinterpret_cast<const uint64_t*>(pool + kNameBlocksAt);
    if (!Decodes(blocks, 0, "None") || !Decodes(blocks, check_index, check_text)) return false;
    out->blocks = blocks;
    return true;
}

bool DecodeName(const NamePool& pool, uint32_t index, uint32_t number, char* out, size_t out_size)
{
    if (!pool.blocks) return false;
    int len = 0;
    if (!ReadEntry(pool.blocks, index, out, out_size, &len)) return false;
    if (number) {
        const int n = snprintf(out + len, out_size - size_t(len), "_%u", number - 1);
        if (n < 0 || size_t(len + n) >= out_size) return false;
    }
    return true;
}

const NamePool& GameNamePool()
{
#ifdef RUI_TESTING
    if (g_test_pool) return *g_test_pool;
    return g_pool;     // the test exe has no game image
#else
    if (g_searched) return g_pool;
    const BuildInfo* build = CurrentBuild();
    if (!build || !build->sites) { g_searched = true; return g_pool; }
    auto* base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    // the class name is the cross-check: wait for the class (a page only opens once the window exists)
    uint32_t class_index = 0;
    __try {
        const auto* cls = *reinterpret_cast<const uint8_t* const volatile*>(base + build->sites->class_rva);
        if (!cls) return g_pool;
        class_index = *reinterpret_cast<const volatile uint32_t*>(cls + kNameOffset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_searched = true;
        return g_pool;
    }
    g_searched = true;
    if (NamePoolAt(base + build->sites->name_pool_rva, class_index, "EndEquipWindow", &g_pool))
        Log("name pool: at image+0x%x (index 0 \"None\", EndEquipWindow's class name checked)", build->sites->name_pool_rva);
    else
        Log("name pool: image+0x%x doesn't decode \"None\" and EndEquipWindow's class name; key names can't be compared",
            build->sites->name_pool_rva);
    return g_pool;
#endif
}

#ifdef RUI_TESTING
void SetNamePoolForTesting(const NamePool* pool) { g_test_pool = pool; }
#endif

}  // namespace rui
