// See rui_resolve.h. Every step reads the image only; nothing is written. Each step names what it found and how, and
// refuses rather than guesses: a shape that matches nowhere, or in more than one place, fails the whole resolve.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "rui_resolve.h"
#include "rui_scan.h"
#include "rui_x64.h"

namespace rui {
namespace {

// UFunctions the screen and the pages call (rui_sites.h CallSite and PageCall order): the class's identifying names
// (only its function link info holds all of them, as find_sites.py's CALLS), and the function.
const char* const kVirtualScrollBox[] = {"SetHasVariableSizeItem", "SetCullingBoundsExtension", "ScrollWidgetIntoView", nullptr};
const char* const kTextBlock[] = {"SetColoredButtons", "SetLeftAlignedCenter", "SetAutoUpdateButtons", nullptr};
const char* const kImageSet[] = {"SetSimpleMode", "SetSelectedIndex", "SetSize", nullptr};
const char* const kWidget[] = {"SetRenderTransformPivot", "RemoveFromParent", "SetToolTipText", "ForceLayoutPrepass", nullptr};
const char* const kCanvasSlot[] = {"SetXAngle", "SetYAngle", "SetLayout", nullptr};
const char* const kCanvasPanel[] = {"SetProjectionMode", "SetFieldOfView", "AddChildToCanvas", nullptr};
const char* const kBlueprintLibrary[] = {"SetInputMode_UIOnlyEx", "CreateDragDropOperation", "Create", nullptr};
const char* const kUserWidget[] = {"SetForegroundColor", "SetDesiredSizeInViewport", "PlayAnimation", nullptr};
const char* const kEquipWindow[] = {"OnEquipCategorySetupItem", nullptr};
// VirtualScrollBox's natives table: the one also registering these (find_sites.py's natives_thunk)
const char* const kVirtualScrollBoxNatives[] = {"SetHasVariableSizeItem", "SetCullingBoundsExtension", nullptr};

struct Wanted {
    const char* const* ident;
    const char* name;
    const char* label;
};

const Wanted kCalls[kCallSites] = {
    {kVirtualScrollBox, "SetPadding", "VirtualScrollBox::SetPadding"},
    {kVirtualScrollBox, "SetDesiredCount", "VirtualScrollBox::SetDesiredCount"},
    {kVirtualScrollBox, "GetChildAt", "VirtualScrollBox::GetChildAt"},
    {kTextBlock, "SetText", "TextBlock::SetText"},
    {kImageSet, "SetSelectedIndex", "ImageSet::SetSelectedIndex"},
    {kWidget, "SetVisibility", "Widget::SetVisibility"},
    {kWidget, "SetRenderScale", "Widget::SetRenderScale"},
    {kWidget, "SetRenderTransformPivot", "Widget::SetRenderTransformPivot"},
    {kVirtualScrollBox, "SetItemCount", "VirtualScrollBox::SetItemCount"},
    {kVirtualScrollBox, "RefreshItems", "VirtualScrollBox::RefreshItems"},
    {kVirtualScrollBox, "SetSelectedIndex", "VirtualScrollBox::SetSelectedIndex"},
    {kVirtualScrollBox, "RefreshItem", "VirtualScrollBox::RefreshItem"},
    {kWidget, "SetRenderOpacity", "Widget::SetRenderOpacity"},
    {kWidget, "SetRenderTranslation", "Widget::SetRenderTranslation"},
    {kCanvasSlot, "SetLayout", "EndCanvasPanelSlot::SetLayout"},
    {kCanvasPanel, "AddChildToCanvas", "EndCanvasPanel::AddChildToCanvas"},
    {kBlueprintLibrary, "Create", "WidgetBlueprintLibrary::Create"},
    {kWidget, "SetClipping", "Widget::SetClipping"},
    {kWidget, "GetCachedGeometry", "Widget::GetCachedGeometry"},
    {kCanvasSlot, "SetAutoSize", "EndCanvasPanelSlot::SetAutoSize"},
    {kVirtualScrollBox, "SetCullingBoundsExtension", "VirtualScrollBox::SetCullingBoundsExtension"},
    {kWidget, "ForceLayoutPrepass", "Widget::ForceLayoutPrepass"},
    {kWidget, "GetDesiredSize", "Widget::GetDesiredSize"},
    {kVirtualScrollBox, "GetScrollOffset", "VirtualScrollBox::GetScrollOffset"},
};

const Wanted kPageCallsWanted[kPageCalls] = {
    {kImageSet, "SetColorAndOpacity", "ImageSet::SetColorAndOpacity"},
    {kUserWidget, "SetColorAndOpacity", "UserWidget::SetColorAndOpacity"},
    {kUserWidget, "PlayAnimation", "UserWidget::PlayAnimation"},
};

const char* const kMemberSelect = "OnMemberListSelectedIndexChanged";

// Slot ranges the shapes are looked for in (UEndEquipWindow's vtable; 1.005: 69, 103, 151).
constexpr int kProcessEventFirst = 60, kProcessEventLast = 80;
constexpr int kTickFirst = 90, kTickLast = 117;
constexpr int kRefreshFirst = 120, kRefreshLast = 200;

// UFunction fields ProcessEvent reads (engine layout, the same on every build of this engine).
constexpr int32_t kFunctionFlags = 0xB0, kParmsSize = 0xB6, kFunc = 0xD8;
constexpr int64_t kFuncNative = 0x400;
// GetPrivateStaticClassBody's InternalConstructor argument: its stack slot in the StaticClass call (engine ABI).
constexpr int32_t kCtorArgSlot = 0x48;

struct Section {
    uint32_t rva = 0, size = 0, flags = 0;
};

class Image {
public:
    explicit Image(const uint8_t* base) : base_(base)
    {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        size_ = nt->OptionalHeader.SizeOfImage;
        const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
        for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) {
            Section* to = nullptr;
            if (memcmp(s->Name, ".text", 6) == 0) to = &text_;
            else if (memcmp(s->Name, ".rdata", 7) == 0) to = &rdata_;
            else if (memcmp(s->Name, ".data", 6) == 0) to = &data_;
            if (to) *to = {s->VirtualAddress, s->Misc.VirtualSize, s->Characteristics};
        }
        const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        pdata_ = reinterpret_cast<const RUNTIME_FUNCTION*>(base + dir.VirtualAddress);
        pdata_count_ = dir.Size / sizeof(RUNTIME_FUNCTION);
    }
    const uint8_t* At(uint32_t rva) const { return base_ + rva; }
    uint64_t Q(uint32_t rva) const { uint64_t v; memcpy(&v, base_ + rva, 8); return v; }
    bool In(const Section& s, uint32_t rva, uint32_t n = 1) const
    {
        return s.size && rva >= s.rva && uint64_t(rva) + n <= uint64_t(s.rva) + s.size;
    }
    bool InText(uint32_t rva) const { return In(text_, rva); }
    bool InRdata(uint32_t rva) const { return In(rdata_, rva, 8); }
    bool InData(uint32_t rva) const { return In(data_, rva, 8) && (data_.flags & IMAGE_SCN_MEM_WRITE); }
    // A pointer value into .text, as an RVA (0 if it isn't one).
    uint32_t TextPtr(uint64_t value) const
    {
        const uint64_t b = reinterpret_cast<uint64_t>(base_);
        if (value <= b || value - b >= size_) return 0;
        const uint32_t rva = uint32_t(value - b);
        return InText(rva) ? rva : 0;
    }
    uint32_t Rva(uint64_t address) const { return uint32_t(address - reinterpret_cast<uint64_t>(base_)); }
    bool Decode(uint32_t rva, Insn* i) const
    {
        if (!InText(rva)) return false;
        const uint32_t left = text_.rva + text_.size - rva;
        return rui::Decode(base_ + rva, left < 15 ? left : 15, i);
    }
    // The end of the function holding rva (the exception directory's range), or 0.
    uint32_t FunctionEnd(uint32_t rva) const
    {
        size_t lo = 0, hi = pdata_count_;
        while (lo < hi) {
            const size_t mid = (lo + hi) / 2;
            if (pdata_[mid].BeginAddress <= rva) lo = mid + 1; else hi = mid;
        }
        if (lo && rva < pdata_[lo - 1].EndAddress) return pdata_[lo - 1].EndAddress;
        return 0;
    }
    // How many 8-aligned qwords in .rdata and .data hold the address of rva.
    int PointersTo(uint32_t rva) const
    {
        const uint64_t want = reinterpret_cast<uint64_t>(base_) + rva;
        int n = 0;
        const Section* const sections[] = {&rdata_, &data_};
        for (const Section* s : sections) {
            const uint32_t from = (s->rva + 7) & ~7u, to = s->rva + s->size;
            if (to > from) n += CountQwords(base_ + from, to - from, want);
        }
        return n;
    }
    // Direct calls or jumps to rva, and `lea r, [rip+rva]`, anywhere in .text: one pass for every rel32 pointing at rva.
    int CodeRefs(uint32_t rva) const
    {
        const uint8_t* t = base_ + text_.rva;
        int n = 0;
        ScanRel32To(t, text_.size, rva - text_.rva - 4, [&](size_t r) {
            if (r >= 1 && (t[r - 1] == 0xE8 || t[r - 1] == 0xE9)) ++n;
            else if (r >= 3 && (t[r - 3] & 0xFB) == 0x48 && t[r - 2] == 0x8D && (t[r - 1] & 0xC7) == 0x05) ++n;
        });
        return n;
    }

private:
    const uint8_t* base_;
    uint32_t size_ = 0;
    Section text_, rdata_, data_;
    const RUNTIME_FUNCTION* pdata_ = nullptr;
    size_t pdata_count_ = 0;
};

// A linear walk over the instructions from rva, for at most max_bytes, stopping where the decoder stops.
template <typename F>
void Walk(const Image& img, uint32_t rva, uint32_t max_bytes, F&& visit)
{
    for (uint32_t at = rva; at < rva + max_bytes;) {
        Insn i;
        if (!img.Decode(at, &i)) return;
        if (!visit(at, i)) return;
        at += i.len;
    }
}

bool IsRet(const Insn& i) { return i.map == 0 && (i.op == 0xC3 || i.op == 0xC2); }
bool IsCall(const Insn& i) { return i.map == 0 && i.op == 0xE8; }
bool IsJmp(const Insn& i) { return i.map == 0 && (i.op == 0xE9 || i.op == 0xEB); }
// `mov r64, [rip+d]`
bool IsRipLoad(const Insn& i) { return i.map == 0 && i.op == 0x8B && i.W() && i.rip; }
// `lea r64, [rip+d]`
bool IsRipLea(const Insn& i) { return i.map == 0 && i.op == 0x8D && i.W() && i.rip; }

class Report {
public:
    explicit Report(ResolveReport* r) : r_(r) {}
    void Add(const char* fmt, ...)
    {
        if (!r_) return;
        const size_t used = strlen(r_->how);
        if (used + 3 >= sizeof r_->how) return;
        if (used) { strcat_s(r_->how, "; "); }
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(r_->how + strlen(r_->how), sizeof r_->how - strlen(r_->how), fmt, ap);
        va_end(ap);
    }

private:
    ResolveReport* r_;
};

bool Fail(char* why, size_t why_size, const char* fmt, ...)
{
    if (why && why_size) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(why, why_size, fmt, ap);
        va_end(ap);
    }
    return false;
}

