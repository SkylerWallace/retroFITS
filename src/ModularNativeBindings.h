#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include "third_party/rebirth_addr/rebirth_addr.h"

namespace modular_native {

struct Section {
    const std::byte* data;
    std::size_t size;
};

struct Bindings {
    const void* processEvent = nullptr;
    const void* objectChunks = nullptr;
    bool hooked = false;
};

// Patterns describe instruction sequences, with rel32 displacements masked.
// Multiple copies of an accessor are safe only when all resolve to the same target.
template<std::size_t N, class ResolveMatch>
std::uintptr_t FindUniqueTarget(Section text, const int (&pattern)[N], ResolveMatch resolveMatch) {
    std::uintptr_t target{};
    for (std::size_t offset = 0; offset + N <= text.size; ++offset) {
        std::size_t i = 0;
        while (i < N && (pattern[i] < 0 || std::to_integer<int>(text.data[offset + i]) == pattern[i])) ++i;
        if (i != N) continue;
        const auto match = resolveMatch(text.data + offset);
        if (!match || (target && target != match)) return 0;
        target = match;
    }
    return target;
}

inline std::uintptr_t RipTarget(const std::byte* displacement) {
    std::int32_t relative{};
    std::memcpy(&relative, displacement, sizeof(relative));
    return reinterpret_cast<std::uintptr_t>(displacement + sizeof(relative)) + relative;
}

inline Bindings Resolve(Section text, Section data) {
    constexpr int weakObject[] = {
        0x44,0x8B,0x49,0x04,0x45,0x33,0xC0,0x45,0x85,0xC9,0x74,0x4F,0x8B,0x01,0x85,0xC0,
        0x78,0x49,0x3B,0x05,-1,-1,-1,-1,0x7D,0x41,0x99,0xB9,0x00,0x00,0x01,0x00,
        0xF7,0xF9,0x48,0x63,0xC8,0x48,0x63,0xC2,0x48,0x8D,0x14,0x40,
        0x48,0x8B,0x05,-1,-1,-1,-1,0x48,0x8B,0x0C,0xC8,0x48,0x8D,0x04,0xD1,
        0x48,0x85,0xC0,0x74,0x1B,0x44,0x39,0x48,0x10,
    };
    constexpr int processEvent[] = {
        0x40,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0xB8,0xF0,0x00,0x00,0x00,
        0xE8,-1,-1,-1,-1,0x48,0x2B,0xE0,0x48,0x8D,0x6C,0x24,0x30,0x48,0x89,0x9D,0x18,0x01,0x00,0x00,
        0x48,0x8B,0x05,-1,-1,-1,-1,0x48,0x33,0xC5,0x48,0x89,0x85,0xB0,0x00,0x00,0x00,
        0x8B,0x41,0x0C,0x45,0x33,0xF6,0x3B,0x05,-1,-1,-1,-1,0x4D,0x8B,0xE8,0x48,0x8B,0xFA,0x48,0x8B,0xF1,
    };
    const auto start = reinterpret_cast<std::uintptr_t>(data.data);
    if (!text.data || !data.data || data.size < 32) return {};
    const auto chunks = FindUniqueTarget(text, weakObject, [&](const std::byte* weak) {
        const auto table = RipTarget(weak + 47);
        const auto count = RipTarget(weak + 20);
        return table >= start && table - start <= data.size - 32 && table % alignof(void*) == 0 &&
            count == table + 0x14 ? table : std::uintptr_t{};
    });
    if (!chunks) return {};
    auto dispatch = FindUniqueTarget(text, processEvent, [](const std::byte* entry) {
        return reinterpret_cast<std::uintptr_t>(entry);
    });
    const bool hooked = !dispatch;
    if (hooked) {
        // Only accept the game's named entry when a detour replaced its
        // prologue. Call through the hook and retain the body and table checks.
        constexpr auto name = "ue.UObject.ProcessEvent";
        if (rebirth_addr::resolve(name).status != rebirth_addr::Status::CheckFailed) return {};
        const auto callable = rebirth_addr::resolve(name, true);
        const auto base = reinterpret_cast<std::uintptr_t>(text.data);
        constexpr auto length = sizeof(processEvent) / sizeof(processEvent[0]);
        if (!callable || text.size < length || callable.address < base ||
            callable.address - base > text.size - length) return {};
        dispatch = callable.address;
        const auto* entry = reinterpret_cast<const unsigned char*>(dispatch);
        // The stack probe call follows the register saves and frame size.
        for (std::size_t i = 17; i < length; ++i)
            if (processEvent[i] >= 0 && entry[i] != processEvent[i]) return {};
    }
    if (RipTarget(reinterpret_cast<const std::byte*>(dispatch) + 62) != chunks + 0x14) return {};
    return {reinterpret_cast<const void*>(dispatch), reinterpret_cast<const void*>(chunks), hooked};
}

}
