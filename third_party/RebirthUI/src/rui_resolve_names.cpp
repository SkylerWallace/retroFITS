// RebirthUI's name layer (rui_resolve.h): the game's own registration tables in the image, by function name.
// The C++ form of tools/find_sites.py's name steps:
//   - natives tables: {const char* name, exec thunk} pairs, registered by code that loads the table with `lea` and its
//     entry count with a `mov` just after;
//   - function link info: {UFunction constructor, const char* name} pairs; a constructor loads its cache C with
//     `mov rax, [rip+C]` and passes FFunctionParams (`lea rdx, [rip+P]`) whose NameUTF8 (+0x10) is the same name;
//     a class's run is the one holding all of the class's identifying names.
// Pattern sites go through the address map's rebirth_addr 2.0 (rui_addr.h): its rules for FName::ToString, the static
// FNamePool and FReply::Handled, run together once (run_rules: three rules, not the map's whole batch). The name pool
// comes from FName::ToString's getter call and must equal the map's FNamePool; FReply::Handled must hold its whole body.
// One pass over .rdata finds every pointer to the wanted names; each table search is one pass over .text.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rui_resolve.h"
#include "rui_scan.h"
#include "rui_x64.h"
#include "rui_addr.h"

namespace rui {
namespace {

// Every name RebirthUI asks for (functions and class-identifying names); the .rdata pass indexes pointers to these.
const char* const kNames[] = {
    "OnEquipCategorySetupItem", "OnEquipCategorySelectedIndexChanged", "OnEquipCategoryPressedItem",
    "OnEquipCategoryMeasureItem", "OnEquipIdListSetupItem", "OnEquipIdListSelectedIndexChanged",
    "OnEquipIdListPressedItem", "OnEquipIdListMeasureItem", "OnMemberListSelectedIndexChanged",
    "SetHasVariableSizeItem", "SetCullingBoundsExtension", "ScrollWidgetIntoView", "SetPadding", "SetDesiredCount",
    "GetChildAt", "SetItemCount", "RefreshItems", "SetSelectedIndex", "RefreshItem", "GetScrollOffset",
    "SetColoredButtons", "SetLeftAlignedCenter", "SetAutoUpdateButtons", "SetText",
    "SetSimpleMode", "SetSize", "SetColorAndOpacity",
    "SetRenderTransformPivot", "RemoveFromParent", "SetToolTipText", "ForceLayoutPrepass", "SetVisibility",
    "SetRenderScale", "SetRenderOpacity", "SetRenderTranslation", "SetClipping", "GetCachedGeometry", "GetDesiredSize",
    "SetXAngle", "SetYAngle", "SetLayout", "SetAutoSize",
    "SetProjectionMode", "SetFieldOfView", "AddChildToCanvas",
    "SetInputMode_UIOnlyEx", "CreateDragDropOperation", "Create",
    "SetForegroundColor", "SetDesiredSizeInViewport", "PlayAnimation",
};
constexpr int kNameCount = int(sizeof kNames / sizeof kNames[0]);
constexpr int kMaxPointers = 64;    // per name
// The functions whose natives tables RebirthUI asks for (one pass over .text finds them all).
const char* const kNativesNames[] = {"OnEquipCategorySetupItem", "SetItemCount"};

// FReply::Handled's whole body (Materia Loadouts' ReplyHandledBytes; find_sites.py REPLY_HANDLED).
const char kReplyHandled[] =
    "33 C0 C6 01 01 48 89 41 08 48 89 41 10 88 41 20 48 89 41 28 48 89 41 30 48 89 41 38 48 89 41 40 48 89 41 48 48 "
    "89 41 50 48 89 41 58 48 89 41 60 48 89 41 68 48 89 41 70 48 89 41 78 48 89 81 80 00 00 00 48 89 81 88 00 00 00 "
    "48 89 81 90 00 00 00 48 89 81 98 00 00 00 48 89 81 A0 00 00 00 48 89 81 A8 00 00 00 48 8B C1 81 A1 B4 00 00 00 "
    "00 FF FF FF C7 81 B0 00 00 00 02 07 02 00 C3";
// The name pool's getter (find_sites.py NAME_POOL_GETTER): FName::ToString calls it before it decodes an entry.
const char kNamePoolGetter[] =
    "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 80 3D ?? ?? ?? ?? 00 0F 84 ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 83 C4 28 C3";
constexpr uint32_t kNamePoolLea = 26;

struct Sec {
    uint32_t rva = 0, size = 0;
    bool In(uint32_t r, uint32_t n = 1) const { return size && r >= rva && uint64_t(r) + n <= uint64_t(rva) + size; }
};

class ImageNameLayer final : public NameLayer {
public:
    void Bind(const uint8_t* base)
    {
        base_ = base;
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        size_ = nt->OptionalHeader.SizeOfImage;
        text_ = rdata_ = data_ = Sec{};
        const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
        for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) {
            if (memcmp(s->Name, ".text", 6) == 0) text_ = {s->VirtualAddress, s->Misc.VirtualSize};
            else if (memcmp(s->Name, ".rdata", 7) == 0) rdata_ = {s->VirtualAddress, s->Misc.VirtualSize};
            else if (memcmp(s->Name, ".data", 6) == 0) data_ = {s->VirtualAddress, s->Misc.VirtualSize};
        }
        indexed_ = false;
        natives_scanned_ = false;
        hits_used_ = 0;
        memset(count_, 0, sizeof count_);
        runs_used_ = 0;
        pool_how_ = reply_how_ = "not asked";
        rules_run_ = false;
        rui_addr::bind_module(reinterpret_cast<uintptr_t>(base));
    }