// The {name, thunk} pair for name in a natives table: its RVA, the name string's and the thunk's.
bool FindPair(const Image& img, const NativesTable& t, const char* name, uint32_t* pair, uint32_t* name_rva,
              uint32_t* thunk)
{
    for (uint32_t k = 0; k < t.count; ++k) {
        const uint32_t p = t.table_rva + 16 * k;
        const uint64_t s = img.Q(p);
        const uint32_t srva = img.Rva(s);
        if (!img.InRdata(srva)) continue;
        if (strncmp(reinterpret_cast<const char*>(img.At(srva)), name, 128) != 0) continue;
        *pair = p;
        *name_rva = srva;
        *thunk = img.TextPtr(img.Q(p + 8));
        return *thunk != 0;
    }
    return false;
}

// An exec thunk's implementation: the last direct call before its first ret (the thunk reads the parameters, then
// calls P_THIS->Function(...)).
uint32_t ThunkImpl(const Image& img, uint32_t thunk)
{
    uint32_t last = 0;
    Walk(img, thunk, 0x180, [&](uint32_t at, const Insn& i) {
        if (IsRet(i)) return false;
        if (IsCall(i)) last = img.Rva(BranchTarget(reinterpret_cast<uint64_t>(img.At(at)), i));
        return true;
    });
    return img.InText(last) ? last : 0;
}

