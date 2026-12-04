// FName text from the game's own name pool (see rui_names.h).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <stdio.h>
#include <string.h>
#include "rui_internal.h"
#include "rui_build.h"
#include "rui_names.h"
#include "rui_sites.h"

namespace rui {
namespace {

constexpr uint32_t kBlockBytes = 2u * 65536u;     // FNameEntryAllocator: 64K entries of stride 2 per block
constexpr uint32_t kNameOffset = 0x18;            // UObjectBase::NamePrivate
constexpr int kMaxNameChars = 1023;               // FNameEntryHeader::Len is 10 bits

// The entry's characters (ANSI only), under SEH. Header: bIsWide:1, LowercaseProbeHash:5, Len:10 (UE 4.26).
bool ReadEntry(const uint64_t* blocks, uint32_t index, char* out, size_t out_size, int* len_out)
{
    const uint32_t block = index >> 16, offset = (index & 0xffffu) * 2u;
    if (block >= uint32_t(kNameMaxBlocks) || !out || out_size == 0) return false;
    __try {
        const auto* base = reinterpret_cast<const volatile uint8_t*>(blocks[block]);
        if (!base) return false;
        const uint16_t header = uint16_t(base[offset] | (base[offset + 1] << 8));
        if (header & 1u) return false;                 // wide entry: no key or class name the framework compares
        const int len = header >> 6;
        if (len <= 0 || len > kMaxNameChars || offset + 2u + uint32_t(len) > kBlockBytes || size_t(len) >= out_size)
            return false;
        for (int i = 0; i < len; ++i) out[i] = char(base[offset + 2u + uint32_t(i)]);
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

// A block table at p: the allocator's current block and cursor before it are in range, blocks 0..current are set and
// the next is empty (the table is filled in order). Reads only below end (the table's unused tail may never have been
// touched, so it needn't be in the range).
bool LooksLikeTable(const uint8_t* p, const uint8_t* end)
{
    const uint32_t current = *reinterpret_cast<const uint32_t*>(p - 8);
    const uint32_t cursor = *reinterpret_cast<const uint32_t*>(p - 4);
    if (current >= uint32_t(kNameMaxBlocks) - 1 || cursor > kBlockBytes) return false;
    if (p + 8u * (current + 2u) > end) return false;
    const auto* blocks = reinterpret_cast<const uint64_t*>(p);
    if (blocks[0] == 0 || (blocks[0] >> 47) != 0 || blocks[current] == 0) return false;
    return blocks[current + 1] == 0;
}

bool ScanRange(const uint8_t* begin, const uint8_t* end, uint32_t check_index, const char* check_text, NamePool* out)
{
    auto first = reinterpret_cast<uintptr_t>(begin) + 16;
    first = (first + 7) & ~uintptr_t(7);
    if (reinterpret_cast<uintptr_t>(end) < first + 16) return false;
    const uintptr_t last = reinterpret_cast<uintptr_t>(end) - 16;
    __try {
        for (uintptr_t p = first; p <= last; p += 8) {
            const auto* at = reinterpret_cast<const uint8_t*>(p);
            if (!LooksLikeTable(at, end)) continue;
            const auto* blocks = reinterpret_cast<const uint64_t*>(at);
            if (Decodes(blocks, 0, "None") && Decodes(blocks, check_index, check_text)) {
                out->blocks = blocks;
                return true;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return false;
}

#ifndef RUI_TESTING
// Scans only the pages already in the working set, in runs of resident pages: the table is written at start-up, so it
// is resident, and reading the never-touched part of the image's zero-filled data (tens of MB) would fault it all in.
// Falls back to the whole range when the working set can't be read. Returns the pages read.
int ScanResident(const uint8_t* begin, const uint8_t* end, uint32_t check_index, NamePool* out)
{
    constexpr size_t kPage = 4096, kBatch = 2048;
    static PSAPI_WORKING_SET_EX_INFORMATION info[kBatch];     // game thread only, once
    begin = reinterpret_cast<const uint8_t*>(reinterpret_cast<uintptr_t>(begin) & ~uintptr_t(kPage - 1));
    int pages = 0;
    const uint8_t* run = nullptr;    // start of the current run of resident pages
    for (const uint8_t* at = begin; at < end && !out->blocks;) {
        size_t n = 0;
        for (; n < kBatch && at + n * kPage < end; ++n) info[n].VirtualAddress = const_cast<uint8_t*>(at + n * kPage);
        if (!QueryWorkingSetEx(GetCurrentProcess(), info, DWORD(n * sizeof info[0]))) {
            const int all = int((end - begin) / kPage);
            ScanRange(begin, end, check_index, "EndEquipWindow", out);
            return all;
        }
        for (size_t k = 0; k < n && !out->blocks; ++k) {
            const uint8_t* page = at + k * kPage;
            if (info[k].VirtualAttributes.Valid) {
                if (!run) run = page;
                ++pages;
                continue;
            }
            if (run) ScanRange(run, page, check_index, "EndEquipWindow", out);
            run = nullptr;
        }
        at += n * kPage;
    }
    if (run && !out->blocks) ScanRange(run, end, check_index, "EndEquipWindow", out);
    return pages;
}
#endif

NamePool g_pool{};
bool g_searched = false;
#ifdef RUI_TESTING
const NamePool* g_test_pool = nullptr;
#endif

}  // namespace

bool FindNamePool(const uint8_t* begin, const uint8_t* end, uint32_t check_index, const char* check_text, NamePool* out)
{
    if (!begin || !end || !check_text || !out) return false;
    out->blocks = nullptr;
    return ScanRange(begin, end, check_index, check_text, out);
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
    LARGE_INTEGER t0, t1, f;
    QueryPerformanceCounter(&t0);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    int pages = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections && !g_pool.blocks; ++i, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_WRITE)) continue;
        const uint8_t* begin = base + sec->VirtualAddress;
        pages += ScanResident(begin, begin + sec->Misc.VirtualSize, class_index, &g_pool);
    }
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&f);
    const double ms = double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(f.QuadPart);
    if (g_pool.blocks)
        Log("name pool: block table at image+0x%llx (index 0 \"None\", EndEquipWindow's class name checked), %d "
            "resident pages read, %.1f ms",
            static_cast<unsigned long long>(reinterpret_cast<const uint8_t*>(g_pool.blocks) - base), pages, ms);
    else
        Log("name pool: not found in the image's writable data (%d resident pages read, %.1f ms); key names can't be "
            "compared", pages, ms);
    return g_pool;
#endif
}

#ifdef RUI_TESTING
void SetNamePoolForTesting(const NamePool* pool) { g_test_pool = pool; }
#endif

}  // namespace rui