    bool Natives(const char* name, const char* const* also, NativesTable* out, char* why, size_t why_size) override
    {
        const int n = Index(name);
        if (n < 0) return Fail(why, why_size, "not a name this layer indexes");
        if (!natives_scanned_) ScanNatives();
        int found = 0;
        for (int h = 0; h < hits_used_; ++h) {
            const Hit& hit = hits_[h];
            if (hit.name != n || !HasAll(hit.table, hit.count, also)) continue;
            if (found && out->table_rva == hit.table) continue;
            ++found;
            *out = {hit.table, hit.count, hit.lea};
        }
        if (found != 1) return Fail(why, why_size, "%d registered natives tables hold it", found);
        return true;
    }

    bool Function(const char* const* ident, const char* name, Constructor* out, char* why, size_t why_size) override
    {
        uint32_t base = 0, count = 0;
        if (!LinkRun(ident, &base, &count, why, why_size)) return false;
        const int n = Index(name);
        if (n < 0) return Fail(why, why_size, "not a name this layer indexes");
        int found = 0;
        for (int k = 0; k < count_[n]; ++k) {
            Constructor c;
            const uint32_t entry = ptrs_[n][k] - 8;
            if (entry < base || entry >= base + 16 * count || !ConstructorAt(ptrs_[n][k], &c)) continue;
            ++found;
            *out = c;
        }
        if (found != 1) return Fail(why, why_size, "%d constructors in the class's function link info", found);
        return true;
    }

    bool NamePool(uint32_t* lea_rva, uint32_t* pool_rva, char* why, size_t why_size) override
    {
        RunRules();
        const rui_addr::Result& to_string = rules_[kRuleToString];
        if (!to_string) return Fail(why, why_size, "FName::ToString: %s", to_string.detail);
        const uint32_t fn = uint32_t(to_string.address - reinterpret_cast<uintptr_t>(base_));
        uint32_t getter = 0;
        for (uint32_t at = fn; at < fn + 0x80 && !getter;) {
            Insn i;
            if (!Decode(base_ + at, 15, &i)) break;
            if (i.map == 0 && i.op == 0xE8) {
                const uint32_t target = uint32_t(int64_t(at) + i.len + i.imm);
                if (text_.In(target, 40) && rui_addr::pattern_at(reinterpret_cast<uintptr_t>(base_ + target), kNamePoolGetter))
                    getter = target;
            }
            at += i.len;
        }
        if (!getter) return Fail(why, why_size, "FName::ToString calls no pool getter");
        const uint32_t lea = getter + kNamePoolLea;
        int32_t d;
        memcpy(&d, base_ + lea + 3, 4);
        const uint32_t pool = uint32_t(int64_t(lea) + 7 + d);
        if (!data_.In(pool, 8)) return Fail(why, why_size, "the pool isn't in .data");
        const rui_addr::Result& map_pool = rules_[kRulePool];
        if (!map_pool) return Fail(why, why_size, "the map's FNamePool: %s", map_pool.detail);
        if (map_pool.address != reinterpret_cast<uintptr_t>(base_ + pool))
            return Fail(why, why_size, "FName::ToString's pool 0x%X isn't the map's FNamePool 0x%X", pool,
                        unsigned(map_pool.address - reinterpret_cast<uintptr_t>(base_)));
        *lea_rva = lea;
        *pool_rva = pool;
        pool_how_ = "rules, equal";
        return true;
    }