// StaticClass: the call just before the natives table's lea; its first `mov rax, [rip+G]` reads the class pointer.
bool FindStaticClass(const Image& img, const NativesTable& t, uint32_t* fn, uint32_t* load, uint32_t* global)
{
    const uint8_t* call = img.At(t.lea_rva - 5);
    if (call[0] != 0xE8) return false;
    int32_t rel;
    memcpy(&rel, call + 1, 4);
    *fn = uint32_t(int64_t(t.lea_rva) + rel);
    if (!img.InText(*fn)) return false;
    *load = 0;
    Walk(img, *fn, 0x40, [&](uint32_t at, const Insn& i) {
        if (IsRipLoad(i) && i.Reg() == 0) {
            *load = at;
            *global = img.Rva(RipTarget(reinterpret_cast<uint64_t>(img.At(at)), i));
            return false;
        }
        return !IsRet(i);
    });
    return *load && img.InData(*global);
}

// The vtable a constructor stores: the first `lea r, [rip+V]` (V in .rdata) whose register is then stored at offset 0
// of the object (`mov [reg], r`). Walks fn until its ret; with depth, follows its direct calls in order.
uint32_t VtableStore(const Image& img, uint32_t fn, int depth)
{
    uint32_t found = 0;
    uint32_t loaded[16] = {};
    uint32_t calls[8];
    int ncalls = 0;
    Walk(img, fn, 0x200, [&](uint32_t at, const Insn& i) {
        if (IsRet(i) || IsJmp(i)) return false;
        if (IsRipLea(i)) {
            const uint32_t v = img.Rva(RipTarget(reinterpret_cast<uint64_t>(img.At(at)), i));
            loaded[i.Reg()] = img.InRdata(v) ? v : 0;
            return true;
        }
        if (i.map == 0 && i.op == 0x89 && i.W() && i.Mem() && i.Base() >= 0 && i.disp == 0 && !i.has_sib &&
            loaded[i.Reg()]) {
            found = loaded[i.Reg()];
            return false;
        }
        if (IsCall(i) && ncalls < 8) calls[ncalls++] = img.Rva(BranchTarget(reinterpret_cast<uint64_t>(img.At(at)), i));
        if (i.has_modrm && i.Mod() == 3 && i.map == 0) loaded[i.Reg()] = 0;   // the register was overwritten
        return true;
    });
    if (found || depth == 0) return found;
    for (int k = 0; k < ncalls; ++k)
        if (img.InText(calls[k]))
            if (const uint32_t v = VtableStore(img, calls[k], depth - 1)) return v;
    return 0;
}

