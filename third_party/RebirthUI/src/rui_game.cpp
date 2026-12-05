// Real game calls: UFunctions through ProcessEvent, with the UFunction pointers read from their generated
// constructors' caches (src/rui_sites.cpp), the same in any build the table knows.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <string.h>
#include <wchar.h>
#include "rui_internal.h"
#include "rui_build.h"
#include "rui_game.h"
#include "rui_sites.h"

namespace rui {
namespace {

constexpr uint32_t kParmsSizeOffset = 0xB6;   // UFunction::ParmsSize (uint16)
constexpr uint32_t kClassOffset = 0x10;       // UObjectBase::ClassPrivate
constexpr uint32_t kOuterOffset = 0x20;       // UObjectBase::OuterPrivate: a UFunction's class

using ProcessEventFn = void (*)(void* object, void* function, void* parms);

struct FStringView {
    const wchar_t* data;
    int32_t num;      // characters including the terminator
    int32_t max;
};

// exact_class: the object must be of the function's own class, not a subclass or another class (for calls whose
// native code writes the object's fields, where a lookalike class would take the write at the wrong place).
bool Invoke(void* object, int call, void* parms, uint16_t parms_size, bool exact_class = false)
{
    const BuildInfo* build = CurrentBuild();
    if (!object || !build || !build->sites || call < 0 || call >= kCallSites) return false;
    const BuildSites& s = *build->sites;
    auto* base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    const uint64_t process_event = reinterpret_cast<uint64_t>(base) + s.process_event_rva;
    __try {
        void* fn = *reinterpret_cast<void* volatile*>(base + s.calls[call].cache_rva);
        if (!fn) return false;
        if (*reinterpret_cast<const volatile uint16_t*>(static_cast<uint8_t*>(fn) + kParmsSizeOffset) != parms_size) return false;
        if (exact_class && *reinterpret_cast<void* const volatile*>(static_cast<uint8_t*>(object) + kClassOffset) !=
                               *reinterpret_cast<void* const volatile*>(static_cast<uint8_t*>(fn) + kOuterOffset))
            return false;
        auto* const* vtable = *reinterpret_cast<void* const* const*>(object);
        if (reinterpret_cast<uint64_t>(vtable[s.process_event_slot]) != process_event) return false;
        reinterpret_cast<ProcessEventFn>(process_event)(object, fn, parms);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SetText(void* text_block, const wchar_t* text)
{
    FStringView parms{text ? text : L"", int32_t((text ? wcslen(text) : 0) + 1), 0};
    parms.max = parms.num;
    return Invoke(text_block, CallSetText, &parms, sizeof parms);
}

bool SetVisibility(void* widget, uint8_t visibility)
{
    uint8_t parms = visibility;
    return Invoke(widget, CallSetVisibility, &parms, 1);
}

bool SetSelectedIndex(void* image_set, int32_t index)
{
    int32_t parms = index;
    return Invoke(image_set, CallSetSelectedIndex, &parms, sizeof parms);
}

bool SetRenderScale(void* widget, float x, float y)
{
    float parms[2] = {x, y};
    return Invoke(widget, CallSetRenderScale, parms, sizeof parms);
}

bool SetRenderPivot(void* widget, float x, float y)
{
    float parms[2] = {x, y};
    return Invoke(widget, CallSetRenderTransformPivot, parms, sizeof parms);
}

bool SetPadding(void* box, const Margin& padding)
{
    Margin parms = padding;
    return Invoke(box, CallSetPadding, &parms, sizeof parms);
}

bool SetDesiredCount(void* box, int32_t count)
{
    int32_t parms = count;
    return Invoke(box, CallSetDesiredCount, &parms, sizeof parms);
}

void* ChildAt(void* box, int32_t index)
{
    struct { int32_t index; int32_t pad; void* result; } parms{index, 0, nullptr};
    return Invoke(box, CallGetChildAt, &parms, sizeof parms) ? parms.result : nullptr;
}

bool SetItemCount(void* box, int32_t count)
{
    int32_t parms = count;
    return Invoke(box, CallSetItemCount, &parms, sizeof parms);
}

bool RefreshItems(void* box)
{
    uint64_t unused = 0;   // no parameters (ParmsSize 0)
    return Invoke(box, CallRefreshItems, &unused, 0);
}

// SetSelectedIndex(UserIndex, SlotIndex, InAnimateScroll, ForceCallback, InRootWidget): ParmsSize 0x18.
bool SelectItem(void* box, int32_t index, bool force_callback)
{
    struct { int32_t user; int32_t slot; uint8_t animate; uint8_t force; uint8_t pad[6]; void* root; } parms{};
    static_assert(sizeof parms == 0x18, "SetSelectedIndex parameters");
    parms.slot = index;
    parms.force = force_callback ? 1 : 0;
    return Invoke(box, CallBoxSetSelectedIndex, &parms, sizeof parms);
}

bool RefreshItem(void* box, int32_t index)
{
    int32_t parms = index;
    return Invoke(box, CallRefreshItem, &parms, sizeof parms);
}

bool SetOpacity(void* widget, float opacity)
{
    float parms = opacity;
    return Invoke(widget, CallSetRenderOpacity, &parms, sizeof parms);
}

bool SetTranslation(void* widget, float x, float y)
{
    float parms[2] = {x, y};
    return Invoke(widget, CallSetRenderTranslation, parms, sizeof parms);
}

// SetLayout(const FAnchorData&): ParmsSize 0x28.
bool SetLayout(void* slot, const AnchorData& layout)
{
    AnchorData parms = layout;
    return Invoke(slot, CallSlotSetLayout, &parms, sizeof parms, true);
}

// AddChildToCanvas(Content) -> UEndCanvasPanelSlot*: ParmsSize 0x10.
void* AddToCanvas(void* panel, void* widget)
{
    struct { void* content; void* result; } parms{widget, nullptr};
    return Invoke(panel, CallAddChildToCanvas, &parms, sizeof parms, true) ? parms.result : nullptr;
}

// UWidgetBlueprintLibrary::Create(WorldContextObject, WidgetType, OwningPlayer) -> UUserWidget*: ParmsSize 0x20. A
// static function: its native code doesn't use the object it runs on, so it runs on the context (a widget of the
// screen, with a ProcessEvent the table knows). No owning player: the game's first local player, as for its own menus.
void* CreateWidget(void* context, void* widget_class)
{
    if (!widget_class) return nullptr;
    struct { void* context; void* type; void* player; void* result; } parms{context, widget_class, nullptr, nullptr};
    return Invoke(context, CallCreateWidget, &parms, sizeof parms) ? parms.result : nullptr;
}

// SetClipping(EWidgetClipping): ParmsSize 1.
bool SetClipping(void* widget, uint8_t clipping)
{
    uint8_t parms = clipping;
    return Invoke(widget, CallSetClipping, &parms, 1);
}

// GetCachedGeometry() -> FGeometry: ParmsSize 0x38.
bool CachedGeometry(void* widget, Geometry* out)
{
    Geometry parms{};
    if (!Invoke(widget, CallGetCachedGeometry, &parms, sizeof parms)) return false;
    *out = parms;
    return true;
}

// SetAutoSize(bool): ParmsSize 1.
bool SetAutoSize(void* slot, bool auto_size)
{
    uint8_t parms = auto_size ? 1 : 0;
    return Invoke(slot, CallSlotSetAutoSize, &parms, 1, true);
}

// SetCullingBoundsExtension(FMargin): ParmsSize 0x10.
bool SetCulling(void* box, const Margin& extension)
{
    Margin parms = extension;
    return Invoke(box, CallSetCullingBounds, &parms, sizeof parms);
}

// ForceLayoutPrepass(): no parameters. The widget's desired sizes follow the texts set this frame.
bool LayoutPrepass(void* widget)
{
    uint64_t unused = 0;
    return Invoke(widget, CallForceLayoutPrepass, &unused, 0);
}

// GetDesiredSize() -> FVector2D: ParmsSize 8.
bool DesiredSize(void* widget, Vec2* out)
{
    Vec2 parms{};
    if (!Invoke(widget, CallGetDesiredSize, &parms, sizeof parms)) return false;
    *out = parms;
    return true;
}

// GetScrollOffset() -> float: ParmsSize 4.
bool ScrollOffset(void* box, float* out)
{
    float parms = 0.0f;
    if (!Invoke(box, CallGetScrollOffset, &parms, sizeof parms)) return false;
    *out = parms;
    return true;
}

const GameOps kRealOps = {SetText, SetVisibility, SetSelectedIndex, SetRenderScale, SetRenderPivot,
                          SetPadding, SetDesiredCount, ChildAt, SetItemCount, RefreshItems,
                          SelectItem, RefreshItem, SetOpacity,
                          SetTranslation, SetLayout, AddToCanvas, CreateWidget, SetClipping, CachedGeometry,
                          SetAutoSize, SetCulling, LayoutPrepass, DesiredSize, ScrollOffset};
const GameOps* g_ops = &kRealOps;

}  // namespace

const GameOps& Game() { return *g_ops; }

void SetGameOpsForTesting(const GameOps* ops) { g_ops = ops ? ops : &kRealOps; }

void* ReadPtr(const void* object, uint32_t offset)
{
    if (!object) return nullptr;
    __try {
        return *reinterpret_cast<void* const volatile*>(static_cast<const uint8_t*>(object) + offset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool ReadBytes(const void* object, uint32_t offset, void* out, size_t size)
{
    if (!object) return false;
    __try {
        memcpy(out, static_cast<const uint8_t*>(object) + offset, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteF32(void* object, uint32_t offset, float value)
{
    if (!object) return false;
    __try {
        *reinterpret_cast<volatile float*>(static_cast<uint8_t*>(object) + offset) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

}  // namespace rui
