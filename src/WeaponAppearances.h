#pragma once

#include "PlayerRoster.h"
#include "StockWeapons.h"

#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace loose_weapon {

// A split weapon can keep the donor's WE number while changing the owner
// in the folder name. Never assign it to a player by number alone.
inline int Player(std::wstring_view path) {
    constexpr std::wstring_view root = L"/game/character/weapon/";
    if (path.substr(0, root.size()) != root) return -1;
    path.remove_prefix(root.size());
    const auto model = path.find(L"/model/");
    if (model == path.npos || model < 12 || path.find(L'/') != model) return -1;
    const auto leaf = path.substr(model + 7);
    if (leaf.size() != 9 || leaf.substr(0, 2) != L"we" || leaf[6] != L'_' ||
        leaf.find_first_not_of(L"0123456789", 7) != leaf.npos ||
        leaf.substr(2, 4).find_first_not_of(L"0123456789") != leaf.npos ||
        path.substr(0, 9) != leaf || path[9] != L'_') return -1;
    const auto owner = path.substr(10, model - 10);
    const auto token = owner.substr(0, owner.find(L'_'));
    for (int i = 0; i < player_roster::weaponAppearanceCount; ++i) {
        const auto name = std::wstring_view(player_roster::characters[i].profile);
        if (token.size() != name.size() &&
            (token.size() != name.size() + 1 || token.back() != L's')) continue;
        if (_wcsnicmp(token.data(), name.data(), name.size()) == 0) return i;
    }
    return -1;
}

// Only infer a donor when the mesh itself references the stock physics
// asset for the same slot. A renamed folder alone isn't evidence of a rig.
inline std::wstring Donor(const std::wstring& mesh, const std::vector<std::wstring>& names) {
    const auto leaf = mesh.substr(mesh.rfind(L'/') + 1);
    for (const auto& weapon : stock_weapons::weapons) {
        const std::string_view path(weapon.mesh);
        const auto slot = path.substr(path.rfind('.') + 1);
        if (slot.size() != leaf.size() || !std::equal(slot.begin(), slot.end(), leaf.begin())) continue;
        const std::wstring donor(path.begin(), path.begin() + path.rfind('.'));
        if (_wcsicmp(donor.c_str(), mesh.c_str()) == 0) return {};
        const auto physics = donor + L"_PhysicsAsset";
        for (const auto& name : names) {
            if (_wcsicmp(name.c_str(), physics.c_str()) == 0) return donor;
        }
    }
    return {};
}

} // namespace loose_weapon

namespace weapon_looks {

// A glow controller registers its colors with the world under the weapon's mesh
// component, and only unregistering the controller releases them. Two registered
// controllers on one weapon therefore alternate their colors, even if one no
// longer ticks or lists a mesh. Keep one at a time and rebuild it per mesh.
struct GlowSwap {
    std::uint64_t actor{};
    std::uint64_t controller{};
    std::uint64_t equipped{};
    std::uint64_t replacement{};
    std::uint64_t overrides{};
    bool active{};

    // Call once the replacement mesh is showing. Null settings mean no glow.
    template<class Engine>
    bool Apply(Engine& engine, void* target, void* settings) {
        void*& slot = engine.Controller(target);
        if (!active) {
            if (!slot && !settings) return true;
            actor = engine.Weak(target);
            equipped = engine.Weak(slot ? engine.Settings(slot) : nullptr);
            overrides = engine.Weak(engine.Override(target));
            active = true;
        }
        if (auto* old = slot) {
            slot = nullptr;
            engine.Destroy(target, old);
        }
        if (!settings) return true;
        auto* previous = engine.Override(target);
        engine.Override(target) = settings;
        auto* added = engine.Create(target, settings);
        if (!added) {
            engine.Override(target) = previous;
            return false;
        }
        slot = added;
        controller = engine.Weak(added);
        replacement = engine.Weak(settings);
        return true;
    }

    // Call before changing the mesh again. A controller or override the game
    // has installed in the meantime belongs to the game.
    template<class Engine>
    void Release(Engine& engine) {
        auto* target = active ? engine.Object(actor) : nullptr;
        if (target) {
            if (auto* added = controller ? engine.Object(controller) : nullptr) {
                void*& slot = engine.Controller(target);
                if (slot == added) slot = nullptr;
                engine.Destroy(target, added);
            }
            auto* settings = replacement ? engine.Object(replacement) : nullptr;
            if (settings && engine.Override(target) == settings)
                engine.Override(target) = overrides ? engine.Object(overrides) : nullptr;
        }
        controller = replacement = 0;
    }

    // Call after Release, once the equipped mesh is showing.
    template<class Engine>
    bool Restore(Engine& engine, void* settings) {
        auto* target = active ? engine.Object(actor) : nullptr;
        *this = {};
        if (!target || !settings) return true;
        void*& slot = engine.Controller(target);
        if (!slot) slot = engine.Create(target, settings);
        return slot != nullptr;
    }
};

// A missing preview binding should fall back to a mesh swap once, without
// tearing down and rebuilding the fallback on every menu tick.
struct PreviewRequest {
    std::uint64_t failed{};

    template<class Restore, class Request>
    bool Show(std::uint64_t item, std::uint64_t current, Restore restore, Request request) {
        if (!item) {
            failed = 0;
            return false;
        }
        if (item != current && item == failed) return false;
        restore();
        failed = 0;
        if (item == current || request(item)) return true;
        failed = item;
        return false;
    }
};

// One per player. The catalog only grows during registration. Retain an
// index, never a pointer to a skin, actor, or component that could be replaced.
class SelectionCache {
    std::string look, item;
    std::size_t catalogSize{};
    std::size_t selection{};
    bool valid{};

public:
    template<class Resolve>
    std::size_t Get(const std::string& skinKey, const std::string& itemKey,
                    std::size_t count, Resolve resolve) {
        if (!valid || look != skinKey || item != itemKey || catalogSize != count) {
            selection = resolve();
            look = skinKey;
            item = itemKey;
            catalogSize = count;
            valid = true;
        }
        return selection;
    }
};

// Zack shares Cloud's mod meshes and their unlock gates but keeps his own
// selection. Prefer the author's Zack version even for an older saved look.
// Return skins.size() when the appearance belongs to a different character.
template<class Skin>
std::size_t ForPlayer(const std::vector<Skin>& skins, std::size_t index, std::uint8_t player) {
    const auto& skin = skins[index];
    if (skin.player == player) return index;
    if (player != player_roster::zack || skin.player != 0 || skin.vanilla) return skins.size();
    for (std::size_t i = 0; i < skins.size(); ++i) {
        const auto& other = skins[i];
        if (other.player != player || other.vanilla) continue;
        if (_stricmp(other.mesh.c_str(), skin.mesh.c_str()) == 0 ||
            (!skin.sourcePlugin.empty() && skin.sourcePlugin == other.sourcePlugin &&
             _wcsicmp(skin.name.c_str(), other.name.c_str()) == 0)) return i;
    }
    return index;
}

} // namespace weapon_looks