// UEndEquipWindow's vtable: StaticClass passes InternalConstructor<UEndEquipWindow> to GetPrivateStaticClassBody (the
// `lea r, [rip+ctor]; mov [rsp+0x48], r` argument); the constructor stores the vtable in the new object.
bool FindVtable(const Image& img, uint32_t static_class, uint32_t* ctor, uint32_t* vtable)
{
    uint32_t loaded[16] = {};
    *ctor = 0;
    Walk(img, static_class, 0x200, [&](uint32_t at, const Insn& i) {
        if (IsRet(i)) return false;
        if (IsRipLea(i)) {
            loaded[i.Reg()] = img.Rva(RipTarget(reinterpret_cast<uint64_t>(img.At(at)), i));
            return true;
        }
        if (i.map == 0 && i.op == 0x89 && i.W() && i.Mem() && i.Base() == 4 && i.disp == kCtorArgSlot &&
            img.InText(loaded[i.Reg()])) {
            *ctor = loaded[i.Reg()];
            return false;
        }
        return true;
    });
    if (!*ctor) return false;
    *vtable = VtableStore(img, *ctor, 1);
    return *vtable != 0;
}

// UObject::ProcessEvent: the one slot in 60-80 whose function tests FunctionFlags for FUNC_Native, reads ParmsSize
// and loads Func.
bool FindProcessEvent(const Image& img, uint32_t vt, uint32_t* slot, uint32_t* fn, char* why, size_t why_size)
{
    int found = 0;
    uint32_t seen[kProcessEventLast - kProcessEventFirst + 1];
    int nseen = 0;
    for (int k = kProcessEventFirst; k <= kProcessEventLast; ++k) {
        const uint32_t f = img.TextPtr(img.Q(vt + 8 * k));
        if (!f) continue;
        bool dup = false;
        for (int j = 0; j < nseen; ++j) dup |= seen[j] == f;
        if (dup) continue;
        seen[nseen++] = f;
        bool native = false, parms = false, func = false;
        Walk(img, f, 0x300, [&](uint32_t, const Insn& i) {
            if (!i.Mem() || i.rip) return true;
            if (i.map == 0 && i.op == 0xF7 && i.RegLow() == 0 && i.disp == kFunctionFlags && i.imm == kFuncNative) native = true;
            if (i.disp == kParmsSize) parms = true;
            // Func loaded (`mov r64, [r+0xD8]`, 1.005 and 1.004) or called through (`call [r+0xD8]`, early 2025)
            if (i.map == 0 && i.disp == kFunc && ((i.op == 0x8B && i.W()) || (i.op == 0xFF && i.RegLow() == 2))) func = true;
            return true;
        });
        if (native && parms && func) {
            ++found;
            *slot = uint32_t(k);
            *fn = f;
        }
    }
    if (found != 1) return Fail(why, why_size, "ProcessEvent: %d candidate slots in UEndEquipWindow's vtable", found);
    return true;
}

