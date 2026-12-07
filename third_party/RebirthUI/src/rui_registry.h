// The process registry: how the copies of the library in one game process find each other and elect one active
// implementation. FROZEN for registry layout 1: copies built years apart, by other compilers, read this same memory.
// Never reorder, resize or retype a field. A change needs a new layout number, which older copies treat as a foreign
// registry (they yield). Plain data only: no STL, no virtuals.
#pragma once
#include <stdint.h>
#include <wchar.h>
#include "rebirth_ui.h"

#ifndef RUI_LIB_MAJOR
#define RUI_LIB_MAJOR 1
#endif
#ifndef RUI_LIB_MINOR
#define RUI_LIB_MINOR 0
#endif
#ifndef RUI_LIB_PATCH
#define RUI_LIB_PATCH 0
#endif

namespace rui {

constexpr uint32_t kRegistryMagic = 0x31495552u;   // "RUI1"
constexpr uint32_t kRegistryLayout = 1;
constexpr int kMaxCandidates = 32;
constexpr int kMaxClients = 32;
constexpr int kMaxRows = 16;
constexpr int kMaxMembers = 8;
constexpr int kMaxRowKeys = 4;
constexpr int kHookSlots = 32;
constexpr int kMaxSockets = RUI_MAX_SOCKETS;

constexpr uint32_t PackVersion(uint32_t major, uint32_t minor, uint32_t patch)
{
    return (major << 20) | ((minor & 0x3ff) << 10) | (patch & 0x3ff);
}
constexpr uint32_t kLibraryVersion = PackVersion(RUI_LIB_MAJOR, RUI_LIB_MINOR, RUI_LIB_PATCH);
inline uint32_t VersionMajor(uint32_t v) { return v >> 20; }
inline uint32_t VersionMinor(uint32_t v) { return (v >> 10) & 0x3ff; }
inline uint32_t VersionPatch(uint32_t v) { return v & 0x3ff; }

enum Phase : long { PhaseOpen = 0, PhaseInstalled = 1, PhaseLocked = 2 };

// Hook layer 1: what each forwarder slot is. Frozen: forwarder N always passes slot N.
enum HookSlot : int32_t {
    SlotCategorySetup = 0,       // UEndEquipWindow::OnEquipCategorySetupItem (exec thunk)
    SlotCategorySelect = 1,      // OnEquipCategorySelectedIndexChanged
    SlotCategoryPress = 2,       // OnEquipCategoryPressedItem
    SlotCategoryMeasure = 3,     // OnEquipCategoryMeasureItem
    SlotIdListSetup = 4,         // OnEquipIdListSetupItem
    SlotIdListSelect = 5,        // OnEquipIdListSelectedIndexChanged
    SlotIdListPress = 6,         // OnEquipIdListPressedItem
    SlotIdListMeasure = 7,       // OnEquipIdListMeasureItem
    SlotExecCount = 8,
    SlotEquipKeyDown = 16,       // UEndEquipWindow's NativeOnKeyDown vtable slot (118 on 1.005, 117 on 1.004)
    SlotCategoryRefresh = 17,    // UEndEquipWindow vtable slot 151: the category refresh (sets the list's count)
    SlotEquipTick = 18,          // UEndEquipWindow vtable slot 103: NativeTick, the window's state machine (1.2)
};

constexpr uint32_t kCandidateEligible = 1u;    // this copy's build checks passed

struct Registry;

// A copy's implementation table. Append-only: a newer copy may add entries at the end and raise size; callers check
// size before using an entry. The hook entries receive the original (next) pointer from the registry.
struct Impl {
    uint32_t size;
    uint32_t version;
    const char* (*status)(Registry* r);
    const char* (*build)(Registry* r);
    RuiResult (*register_row)(Registry* r, int32_t client, const RuiRowSpec* spec, RuiRow* out);
    RuiResult (*unregister_row)(Registry* r, int32_t client, RuiRow row);
    RuiResult (*set_row_value)(Registry* r, int32_t client, RuiRow row, int32_t member, const wchar_t* text);
    RuiResult (*set_row_enabled)(Registry* r, int32_t client, RuiRow row, int32_t member, uint8_t enabled);
    RuiResult (*set_row_prompts)(Registry* r, int32_t client, RuiRow row, const RuiPrompt* prompts, int32_t count);
    RuiResult (*open_page)(Registry* r, int32_t client, RuiRow row, uint32_t flags, const RuiPageCallbacks* cb, RuiPage* out);
    RuiResult (*set_page_rows)(Registry* r, int32_t client, RuiPage page, const RuiPageRow* rows, int32_t count, int32_t cursor);
    RuiResult (*set_page_info)(Registry* r, int32_t client, RuiPage page, const wchar_t* title, const wchar_t* text);
    RuiResult (*set_page_header)(Registry* r, int32_t client, RuiPage page, const wchar_t* text);
    RuiResult (*set_page_prompts)(Registry* r, int32_t client, RuiPage page, const RuiPrompt* prompts, int32_t count);
    RuiResult (*swallow_keys)(Registry* r, int32_t client, RuiPage page, const char* const* keys, int32_t count);
    RuiResult (*close_page)(Registry* r, int32_t client, RuiPage page);
    RuiResult (*refresh_overview)(Registry* r, int32_t client);
    RuiResult (*refresh_stats)(Registry* r, int32_t client, int32_t member);
    void* (*window)(Registry* r);
    void (*disconnect)(Registry* r, int32_t client);
    // Installs this copy's hook layer (forwarders). Called once per process, by whichever copy is elected first.
    // Returns false and leaves nothing changed on any failed check.
    bool (*install_hooks)(Registry* r);
    // Hook entry points. `slot` indexes Registry::originals; `original` is the pointer the forwarder replaced.
    void (*on_exec)(Registry* r, int32_t slot, void* context, void* stack, void* result, void* original);
    void* (*on_key_down)(Registry* r, int32_t slot, void* window, void* reply, const void* geometry, const void* event,
                         void* original);
    // Runs when this implementation becomes active on an installed hook layer (hand-over before lock).
    void (*adopt)(Registry* r);
    // The window's category refresh, which sets the category list's count (slot SlotCategoryRefresh).
    void (*on_category_refresh)(Registry* r, int32_t slot, void* window, void* original);
    // 1.1
    RuiResult (*focus_row)(Registry* r, int32_t client, RuiRow row);
    // 1.2
    RuiResult (*set_chain_entry)(Registry* r, int32_t client, RuiRow row, int32_t member, const RuiChainEntry* entry);
    // 1.2, turn 4: the window's tick, each frame the window is drawn (slot SlotEquipTick).
    void (*on_tick)(Registry* r, int32_t slot, void* window, const void* geometry, float delta, void* original);
};

struct Candidate {
    uint32_t version;          // PackVersion
    uint32_t flags;            // kCandidateEligible
    const Impl* impl;
    void* module;              // the module this copy is linked into
    char owner[64];            // client id of the mod carrying this copy
    char why[128];             // why it isn't eligible
};

struct Client {
    uint32_t used;
    int32_t candidate;         // the copy it connected through
    char id[64];
    char version[32];
};

struct RowCallbacksRecord {
    void* user;
    void* on_refresh;
    void* on_focus;
    void* on_press;
    void* on_key;
};

// A row's gear chain entry (1.2), per member. One block per row slot, made the first time a row in that slot sets an
// entry and kept for the life of the process (copies built apart read it, so it is never freed). FROZEN like the
// registry: never reorder, resize or retype a field.
constexpr uint32_t kChainMagic = 0x31484352u;   // "RCH1"

struct ChainIcon {
    uint32_t kind;             // RuiIconKind
    int32_t index;
    char name[40];
};

struct ChainMemberRecord {
    uint32_t used;             // this member has an entry
    int32_t socket_count;
    uint32_t linked;           // bit k: sockets 2k and 2k + 1 linked
    ChainIcon icon;
    wchar_t text[64];
    ChainIcon sockets[kMaxSockets];
};

struct ChainRecord {
    uint32_t magic;            // kChainMagic
    uint32_t size;             // sizeof(ChainRecord)
    volatile long seq;         // bumps on each change
    uint32_t reserved;
    ChainMemberRecord members[kMaxMembers];
};
static_assert(sizeof(ChainRecord) == 4592, "ChainRecord is part of the frozen registry layout");

struct RowRecord {
    uint32_t used;
    uint32_t handle;           // RuiRow: (generation << 8) | (index + 1)
    int32_t client;
    int32_t order;
    uint32_t enabled_mask;     // bit per member: 1 = enabled
    uint32_t icon_kind;
    int32_t icon_index;
    int32_t key_count;
    char id[64];
    wchar_t header[48];
    char icon_name[96];
    char keys[kMaxRowKeys][32];
    RowCallbacksRecord cb;
    wchar_t value[kMaxMembers][64];
    volatile long value_seq;   // bumps on each value or enabled change
    uint32_t spec_flags;       // RuiRowSpec::flags (1.1; was reserved)
    void* on_setup_cell;       // RuiRowCallbacks::on_setup_cell (1.1; was reserved)
    ChainRecord* chain;        // the slot's chain block, or null (1.2; was reserved[0-1]); kept when the slot is reused
    uint32_t reserved[2];
};
static_assert(sizeof(RowRecord) == 1512, "RowRecord is part of the frozen registry layout");

struct Registry {
    uint32_t magic;            // kRegistryMagic
    uint32_t layout;           // kRegistryLayout
    uint32_t size;             // sizeof(Registry)
    uint32_t reserved0;
    void* lock;                // SRWLOCK storage (the registry has one address for every copy)
    volatile long phase;       // Phase
    volatile long active;      // candidate index, or -1
    volatile long candidate_count;
    volatile long client_count;
    volatile long row_generation;
    volatile long hook_calls;  // forwarder calls, all hooks (diagnostics)
    const Impl* volatile active_impl;
    void* installer_module;    // the module whose forwarders are installed
    char status[128];          // last install or election result
    uint64_t originals[kHookSlots];   // the pointer each forwarder replaced (its "next")
    uint64_t sites[kHookSlots];       // where each forwarder sits (slot or table entry address)
    Candidate candidates[kMaxCandidates];
    Client clients[kMaxClients];
    RowRecord rows[kMaxRows];
    uint8_t impl_state[16384];        // the active implementation's own scratch; reset on hand-over (before lock only)
};

// The named mapping holds only this header; the registry itself is one VirtualAlloc block (one address for all).
struct RegistryAnchor {
    uint32_t magic;
    uint32_t layout;
    uint32_t registry_size;
    uint32_t reserved;
    Registry* registry;
};

}  // namespace rui
