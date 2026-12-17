#pragma once
#include <stdint.h>

// Private interface between the two matched DLLs. No Unreal objects, C++
// allocations or file handles cross the boundary during process attach.
inline constexpr uint32_t RF_FitsPairVersion = 5;
struct RF_RoomRect { float x, y, width, height; };
struct RF_RoomLayout { RF_RoomRect viewport, bar, footer, backdrop; };

struct RF_FitsPair {
    uint32_t size, version;
    void* (*key)(void* window, void* reply, const void* geometry, const void* event);
};

#ifndef RF_FITS_CLIENT
#include <cmath>
namespace settings::fits {
inline const RF_FitsPair* pair{};
inline bool HostLayout() { return pair != nullptr; }

// Both the native text panel and the optional rich FITS scroll use this
// geometry. Reject unknown anchors/sizes before moving any children.
inline bool RoomLayout(RF_RoomRect text, RF_RoomRect panel, float alignY, RF_RoomLayout& out) {
    auto valid = [](RF_RoomRect r) {
        return std::isfinite(r.x) && std::isfinite(r.y) &&
               r.width > 20 && r.width < 3000 && r.height > 0 && r.height < 1800;
    };
    if (!valid(text) || !valid(panel) || !(alignY >= 0 && alignY <= 1)) return false;
    const RF_RoomRect view{text.x, text.y, text.width - 14, 340};
    out = {view, {view.x + view.width + 7, view.y, 5, view.height},
           {view.x, view.y + view.height + 6, view.width, 28},
           {panel.x - 24, panel.y + (432 - panel.height) * alignY - 10, panel.width + 48, 432}};
    return true;
}

inline bool Connect(const RF_FitsPair* candidate) {
    if (pair || !candidate || candidate->size != sizeof(RF_FitsPair) ||
        candidate->version != RF_FitsPairVersion || !candidate->key) return false;
    pair=candidate;
    return true;
}
}
#endif