    bool ReplyHandled(uint32_t* rva, char* why, size_t why_size) override
    {
        RunRules();
        const rui_addr::Result& r = rules_[kRuleReply];
        if (!r) return Fail(why, why_size, "%s", r.detail);
        if (!rui_addr::pattern_at(r.address, kReplyHandled)) return Fail(why, why_size, "its bytes differ");
        *rva = uint32_t(r.address - reinterpret_cast<uintptr_t>(base_));
        reply_how_ = "rule, bytes checked";
        return true;
    }

    const char* How() const override
    {
        snprintf(how_, sizeof how_,
                 "natives and function link info from the image's tables; name pool via FName::ToString (%s); "
                 "FReply::Handled (%s); rebirth_addr %d.%d.%d, its build %s",
                 pool_how_, reply_how_, rui_addr::kVersionMajor, rui_addr::kVersionMinor, rui_addr::kVersionPatch,
                 rui_addr::build_name(rui_addr::current_build()));
        return how_;
    }

private:
    static bool Fail(char* why, size_t why_size, const char* fmt, ...)
    {
        if (why && why_size) {
            va_list ap;
            va_start(ap, fmt);
            vsnprintf(why, why_size, fmt, ap);
            va_end(ap);
        }
        return false;
    }

    // The map's rules for the three pattern entries, run once per bound image.
    void RunRules()
    {
        if (rules_run_) return;
        rules_run_ = true;
        static const char* const kEntries[kRuleCount] = {"ue.FName.ToString", "ue.FNamePool", "ue.FReply.Handled"};
        const char* rules[kRuleCount] = {};
        for (int k = 0; k < kRuleCount; ++k)
            for (size_t e = 0; e < rui_addr::entry_count() && !rules[k]; ++e)
                if (strcmp(rui_addr::entry_name(e), kEntries[k]) == 0) rules[k] = rui_addr::entry_rule(e);
        for (int k = 0; k < kRuleCount; ++k)
            if (!rules[k]) { rules_[k] = rui_addr::Result{}; rules_[k].detail = "not in the map"; }
        // Every one of these rules starts from a string or pattern of its own (no other entry), so this doesn't run the
        // map's whole batch.
        const char* run[kRuleCount];
        int idx[kRuleCount], n = 0;
        for (int k = 0; k < kRuleCount; ++k)
            if (rules[k]) { run[n] = rules[k]; idx[n++] = k; }
        rui_addr::Result out[kRuleCount];
        rui_addr::run_rules(run, size_t(n), out);
        for (int k = 0; k < n; ++k) rules_[idx[k]] = out[k];
    }

    uint64_t Q(uint32_t rva) const { uint64_t v; memcpy(&v, base_ + rva, 8); return v; }
    uint32_t Rva(uint64_t value) const
    {
        const uint64_t b = reinterpret_cast<uint64_t>(base_);
        return value > b && value - b < size_ ? uint32_t(value - b) : 0;
    }

    // One pass over .text for every natives table that could hold one of kNativesNames: the pairs naming each, every
    // table start at or before each pair (the run of pairs back to its start), and the `lea r64, [rip+start]` that
    // loads it followed within four instructions by the entry count.
    void ScanNatives()
    {
        natives_scanned_ = true;
        hits_used_ = 0;
        static uint32_t cands[4096], owner[4096];
        static int owner_name[4096];
        int nc = 0;
        for (const char* name : kNativesNames) {
            const int n = Index(name);
            for (int k = 0; n >= 0 && k < count_[n]; ++k) {
                const uint32_t p = ptrs_[n][k];
                if (!IsPair(p, true)) continue;
                for (uint32_t b = p; IsPair(b, true) && nc < 4096; b -= 16) {
                    cands[nc] = b;
                    owner[nc] = p;
                    owner_name[nc] = n;
                    ++nc;
                }
            }
        }
        if (!nc) return;
        for (int a = 1; a < nc; ++a)    // sorted for the lookups; a start may come from two pairs (keep both)
            for (int b = a; b > 0 && cands[b - 1] > cands[b]; --b) {
                const uint32_t c = cands[b]; cands[b] = cands[b - 1]; cands[b - 1] = c;
                const uint32_t o = owner[b]; owner[b] = owner[b - 1]; owner[b - 1] = o;
                const int w = owner_name[b]; owner_name[b] = owner_name[b - 1]; owner_name[b - 1] = w;
            }
        const uint8_t* t = base_ + text_.rva;
        ScanLeaRip(t, text_.size, [&](size_t i) {
            int32_t d;
            memcpy(&d, t + i + 3, 4);
            const uint32_t lea = text_.rva + uint32_t(i);
            const int64_t target = int64_t(lea) + 7 + d;
            if (target < int64_t(cands[0]) || target > int64_t(cands[nc - 1])) return;
            int lo = 0, hi = nc;
            while (lo < hi) { const int mid = (lo + hi) / 2; if (int64_t(cands[mid]) < target) lo = mid + 1; else hi = mid; }
            for (int c = lo; c < nc && int64_t(cands[c]) == target && hits_used_ < kMaxHits; ++c)
                if (const uint32_t count = CountAfter(lea, cands[c], owner[c]))
                    hits_[hits_used_++] = {cands[c], count, lea, owner_name[c]};
        });
    }