// The window's tick: the one slot in 90-117 whose function is the window's own (one pointer to it), keeps the delta
// (xmm2) and, right after the next call, reads the window's state byte (`movzx r32, byte [reg+state]`).
bool FindTick(const Image& img, uint32_t vt, BuildSites* s, char* why, size_t why_size)
{
    int found = 0;
    for (int k = kTickFirst; k <= kTickLast; ++k) {
        const uint32_t f = img.TextPtr(img.Q(vt + 8 * k));
        if (!f) continue;
        bool kept = false, after_call = false;
        uint32_t read = 0, offset = 0;
        Walk(img, f, 0x80, [&](uint32_t at, const Insn& i) {
            if (after_call) {
                if (i.map == 1 && i.op == 0xB6 && i.Mem() && !i.rip && i.disp_size == 4) {
                    read = at;
                    offset = uint32_t(i.disp);
                }
                return false;
            }
            if (!kept) {
                const bool from_xmm2 = i.map == 1 && (((i.op == 0x28 || i.op == 0x10) && i.Mod() == 3 && i.Rm() == 2) ||
                                                      ((i.op == 0x29 || i.op == 0x11) && i.Reg() == 2));
                kept = from_xmm2;
            } else if (IsCall(i)) {
                after_call = true;
            }
            return !IsRet(i);
        });
        if (!read || img.PointersTo(f) != 1) continue;
        ++found;
        s->tick_slot = uint32_t(k);
        s->tick_rva = f;
        s->tick_state_rva = read;
        s->state_offset = offset;
    }
    if (found != 1) return Fail(why, why_size, "the window's tick: %d candidate slots", found);
    return true;
}

