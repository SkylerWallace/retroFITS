// Which game build is running, and whether this copy can serve it.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "rui_internal.h"
#include "rui_build.h"
#include "rui_sites.h"

namespace rui {
namespace {

const BuildInfo* g_build = nullptr;
bool g_checked = false;
char g_build_why[128] = "";

// Known builds: the exe's PE timestamp and image size, and its site table (rui_sites.cpp).
const BuildInfo kBuilds[] = {
    {"steam-1.005", 0x6A16CED2u, 0x099D9000u, BuildSteam105, &kSteam105Sites},
    {"epic-1.005", 0x6A176A26u, 0x099D9000u, BuildEpic105, &kEpic105Sites},
};

const BuildInfo* Identify(char* why, size_t why_size)
{
    wchar_t path[MAX_PATH];
    const DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    const wchar_t* name = len ? wcsrchr(path, L'\\') : nullptr;
    name = name ? name + 1 : path;
    if (_wcsicmp(name, L"ff7rebirth_.exe") != 0) {
        CopyText(why, why_size, "not the FINAL FANTASY VII REBIRTH game process");
        return nullptr;
    }
    return IdentifyImage(reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr)), why, why_size);
}

}  // namespace

const BuildInfo* IdentifyImage(const uint8_t* base, char* why, size_t why_size)
{
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) { CopyText(why, why_size, "unreadable exe header"); return nullptr; }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) { CopyText(why, why_size, "unreadable exe header"); return nullptr; }
    const uint32_t stamp = nt->FileHeader.TimeDateStamp, size = nt->OptionalHeader.SizeOfImage;
    for (const auto& b : kBuilds)
        if (b.timestamp == stamp && b.image_size == size) return &b;
    snprintf(why, why_size, "unknown game build (timestamp %08X, image %08X)", stamp, size);
    return nullptr;
}

const BuildInfo* CurrentBuild()
{
    if (!g_checked) {
        g_build = Identify(g_build_why, sizeof g_build_why);
        g_checked = true;
    }
    return g_build;
}

const char* CurrentBuildName()
{
    const BuildInfo* b = CurrentBuild();
    return b ? b->name : "";
}

bool CheckEligible(char* why, size_t why_size)
{
#ifdef RUI_TESTING
    if (g_test_eligible >= 0) {
        CopyText(why, why_size, g_test_eligible ? "" : g_test_why);
        return g_test_eligible != 0;
    }
#endif
    const BuildInfo* b = CurrentBuild();
    if (!b) { CopyText(why, why_size, g_build_why); return false; }
    return CheckSites(*b, why, why_size);
}

}  // namespace rui
