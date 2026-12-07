// The game sites the hook layer uses, per build, and the all-or-nothing pointer swaps that install it. No code is
// patched: the exec thunks are shared between classes (identical-code folding), so the layer swaps per-class pointers
// instead: natives table entries before UEndEquipWindow exists (early), UFunction::Func after (late), and the window's
// vtable slots 118 (keys), 151 (the category refresh) and 103 (the window's tick). 1.3.0 finds them at runtime
// (rui_resolve.h); tools/find_sites.py finds the same offline.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "rui_registry.h"

namespace rui {

constexpr int kExecSites = 8;
// The key handler sits this many vtable slots after ProcessEvent on every build seen (1.005: 69 and 118; 1.004 and the
// 2025 builds: 68 and 117). The resolver checks the slot it lands on by its Virtual_Back compare.
constexpr int kKeyAfterProcessEvent = 49;
constexpr size_t kFuncOffset = 0xD8;      // UFunction::Func (UE4SS's log for this game)
constexpr size_t kOuterOffset = 0x20;     // UObjectBase::OuterPrivate

struct ExecSiteRow {
    uint32_t name_rva;    // the function's name string
    uint32_t pair_rva;    // its {name, exec thunk} entry in the natives table
    uint32_t thunk_rva;   // the exec thunk (may be shared with other functions)
    uint32_t load_rva;    // its UFunction constructor's `mov rax, [rip+C]`
    uint32_t cache_rva;   // C: the UFunction pointer, null until constructed
};

// UFunctions the screen calls through ProcessEvent (the order tools/find_sites.py prints them in).
enum CallSite : int {
    CallSetPadding = 0,              // UEndVirtualScrollBox
    CallSetDesiredCount = 1,
    CallGetChildAt = 2,
    CallSetText = 3,                 // UEndTextBlock (FString)
    CallSetSelectedIndex = 4,        // UEndImageSet
    CallSetVisibility = 5,           // UWidget
    CallSetRenderScale = 6,
    CallSetRenderTransformPivot = 7,
    CallSetItemCount = 8,            // UEndVirtualScrollBox
    CallRefreshItems = 9,
    CallBoxSetSelectedIndex = 10,    // UEndVirtualScrollBox::SetSelectedIndex
    CallRefreshItem = 11,
    CallSetRenderOpacity = 12,       // UWidget
    CallSetRenderTranslation = 13,   // UWidget (1.2: the two-column Attributes)
    CallSlotSetLayout = 14,          // UEndCanvasPanelSlot (FAnchorData)
    CallAddChildToCanvas = 15,       // UEndCanvasPanel (1.2: chain entries)
    CallCreateWidget = 16,           // UWidgetBlueprintLibrary::Create (static)
    CallSetClipping = 17,            // UWidget (1.2: the Attributes columns and the scrolling category list)
    CallGetCachedGeometry = 18,      // UWidget (1.2: the dev probe's measures)
    CallSlotSetAutoSize = 19,        // UEndCanvasPanelSlot (1.2: the scrolling category box sized to its rows)
    CallSetCullingBounds = 20,       // UEndVirtualScrollBox::SetCullingBoundsExtension (... and culled to them)
    CallForceLayoutPrepass = 21,     // UWidget (1.2: the comparison's texts measured as the game just set them)
    CallGetDesiredSize = 22,
    CallGetScrollOffset = 23,        // UEndVirtualScrollBox (1.2, turn 4: the category box's scroll position, logged)
    kCallSites = 24,
};

struct CallSiteRow {
    uint32_t load_rva;    // the UFunction constructor's `mov rax, [rip+C]`
    uint32_t cache_rva;   // C
};

// Pages: UFunctions called through ProcessEvent (find_sites.py's PAGE_CALLS order): SetColorAndOpacity(FLinearColor)
// on an icon's image set and on the icon widget itself; UUserWidget::PlayAnimation (an item cell's own focus animation).
enum PageCall : int { ColorImageSet = 0, ColorUserWidget = 1, PageCallPlayAnimation = 2, kPageCalls = 3 };

struct BuildSites {
    uint32_t natives_rva;
    uint32_t natives_count;
    uint32_t class_load_rva;    // StaticClass's `mov rax, [rip+G]`
    uint32_t class_rva;         // G: the UClass pointer, null until the class exists
    uint32_t vtable_rva;
    uint32_t key_handler_rva;
    ExecSiteRow exec[kExecSites];
    uint32_t refresh_slot;      // the category refresh: UEndEquipWindow vtable slot (151), reached only through it
    uint32_t refresh_rva;
    uint32_t count_call_rva;    // its `call UEndVirtualScrollBox::SetItemCount` after `mov edx, 3` (checked, not patched)
    uint32_t set_item_count_rva;
    uint32_t process_event_slot;
    uint32_t process_event_rva;
    CallSiteRow calls[kCallSites];
    // ---- pages (src/rui_page.cpp; appended) ----
    uint32_t back_name_rva;       // Virtual_Back's FName global, which the key handler compares the key with
    uint32_t reply_handled_rva;   // FReply::Handled (its whole body is checked)
    CallSiteRow member_select;    // UEndEquipWindow::OnMemberListSelectedIndexChanged (refresh_stats, refresh_overview)
    uint32_t name_pool_lea_rva;   // the name pool's getter: its `lea rax, [rip+P]` (checked before P is trusted)
    uint32_t name_pool_rva;       // P: the static FNamePool (src/rui_names.cpp)
    CallSiteRow page_calls[kPageCalls];   // PageCall order
    // ---- the window's tick (1.2, turn 4; appended) ----
    uint32_t tick_slot;           // UEndEquipWindow vtable slot (103): NativeTick, the window's state machine each frame
    uint32_t tick_rva;
    uint32_t tick_state_rva;      // its `movzx ecx, byte ptr [rdi+0x590]` (the state the left column follows; checked)
    // ---- 1.3.0: read from the code, no fixed offsets (appended) ----
    uint32_t back_compare_rva;    // the key handler's `cmp r64, [rip+back_name]` (1.005) or `mov r64, [rip+back_name]`
                                  // before `cmp [r], r64` (1.004): the instruction holding the displacement
    uint32_t member_store_rva;    // OnMemberListSelectedIndexChanged's `mov [rcx+member], edx`
    uint32_t member_offset;       // the window's shown member index (0x7A0 on 1.005)
    uint32_t state_offset;        // the window's state byte (0x590 on 1.005): the tick's read, the member select's check
    uint32_t key_slot;            // the key handler's vtable slot (NativeOnKeyDown; 118 on 1.005, 117 on 1.004)
};

// Pages: FReply::Handled's bytes (Materia Loadouts' native).
extern const uint8_t kReplyHandledBytes[126];

// The 1.005 tables are test oracles only (tests/oracle_105.cpp): the library resolves its sites (rui_resolve.h).
extern const char* const kExecSiteNames[kExecSites];

enum InstallMode : int { InstallNone = 0, InstallEarly = 1, InstallLate = 2 };

// Where each swap goes: hook slot N (rui_registry.h) swaps *targets[N] from expected[N] to its forwarder.
struct HookPlan {
    int mode;
    uint64_t* targets[kHookSlots];
    uint64_t expected[kHookSlots];
    bool protect[kHookSlots];      // in the image's read-only data: unprotect around the write
    char note[512];                // what the plan found (pointers others hold already)
};

// Read-only: every byte and pointer the plan relies on, in the image mapped at base. Pointers another mod already
// swapped are fine (the layer wraps them); anything else that differs makes this copy ineligible.
bool CheckSitesAt(const uint8_t* base, const BuildSites& sites, char* why, size_t why_size);

// Reads the class and UFunction pointers and decides early or late. Refuses the moment in between (the class exists
// but its functions aren't built yet), when neither swap would hold.
bool PlanHooks(uint8_t* base, const BuildSites& sites, HookPlan* plan, char* why, size_t why_size);

// Swaps every planned pointer with a compare-exchange, or none: on any failure the swaps already made are undone.
bool ApplyHooks(const HookPlan& plan, void* const forwarders[kHookSlots], char* why, size_t why_size);

// Puts the planned pointers back where they still hold the forwarders (tests and the offline checker only).
void UndoHooks(const HookPlan& plan, void* const forwarders[kHookSlots]);

}  // namespace rui