// The category refresh: the one UEndEquipWindow vtable function (slots 120-200) that sets a list's count to 3 with
// `mov edx, 3; mov rcx, [rcx+d]; call SetItemCount`. Reached only through that slot: no direct call, no address taken,
// no other pointer to it.
bool FindRefresh(const Image& img, uint32_t vt, uint32_t set_item_count, BuildSites* s, char* why, size_t why_size)
{
    int found = 0;
    uint32_t fn_found = 0;
    for (int k = kRefreshFirst; k <= kRefreshLast; ++k) {
        const uint32_t f = img.TextPtr(img.Q(vt + 8 * k));
        if (!f || f == fn_found) continue;
        uint32_t end = img.FunctionEnd(f);
        if (!end || end - f > 0x400) end = f + 0x400;
        int state = 0;    // 1: after mov edx, 3; 2: after mov rcx, [rcx+d]
        uint32_t site = 0;
        Walk(img, f, end - f, [&](uint32_t at, const Insn& i) {
            if (state == 2 && IsCall(i) &&
                img.Rva(BranchTarget(reinterpret_cast<uint64_t>(img.At(at)), i)) == set_item_count) {
                site = at;
                return false;
            }
            if (state == 1 && i.map == 0 && i.op == 0x8B && i.W() && i.Reg() == 1 && i.Base() == 1 && i.disp_size == 4) {
                state = 2;
                return true;
            }
            state = (i.map == 0 && i.op == 0xBA && !i.rex && i.imm == 3) ? 1 : 0;
            return true;
        });
        if (!site) continue;
        ++found;
        fn_found = f;
        s->refresh_slot = uint32_t(k);
        s->refresh_rva = f;
        s->count_call_rva = site;
    }
    if (found != 1) return Fail(why, why_size, "the category refresh: %d candidate slots", found);
    if (img.PointersTo(fn_found) != 1) return Fail(why, why_size, "the category refresh has more than one pointer");
    if (img.CodeRefs(fn_found) != 0) return Fail(why, why_size, "the category refresh is called or taken in code");
    s->set_item_count_rva = set_item_count;
    return true;
}

// Virtual_Back's FName: the key handler's first compare of the key's name with a global in .data, either
// `cmp r64, [rip+d]` (1.005) or `mov r, [rip+d]` then, within four instructions, `cmp [x], r` (1.004 and earlier, which
// copy the key out first).
bool FindBackCompare(const Image& img, uint32_t key, BuildSites* s)
{
    s->back_compare_rva = 0;
    uint32_t load_at = 0, load_target = 0;
    int load_reg = -1, since_load = 0;
    Walk(img, key, 0x200, [&](uint32_t at, const Insn& i) {
        if (i.map == 0 && (i.op == 0x3B || i.op == 0x8B) && i.W() && i.rip) {
            const uint32_t t = img.Rva(RipTarget(reinterpret_cast<uint64_t>(img.At(at)), i));
            if (img.InData(t)) {
                if (i.op == 0x3B) {
                    s->back_compare_rva = at;
                    s->back_name_rva = t;
                    return false;
                }
                load_at = at;
                load_target = t;
                load_reg = i.Reg();
                since_load = 0;
                return true;
            }
        }
        if (load_reg >= 0 && ++since_load <= 4 && i.map == 0 && i.op == 0x39 && i.W() && i.Mem() && !i.rip &&
            i.Reg() == load_reg) {
            s->back_compare_rva = load_at;
            s->back_name_rva = load_target;
            return false;
        }
        return !IsRet(i);
    });
    return s->back_compare_rva != 0;
}

