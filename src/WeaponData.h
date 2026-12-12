#pragma once

#include "OutfitEffects.h"
#include "StockWeapons.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Read stock templates without modifying them. New rows are built by WeaponRegistry.
namespace weapon_data {

using Name = std::uint64_t;
using Key = Name(*)(const char*);

template<class T>
inline T Read(const std::byte* at) {
    T value;
    std::memcpy(&value, at, sizeof(value));
    return value;
}

inline const stock_weapons::Weapon* Template(const outfit_effects::WeaponSkin& item) {
    for (const auto& w : stock_weapons::weapons) {
        if (w.player == item.player && (item.profile.baseWeapon.empty() || item.profile.baseWeapon == w.id)) return &w;
    }
    return nullptr;
}

inline std::string SkillId(const char* weapon, std::size_t index) {
    return std::string(weapon) + "_0" + static_cast<char>('0' + index) + "_0001";
}

// UEndDataObjectBase stores a frozen TMap<FName, int32> and an array of
// rows. Offsets in TMemoryImagePtr are signed and relative to the pointer.
struct Table {
    std::byte* memory{};
    std::size_t size{};
    std::size_t stride{};

    std::byte* Find(Name key) const {
        if (!memory || size < 0x58 || !key || !stride) return nullptr;
        const auto count = Read<unsigned>(memory + 8);
        const auto offset = Read<std::uint64_t>(memory + 0x48);
        if (Read<std::uint64_t>(memory) != 0xb1 || !count || count > 8192 ||
            count != Read<unsigned>(memory + 0x50) || count > (size - 0x58) / 20 ||
            !(offset & 1) || (offset >> 1) > size - 0x48) return nullptr;
        const auto begin = (offset >> 1) + 0x48;
        if (begin < 0x58 + 20 * count || count > (size - begin) / stride) return nullptr;
        for (unsigned i = 0; i < count; ++i) {
            const auto* pair = memory + 0x58 + i * 20;
            if (Read<Name>(pair) != key) continue;
            const auto row = Read<unsigned>(pair + 8);
            return row < count ? memory + begin + row * stride : nullptr;
        }
        return nullptr;
    }
};

} // namespace weapon_data