    // A NUL-terminated name of letters, digits and '_' (find_sites.py cstr), in .rdata.
    const char* CStr(uint32_t rva) const
    {
        if (!rdata_.In(rva, 2)) return nullptr;
        const char* s = reinterpret_cast<const char*>(base_ + rva);
        int len = 0;
        for (; len < 128 && rdata_.In(rva + len); ++len) {
            const unsigned char c = static_cast<unsigned char>(s[len]);
            if (!c) break;
            if (c < 48 || c >= 123) return nullptr;
        }
        return len > 0 && len < 128 && !s[len] ? s : nullptr;
    }

    // {name, function} (name_first) or {function, name}: a name string in .rdata and a pointer into .text.
    bool IsPair(uint32_t rva, bool name_first) const
    {
        if (!rdata_.In(rva, 16)) return false;
        const uint32_t name = Rva(Q(name_first ? rva : rva + 8)), fn = Rva(Q(name_first ? rva + 8 : rva));
        return CStr(name) && text_.In(fn);
    }

    int Index(const char* name)
    {
        if (!indexed_) BuildIndex();
        for (int k = 0; k < kNameCount; ++k)
            if (strcmp(kNames[k], name) == 0) return k;
        return -1;
    }

    // One pass over .rdata: every 8-aligned pointer to a string that is one of kNames.
    void BuildIndex()
    {
        indexed_ = true;
        uint32_t hash[kNameCount];
        for (int k = 0; k < kNameCount; ++k) hash[k] = Hash(kNames[k]);
        for (uint32_t at = (rdata_.rva + 7) & ~7u; at + 8 <= rdata_.rva + rdata_.size; at += 8) {
            const uint32_t target = Rva(Q(at));
            if (!rdata_.In(target, 2)) continue;
            const char* s = reinterpret_cast<const char*>(base_ + target);
            if (s[0] < 'A' || s[0] > 'Z') continue;
            const uint32_t h = Hash(s, 64);
            for (int k = 0; k < kNameCount; ++k)
                if (h == hash[k] && strncmp(s, kNames[k], 64) == 0 && count_[k] < kMaxPointers) ptrs_[k][count_[k]++] = at;
        }
    }

    static uint32_t Hash(const char* s, int max = 128)
    {
        uint32_t h = 2166136261u;
        for (int k = 0; k < max && s[k]; ++k) h = (h ^ uint8_t(s[k])) * 16777619u;
        return h;
    }

    // The entry count a natives table's registrar passes right after its lea (`mov reg, imm` or `mov [rsp+x], imm`):
    // the table must reach past the pair, and every entry must be a pair.
    uint32_t CountAfter(uint32_t lea, uint32_t table, uint32_t pair) const
    {
        uint32_t at = lea;
        for (int k = 0; k < 5; ++k) {
            Insn i;
            if (!Decode(base_ + at, 15, &i)) return 0;
            if (k > 0 && i.map == 0 && ((i.op >= 0xB8 && i.op <= 0xBF) || i.op == 0xC7) && i.imm_size) {
                const int64_t count = i.imm;
                if (count <= 0 || count > 4096 || table + 16 * uint64_t(count) <= pair) return 0;
                for (int64_t e = 0; e < count; ++e)
                    if (!IsPair(table + 16 * uint32_t(e), true)) return 0;
                return uint32_t(count);
            }
            at += i.len;
        }
        return 0;
    }

    bool HasAll(uint32_t table, uint32_t count, const char* const* also) const
    {
        for (; also && *also; ++also) {
            bool here = false;
            for (uint32_t e = 0; e < count && !here; ++e) {
                const char* s = CStr(Rva(Q(table + 16 * e)));
                here = s && strcmp(s, *also) == 0;
            }
            if (!here) return false;
        }
        return true;
    }

