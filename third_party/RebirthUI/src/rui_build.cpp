// Which game build is running, its sites (resolved at runtime, rui_resolve.h), and whether this copy can serve it.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "rui_internal.h"
#include "rui_build.h"
#include "rui_resolve.h"
#include "rui_sites.h"

namespace rui {
namespace {

struct Known {
    const char* name;
    uint32_t timestamp, image_size;
    BuildId id;
};

// Builds proven in the game; only their names come from here, never their sites.
const Known kKnown[] = {
    {"steam-1.005", 0x6A16CED2u, 0x099D9000u, BuildSteam105},
    {"epic-1.005", 0x6A176A26u, 0x099D9000u, BuildEpic105},
};

BuildInfo g_info;
BuildSites g_sites;
const BuildInfo* g_build = nullptr;
bool g_checked = false;
char g_build_why[192] = "";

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
    const auto* base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    g_info.id = NameImage(base, g_info.name, sizeof g_info.name, &g_info.timestamp, &g_info.image_size);
    ResolveReport report;
    char sub[160] = "";
    if (!ResolveSites(base, ImageNames(base), &g_sites, &report, sub, sizeof sub)) {
        snprintf(why, why_size, "%s: a site wasn't found: %s", g_info.name, sub);
        Log("sites on %s: not resolved: %s", g_info.name, sub);
        return nullptr;
    }
    g_info.sites = &g_sites;
    CopyText(g_info.how, sizeof g_info.how, report.how);
    CopyText(g_info.brief, sizeof g_info.brief, report.brief);
    Log("sites on %s: resolved in %.0f ms: %s", g_info.name, report.ms, report.how);
    return &g_info;
}

}  // namespace

BuildId NameImage(const uint8_t* base, char* name, size_t name_size, uint32_t* timestamp, uint32_t* image_size)
{
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const uint32_t stamp = nt->FileHeader.TimeDateStamp, size = nt->OptionalHeader.SizeOfImage;
    if (timestamp) *timestamp = stamp;
    if (image_size) *image_size = size;
    for (const Known& k : kKnown)
        if (k.timestamp == stamp && k.image_size == size) {
            CopyText(name, name_size, k.name);
            return k.id;
        }
    snprintf(name, name_size, "build %08X/%08X", stamp, size);
    return BuildOther;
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
