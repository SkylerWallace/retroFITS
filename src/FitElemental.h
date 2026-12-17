#pragma once
#include "OutfitEffects.h"
#include <cstddef>

namespace fit_elemental {
using outfit_effects::Materia;

// Both Steam layouts pass two socket lists and three equipment IDs to
// the affinity calculation. Only the selected affinity is copied back.
struct Affinities {
    std::byte* weapon;
    std::byte* armor;
    std::uint64_t equipment[3];
    std::uint32_t attackElements;
    float attackBonus;
    std::array<std::uint8_t, 4> resistance;
    std::uint8_t statusResistance[19];
};
static_assert(offsetof(Affinities, attackElements) == 0x28);
static_assert(offsetof(Affinities, resistance) == 0x30);
static_assert(sizeof(Affinities) == 0x48);

// The game reads 2 * pairs + singles records, starting at +0x78.
// This temporary list holds exactly one pair or no sockets at all.
using Record = std::array<std::byte, 0x140>;
struct alignas(8) SocketPair {
    int pairs{};
    int singles{};
    std::byte reserved[0x70]{};
    Record spell{}, support{};
};
static_assert(offsetof(SocketPair, spell) == 0x78);
static_assert(offsetof(SocketPair, support) == 0x1B8);

inline bool Compatible(std::wstring_view id) {
    // Fire, Ice, Lightning, Wind, Fire and Ice, and Lightning and Wind.
    return id == L"M_MAG_004" || id == L"M_MAG_005" || id == L"M_MAG_006" ||
           id == L"M_MAG_007" || id == L"M_MAG_108" || id == L"M_MAG_109";
}

template<class Load, class Calculate>
void Apply(Affinities& native, const std::vector<Materia>& slots, Load load, Calculate calculate) {
    const auto support = std::find_if(slots.begin(), slots.end(), [](const auto& m) {
        return m.link && m.id == outfit_effects::elementalId;
    });
    if (support == slots.end() || support->level < 1) return;
    const bool armor = support->armorVariant;
    // Rebirth uses the first Elemental pair on each side. Equipped
    // Materia take precedence even when the FIT has a higher level.
    if (armor ? native.resistance != std::array<std::uint8_t, 4>{} : native.attackElements != 0) return;
    const auto spell = std::find_if(slots.begin(), slots.end(), [&](const auto& m) {
        return m.link == support->link && m.level > 0 && Compatible(m.id);
    });
    if (spell == slots.end()) return;

    struct alignas(16) Scratch {
        std::uint64_t padding; // Align the embedded records like the player's socket lists.
        SocketPair sockets;
    };
    Scratch selected{}, unused{};
    auto& pair = selected.sockets;
    auto& empty = unused.sockets;
    if (!load(pair.spell, *spell) || !load(pair.support, *support)) return;
    pair.pairs = 1;
    // Attribute is bit 0 on the spell. Both records must be active.
    pair.spell[0xF0] = std::byte{1};
    pair.spell[0x13C] = pair.support[0x13C] = std::byte{1};
    Affinities fit{};
    fit.weapon = reinterpret_cast<std::byte*>(armor ? &empty : &pair);
    fit.armor = reinterpret_cast<std::byte*>(armor ? &pair : &empty);
    std::copy_n(native.equipment, 3, fit.equipment);
    fit.attackBonus = native.attackBonus;
    calculate(&fit);
    if (armor) {
        native.resistance = fit.resistance;
    } else if (fit.attackElements) {
        native.attackElements = fit.attackElements;
        native.attackBonus = fit.attackBonus;
    }
}
} // namespace fit_elemental
