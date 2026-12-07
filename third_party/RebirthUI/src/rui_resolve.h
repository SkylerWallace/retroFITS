// 1.3.0: finds every site in the exe image at runtime, on any build, instead of a per-build table (docs/PLAN-1.3.0.md).
//
// Two layers:
//   - Names (NameLayer): the game's own registration tables in the image. Natives tables ({name, exec thunk} pairs)
//     and function link info ({constructor, name} pairs), found by function name (src/rui_resolve_names.cpp); the name
//     pool and FReply::Handled through three of the address map's rebirth_addr 2.0 rules (namespace rui_addr).
//   - Code shape (here): what only RebirthUI needs, read from the code the names lead to. UEndEquipWindow's vtable from its
//     StaticClass's InternalConstructor, the ProcessEvent/key/tick/refresh slots, Virtual_Back's FName, the window's
//     member and state offsets.
// The result is a BuildSites (rui_sites.h), so CheckSitesAt, PlanHooks and ApplyHooks run on it as on the old tables.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "rui_sites.h"

namespace rui {

struct NativesTable {
    uint32_t table_rva = 0;   // the first {name, thunk} pair
    uint32_t count = 0;
    uint32_t lea_rva = 0;     // the registrar's `lea reg, [rip+table]` (StaticClass is the call just before it)
};

struct Constructor {
    uint32_t create_rva = 0;  // the UFunction's constructor (function link info)
    uint32_t load_rva = 0;    // its `mov rax, [rip+C]`
    uint32_t cache_rva = 0;   // C: the UFunction pointer once built
};

// The name layer RebirthUI asks; src/rui_resolve_names.cpp implements it over rebirth_addr. All RVAs in the image at base.
class NameLayer {
public:
    virtual ~NameLayer() = default;
    // The natives table holding `name` and every name in also[] (null-terminated; may be null).
    virtual bool Natives(const char* name, const char* const* also, NativesTable* out, char* why, size_t why_size) = 0;
    // The constructor of UFunction `name` in the function link info of the class whose link info holds every name in
    // ident[] (null-terminated).
    virtual bool Function(const char* const* ident, const char* name, Constructor* out, char* why, size_t why_size) = 0;
    // The static FNamePool and its getter's `lea rax, [rip+P]`.
    virtual bool NamePool(uint32_t* lea_rva, uint32_t* pool_rva, char* why, size_t why_size) = 0;
    virtual bool ReplyHandled(uint32_t* rva, char* why, size_t why_size) = 0;
    // One line on how the names were found (map, scan, tables), for the log.
    virtual const char* How() const = 0;
};

struct ResolveReport {
    char how[640] = "";        // per site, how it was found (the log line)
    char brief[96] = "";       // the short form for status()
    double ms = 0;
};

// Resolves every site in the image mapped at base. On failure, why names the first site that couldn't be found.
bool ResolveSites(const uint8_t* base, NameLayer& names, BuildSites* out, ResolveReport* report, char* why,
                  size_t why_size);

// The production name layer (rebirth_addr), bound to the image at base.
NameLayer& ImageNames(const uint8_t* base);

}  // namespace rui