// The shown member index: OnMemberListSelectedIndexChanged's implementation checks the state byte
// (`cmp byte [rcx+state], 3`), the index against the count (`cmp edx, [rcx+n]`), then stores it (`mov [rcx+member], edx`).
bool FindMember(const Image& img, uint32_t impl, BuildSites* s, char* why, size_t why_size)
{
    uint32_t state_check = 0;
    bool counted = false;
    s->member_store_rva = 0;
    Walk(img, impl, 0x100, [&](uint32_t at, const Insn& i) {
        if (IsRet(i)) return false;
        if (!state_check && i.map == 0 && i.op == 0x80 && i.RegLow() == 7 && i.Base() == 1 && i.disp_size == 4)
            state_check = uint32_t(i.disp);
        else if (i.map == 0 && i.op == 0x3B && !i.W() && i.Reg() == 2 && i.Base() == 1 && i.disp_size == 4)
            counted = true;
        else if (counted && i.map == 0 && i.op == 0x89 && !i.W() && i.Reg() == 2 && i.Base() == 1 && i.disp_size == 4) {
            s->member_store_rva = at;
            s->member_offset = uint32_t(i.disp);
            return false;
        }
        return true;
    });
    if (!s->member_store_rva) return Fail(why, why_size, "%s: no member store after the count check", kMemberSelect);
    if (state_check != s->state_offset)
        return Fail(why, why_size, "%s checks state +0x%x, the tick reads +0x%x", kMemberSelect, state_check, s->state_offset);
    return true;
}

}  // namespace

