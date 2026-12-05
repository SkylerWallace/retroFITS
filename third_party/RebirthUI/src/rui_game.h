// The game calls the screen makes, as a table so the offline tests can stand in for the game. The real table
// (rui_game.cpp) calls each UFunction through the object's own ProcessEvent: a call from inside the game's own hook,
// on its game thread, never a ProcessEvent callback. Every call checks the object's ProcessEvent slot and the
// UFunction's parameter size first, and runs under SEH: a call that can't be made returns false and does nothing.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "rui_panels.h"

namespace rui {

// ESlateVisibility
enum : uint8_t { VisVisible = 0, VisCollapsed = 1, VisHidden = 2, VisHitTestInvisible = 3, VisSelfHitTestInvisible = 4 };

// EWidgetClipping
enum : uint8_t { ClipInherit = 0, ClipToBounds = 1 };

struct Margin { float left, top, right, bottom; };

// FGeometry (SlateCore), as UWidget::GetCachedGeometry returns it: where the widget was last laid out and painted.
struct Geometry {
    Vec2 size;                  // its local size
    float scale;                // layout scale to desktop pixels
    Vec2 absolute;              // its layout position in desktop pixels
    Vec2 position;              // its local position in its parent
    float matrix[4];            // the accumulated render transform (2x2, render scales included)
    Vec2 translation;           // and its translation: the top left corner as drawn, in desktop pixels
    uint8_t has_render_transform;
    uint8_t pad[3];
};
static_assert(sizeof(Geometry) == 0x38, "FGeometry");

struct GameOps {
    bool (*set_text)(void* text_block, const wchar_t* text);
    bool (*set_visibility)(void* widget, uint8_t visibility);
    bool (*set_selected_index)(void* image_set, int32_t index);
    bool (*set_render_scale)(void* widget, float x, float y);
    bool (*set_render_pivot)(void* widget, float x, float y);
    bool (*set_padding)(void* box, const Margin& padding);
    bool (*set_desired_count)(void* box, int32_t count);
    void* (*child_at)(void* box, int32_t index);
    bool (*set_item_count)(void* box, int32_t count);
    bool (*refresh_items)(void* box);
    bool (*select_item)(void* box, int32_t index, bool force_callback);   // UEndVirtualScrollBox::SetSelectedIndex
    bool (*refresh_item)(void* box, int32_t index);
    bool (*set_opacity)(void* widget, float opacity);
    // 1.2
    bool (*set_translation)(void* widget, float x, float y);
    bool (*set_layout)(void* slot, const AnchorData& layout);              // UEndCanvasPanelSlot only
    void* (*add_to_canvas)(void* panel, void* widget);                      // UEndCanvasPanel only: the new slot
    void* (*create_widget)(void* context, void* widget_class);              // a new user widget of that class
    bool (*set_clipping)(void* widget, uint8_t clipping);                   // UWidget::SetClipping
    bool (*cached_geometry)(void* widget, Geometry* out);                   // UWidget::GetCachedGeometry
    bool (*set_auto_size)(void* slot, bool auto_size);                      // UEndCanvasPanelSlot only
    bool (*set_culling)(void* box, const Margin& extension);               // UEndVirtualScrollBox::SetCullingBoundsExtension
    bool (*layout_prepass)(void* widget);                                   // UWidget::ForceLayoutPrepass
    bool (*desired_size)(void* widget, Vec2* out);                          // UWidget::GetDesiredSize, after a prepass
    // 1.2, turn 4
    bool (*scroll_offset)(void* box, float* out);                           // UEndVirtualScrollBox::GetScrollOffset
};

// The ops in use: the real ones unless a test set others.
const GameOps& Game();
void SetGameOpsForTesting(const GameOps* ops);

// Reads a pointer-sized field, or null on a fault.
void* ReadPtr(const void* object, uint32_t offset);

// Reads size bytes at object + offset, or false on a fault (or a null object).
bool ReadBytes(const void* object, uint32_t offset, void* out, size_t size);
inline bool ReadU8(const void* object, uint32_t offset, uint8_t* out) { return ReadBytes(object, offset, out, 1); }
inline bool ReadI32(const void* object, uint32_t offset, int32_t* out) { return ReadBytes(object, offset, out, 4); }

// Writes one float at object + offset, or false on a fault (or a null object). For plain data the game reads as it
// draws (a brush's tint), where no setter exists.
bool WriteF32(void* object, uint32_t offset, float value);

}  // namespace rui
