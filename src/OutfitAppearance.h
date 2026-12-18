#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace outfit_appearance {

struct Choice {
    std::uint64_t spec{};
    int variant{};
    std::size_t custom{};
    wchar_t label[64]{};

    // Native costume IDs distinguish helmet states. Imported variants each
    // have their own catalog entry, even when they share progression.
    bool Selected() const { return custom || spec; }
    bool Same(const Choice& other) const { return custom == other.custom && spec == other.spec; }
};

// Tifa's standard body depends on the separate glove weapon for its hands.
inline bool NeedsStandardGloves(const Choice& visible, std::uint64_t standardSpec,
                               bool usesStandardMesh) {
    return visible.custom ? usesStandardMesh : visible.spec && visible.spec == standardSpec;
}

// The save reader runs before the new world's inventory and flags are
// available. Keep the selection inert until a character or menu needs it.
struct RestoredFit {
    Choice pending{};

    const Choice& ForSave(const Choice& active) const {
        return pending.Selected() ? pending : active;
    }

    template<class CanWear>
    bool Resolve(Choice& active, CanWear canWear) {
        if (!pending.Selected()) return true;
        const auto saved = pending;
        pending = {}; // A native unlock query can call back into the menu.
        if (!canWear(saved)) return false;
        active = saved;
        return true;
    }
};

template<std::size_t Players>
struct Wardrobe {
    std::array<Choice, Players> looks{};
    struct Preview { std::uint8_t player; Choice choice; };
    std::optional<Preview> preview;

    // An empty preview explicitly previews Match Equipped Outfit. No preview
    // means we should keep showing the last confirmed look.
    const Choice& Visible(std::uint8_t player, const Choice& equipped, bool menu) const {
        const auto& look = menu && preview && preview->player == player ? preview->choice : looks[player];
        return look.Selected() ? look : equipped;
    }

    bool PreviewLook(std::uint8_t player, const Choice& choice) {
        const auto& previous = preview && preview->player == player ? preview->choice : looks[player];
        const bool changed = !previous.Same(choice);
        if (choice.Same(looks[player])) preview.reset();
        else preview = Preview{player, choice};
        return changed;
    }

    void Confirm(std::uint8_t player, const Choice& choice) {
        looks[player] = choice;
        preview.reset();
    }
};

} // namespace outfit_appearance