bool ResolveSites(const uint8_t* base, NameLayer& names, BuildSites* s, ResolveReport* report, char* why, size_t why_size)
{
    LARGE_INTEGER t0, t1, freq;
    QueryPerformanceCounter(&t0);
    QueryPerformanceFrequency(&freq);
    // milliseconds since the last mark, for the report's times (where a slow machine spends them)
    LARGE_INTEGER last = t0;
    auto lap = [&]() {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        const double ms = double(now.QuadPart - last.QuadPart) * 1000.0 / double(freq.QuadPart);
        last = now;
        return ms;
    };
    double ms_natives = 0, ms_slots = 0, ms_refresh = 0, ms_functions = 0, ms_pages = 0, ms_member = 0;
    memset(s, 0, sizeof *s);
    Image img(base);
    Report rep(report);
    char sub[160] = "";

    // 1. UEndEquipWindow's natives table, its eight exec pairs and its StaticClass (names)
    NativesTable window;
    if (!names.Natives(kExecSiteNames[0], nullptr, &window, sub, sizeof sub))
        return Fail(why, why_size, "UEndEquipWindow's natives table: %s", sub);
    s->natives_rva = window.table_rva;
    s->natives_count = window.count;
    uint32_t static_class = 0;
    if (!FindStaticClass(img, window, &static_class, &s->class_load_rva, &s->class_rva))
        return Fail(why, why_size, "UEndEquipWindow's StaticClass: no call and class load before the natives table");
    for (int k = 0; k < kExecSites; ++k) {
        ExecSiteRow& e = s->exec[k];
        if (!FindPair(img, window, kExecSiteNames[k], &e.pair_rva, &e.name_rva, &e.thunk_rva))
            return Fail(why, why_size, "%s: not in UEndEquipWindow's natives table", kExecSiteNames[k]);
        Constructor c;
        if (!names.Function(kEquipWindow, kExecSiteNames[k], &c, sub, sizeof sub))
            return Fail(why, why_size, "%s: %s", kExecSiteNames[k], sub);
        e.load_rva = c.load_rva;
        e.cache_rva = c.cache_rva;
    }
    rep.Add("natives table +0x%x (%u) and 8 exec sites by name", s->natives_rva, s->natives_count);
    ms_natives = lap();

    // 2. the vtable and its slots (code shape)
    uint32_t ctor = 0;
    if (!FindVtable(img, static_class, &ctor, &s->vtable_rva))
        return Fail(why, why_size, "UEndEquipWindow's vtable: no constructor store from StaticClass");
    rep.Add("vtable +0x%x from the constructor", s->vtable_rva);
    if (!FindProcessEvent(img, s->vtable_rva, &s->process_event_slot, &s->process_event_rva, why, why_size)) return false;
    // the key handler: a fixed distance after ProcessEvent, checked below by its Virtual_Back compare
    s->key_slot = s->process_event_slot + kKeyAfterProcessEvent;
    s->key_handler_rva = img.TextPtr(img.Q(s->vtable_rva + 8 * s->key_slot));
    if (!s->key_handler_rva) return Fail(why, why_size, "vtable slot %u isn't code", s->key_slot);
    if (!FindTick(img, s->vtable_rva, s, why, why_size)) return false;
    ms_slots = lap();
    NativesTable box;
    if (!names.Natives("SetItemCount", kVirtualScrollBoxNatives, &box, sub, sizeof sub))
        return Fail(why, why_size, "VirtualScrollBox's natives table: %s", sub);
    uint32_t pair, name_rva, thunk;
    if (!FindPair(img, box, "SetItemCount", &pair, &name_rva, &thunk))
        return Fail(why, why_size, "SetItemCount: not in VirtualScrollBox's natives table");
    const uint32_t set_item_count = ThunkImpl(img, thunk);
    if (!set_item_count) return Fail(why, why_size, "SetItemCount: its exec thunk calls nothing");
    if (!FindRefresh(img, s->vtable_rva, set_item_count, s, why, why_size)) return false;
    ms_refresh = lap();
    rep.Add("slots: key %u, ProcessEvent %u, tick %u, refresh %u (by code)", s->key_slot, s->process_event_slot, s->tick_slot,
            s->refresh_slot);

    // 3. the UFunctions the screen and the pages call (names)
    for (int k = 0; k < kCallSites; ++k) {
        Constructor c;
        if (!names.Function(kCalls[k].ident, kCalls[k].name, &c, sub, sizeof sub))
            return Fail(why, why_size, "%s: %s", kCalls[k].label, sub);
        s->calls[k] = {c.load_rva, c.cache_rva};
    }
    for (int k = 0; k < kPageCalls; ++k) {
        Constructor c;
        if (!names.Function(kPageCallsWanted[k].ident, kPageCallsWanted[k].name, &c, sub, sizeof sub))
            return Fail(why, why_size, "%s: %s", kPageCallsWanted[k].label, sub);
        s->page_calls[k] = {c.load_rva, c.cache_rva};
    }
    Constructor member;
    if (!names.Function(kEquipWindow, kMemberSelect, &member, sub, sizeof sub))
        return Fail(why, why_size, "%s: %s", kMemberSelect, sub);
    s->member_select = {member.load_rva, member.cache_rva};
    rep.Add("%d UFunctions by name", kCallSites + kPageCalls + 1);
    ms_functions = lap();

    // 4. pages: Virtual_Back, FReply::Handled, the name pool
    if (!FindBackCompare(img, s->key_handler_rva, s))
        return Fail(why, why_size, "the key handler (slot %u) has no Virtual_Back compare", s->key_slot);
    if (!names.ReplyHandled(&s->reply_handled_rva, sub, sizeof sub)) return Fail(why, why_size, "FReply::Handled: %s", sub);
    if (!names.NamePool(&s->name_pool_lea_rva, &s->name_pool_rva, sub, sizeof sub))
        return Fail(why, why_size, "the name pool: %s", sub);

    ms_pages = lap();
    // 5. the window's offsets (code shape): the member index, cross-checked state
    uint32_t member_pair, member_name, member_thunk;
    if (!FindPair(img, window, kMemberSelect, &member_pair, &member_name, &member_thunk))
        return Fail(why, why_size, "%s: not in UEndEquipWindow's natives table", kMemberSelect);
    const uint32_t member_impl = ThunkImpl(img, member_thunk);
    if (!member_impl) return Fail(why, why_size, "%s: its exec thunk calls nothing", kMemberSelect);
    if (!FindMember(img, member_impl, s, why, why_size)) return false;
    rep.Add("window member +0x%x, state +0x%x (by code)", s->member_offset, s->state_offset);
    ms_member = lap();
    rep.Add("names: %s", names.How());
    rep.Add("times (ms): natives %.0f, vtable/ProcessEvent/tick %.0f, refresh %.0f, functions %.0f, pages %.0f, member %.0f",
            ms_natives, ms_slots, ms_refresh, ms_functions, ms_pages, ms_member);

    QueryPerformanceCounter(&t1);
    if (report) {
        report->ms = double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(freq.QuadPart);
        snprintf(report->brief, sizeof report->brief, "sites resolved in %.0f ms", report->ms);
    }
    if (why && why_size) why[0] = 0;
    return true;
}

}  // namespace rui