    // The {create, name} entry whose name pointer sits at name_at: its constructor loads C with `mov rax, [rip+C]`
    // (in its first six instructions) and passes FFunctionParams (`lea rdx, [rip+P]`, first ten) naming the same string.
    bool ConstructorAt(uint32_t name_at, Constructor* out) const
    {
        const uint32_t create = Rva(Q(name_at - 8));
        if (!text_.In(create)) return false;
        uint32_t load = 0, cache = 0, params = 0;
        uint32_t at = create;
        for (int k = 0; k < 10; ++k) {
            Insn i;
            if (!Decode(base_ + at, 15, &i)) break;
            const uint32_t target = uint32_t(int64_t(at) + i.len + i.disp);
            if (!load && k < 6 && i.map == 0 && i.op == 0x8B && i.W() && i.rip && i.Reg() == 0 && !i.opsize) {
                load = at;
                cache = target;
            }
            if (!params && i.map == 0 && i.op == 0x8D && i.W() && i.rip && i.Reg() == 2) params = target;
            at += i.len;
        }
        if (!load || !params || (!rdata_.In(params + 0x10, 8) && !data_.In(params + 0x10, 8))) return false;
        if (Q(params + 0x10) != Q(name_at)) return false;
        *out = {create, load, cache};
        return true;
    }

    // The function link info run ({create, name} pairs) holding a constructor for every name in ident.
    bool LinkRun(const char* const* ident, uint32_t* base, uint32_t* count, char* why, size_t why_size)
    {
        for (int k = 0; k < runs_used_; ++k)
            if (runs_[k].ident == ident) { *base = runs_[k].base; *count = runs_[k].count; return true; }
        uint32_t cand_base[kMaxPointers], cand_count[kMaxPointers];
        int nc = -1;
        for (const char* const* name = ident; *name; ++name) {
            const int n = Index(*name);
            if (n < 0) return Fail(why, why_size, "%s: not a name this layer indexes", *name);
            uint32_t here_base[kMaxPointers], here_count[kMaxPointers];
            int nh = 0;
            for (int k = 0; k < count_[n]; ++k) {
                Constructor c;
                if (!ConstructorAt(ptrs_[n][k], &c)) continue;
                uint32_t s = ptrs_[n][k] - 8, e = s;
                while (IsPair(s - 16, false)) s -= 16;
                while (IsPair(e, false)) e += 16;
                here_base[nh] = s;
                here_count[nh] = (e - s) / 16;
                ++nh;
            }
            if (nc < 0) {
                nc = nh;
                memcpy(cand_base, here_base, sizeof(uint32_t) * nh);
                memcpy(cand_count, here_count, sizeof(uint32_t) * nh);
            } else {
                int keep = 0;
                for (int c = 0; c < nc; ++c)
                    for (int h = 0; h < nh; ++h)
                        if (cand_base[c] == here_base[h]) { cand_base[keep] = cand_base[c]; cand_count[keep++] = cand_count[c]; break; }
                nc = keep;
            }
        }
        // the same run may come from two copies of a name: count distinct runs
        int distinct = 0;
        for (int c = 0; c < nc; ++c) {
            bool seen = false;
            for (int d = 0; d < c; ++d) seen |= cand_base[d] == cand_base[c];
            if (!seen) { ++distinct; *base = cand_base[c]; *count = cand_count[c]; }
        }
        if (distinct != 1) return Fail(why, why_size, "%s: %d function link runs hold all its class's names", ident[0], distinct);
        if (runs_used_ < 16) runs_[runs_used_++] = {ident, *base, *count};
        return true;
    }

    const uint8_t* base_ = nullptr;
    uint32_t size_ = 0;
    Sec text_, rdata_, data_;
    bool indexed_ = false;
    uint32_t ptrs_[kNameCount][kMaxPointers];
    int count_[kNameCount];
    struct Run {
        const char* const* ident;
        uint32_t base, count;
    } runs_[16];
    int runs_used_ = 0;
    struct Hit {
        uint32_t table, count, lea;
        int name;
    };
    static constexpr int kMaxHits = 64;
    Hit hits_[kMaxHits];
    int hits_used_ = 0;
    bool natives_scanned_ = false;
    const char* pool_how_ = "not asked";
    const char* reply_how_ = "not asked";
    enum { kRuleToString, kRulePool, kRuleReply, kRuleCount };
    bool rules_run_ = false;
    rui_addr::Result rules_[kRuleCount];
    mutable char how_[240];
};

ImageNameLayer g_layer;

}  // namespace

NameLayer& ImageNames(const uint8_t* base)
{
    g_layer.Bind(base);
    return g_layer;
}

}  // namespace rui
