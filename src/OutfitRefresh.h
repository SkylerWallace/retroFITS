#pragma once

#include <cstddef>
#include <cstdint>

namespace outfit_effects {

// The game can reuse the same character memory after a load. Changing saves
// or rebuilding definitions must reapply effects even when pointers match.
struct RefreshInputs {
    const void* playerState{};
    std::uint64_t generation{};
    std::uint64_t effectRevision{};
    std::uint64_t spec{};
    std::size_t custom{};
    std::uint64_t storySpec{};
    std::uint64_t editorRevision{};

    bool SameCharacter(const RefreshInputs& other) const {
        return playerState == other.playerState && generation == other.generation;
    }

    bool Unchanged(const RefreshInputs& other) const {
        return SameCharacter(other) && effectRevision == other.effectRevision &&
            spec == other.spec && custom == other.custom && storySpec == other.storySpec &&
            editorRevision == other.editorRevision;
    }
};

} // namespace outfit_effects
