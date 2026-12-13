#pragma once

#include "OutfitAppearance.h"
#include "OutfitEffects.h"

namespace changing_room {

using outfit_appearance::Choice;

// The native grid owns an item ID per portrait. Keep that ID with its
// presentation and selection state, including when several rows share it.
struct Row {
    std::uint64_t item{};
    Choice choice{};
    outfit_effects::FamilyRow family;
    bool equipped{};
    bool focused{};
    bool appearanceOnly{};
    std::uint64_t billboard{};
    std::uint64_t portraitTexture{};

    bool CanEquip(const Choice& selected, const std::vector<outfit_effects::Effects>& effects) const {
        if (appearanceOnly) return false;
        if (!selected.custom) return !choice.custom;
        const auto i = selected.custom - 1;
        return i < effects.size() && effects[i].equippable && !effects[i].hidden &&
            std::find(family.variants.begin(), family.variants.end(), i) != family.variants.end();
    }
};

// A recycled tile no longer represents its old row. Several different tiles
// can still share one texture, including sprites from the same atlas.
inline void BindPortrait(std::vector<Row>& rows, int index, std::uint64_t billboard,
                         std::uint64_t texture) {
    if (billboard) {
        for (auto& row : rows) {
            if (row.billboard == billboard) row.billboard = row.portraitTexture = 0;
        }
    }
    if (index < 0 || index >= static_cast<int>(rows.size())) return;
    rows[index].billboard = billboard;
    rows[index].portraitTexture = billboard ? texture : 0;
}

// Focus can sit at either edge of the strip. Cover a viewport in both
// directions without forcing full detail for the entire outfit catalog.
template<class IsLive>
void CollectPortraits(const std::vector<Row>& rows, int focus, int visible, IsLive live,
                      std::vector<std::uint64_t>& textures) {
    textures.clear();
    if (focus < 0 || focus >= static_cast<int>(rows.size())) return;
    const int span = visible > 0 ? visible : 4;
    const int first = focus - std::min(focus, span - 1);
    const int end = focus + std::min(static_cast<int>(rows.size()) - focus, span);
    for (int i = first; i < end; ++i) {
        const auto& row = rows[i];
        if (row.portraitTexture && live(row.billboard) &&
            std::find(textures.begin(), textures.end(), row.portraitTexture) == textures.end())
            textures.push_back(row.portraitTexture);
    }
}

inline int PublishOrder(const std::vector<Row>& rows, std::uint64_t* items, int& equipped) {
    int focus = -1;
    equipped = -1;
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        items[i] = rows[i].item;
        if (rows[i].equipped) equipped = i;
        if (rows[i].focused) focus = i;
    }
    return focus;
}

inline bool IncludeImport(const outfit_effects::Effects& effects, bool allowLooks,
                          bool beachwear, bool hasBeachwearSlot) {
    if (effects.hidden) return false;
    if (beachwear) return effects.equippable && hasBeachwearSlot;
    return effects.equippable || allowLooks;
}

enum class Action {
    Variants, Options, Equip, Appearance, Match, Customize, Palette, SetValue,
    Modifiers
};

struct Command {
    Action action;
    Choice choice{};
    int setting = -1;
    int value = 0;
    int page = 0;
};

struct Button {
    std::wstring label;
    Command command;
};

// Leave room for navigation and Cancel on large wardrobe profiles.
constexpr int perPage = 7;
inline std::vector<Button> Page(const std::vector<Button>& buttons, Command current) {
    if (buttons.size() <= perPage) return buttons;
    const auto count = static_cast<int>(buttons.size());
    const int first = std::clamp(current.page, 0, (count - 1) / perPage) * perPage;
    const int last = std::min(first + perPage, count);
    std::vector<Button> result(buttons.begin() + first, buttons.begin() + last);
    if (last < count) {
        current.page = last / perPage;
        result.push_back({L"Next Page", current});
    }
    if (first) {
        current.page = first / perPage - 1;
        result.push_back({L"Previous Page", current});
    }
    return result;
}

} // namespace changing_room
