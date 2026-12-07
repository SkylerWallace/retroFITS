#pragma once
#include <stddef.h>
#include <stdint.h>

namespace rui {

struct BuildSites;

// The game builds proven in the game (the 1.005 oracles in tests/oracle_105.cpp). Any other build is BuildOther: 1.3.0
// resolves its sites the same way and serves it if every site is found and checked.
enum BuildId : int { BuildOther = 0, BuildSteam105 = 1, BuildEpic105 = 2 };

struct BuildInfo {
    char name[48];             // "steam-1.005", "epic-1.005", or "build 6A16CED2/099D9000" (PE timestamp, image size)
    uint32_t timestamp;
    uint32_t image_size;
    BuildId id;
    const BuildSites* sites;   // resolved at runtime (rui_resolve.h)
    char how[640];             // how each site was found (the log line)
    char brief[96];            // short form for status()
};

// The running game's build, with its sites resolved; null if this isn't the game or a site couldn't be found
// (CheckEligible says why).
const BuildInfo* CurrentBuild();

// The build's name and id from the PE header of the image mapped at base.
BuildId NameImage(const uint8_t* base, char* name, size_t name_size, uint32_t* timestamp = nullptr,
                  uint32_t* image_size = nullptr);

// Checks every byte the hook layer and the screen rely on, in the running exe (rui_game_install.cpp). No writes.
bool CheckSites(const BuildInfo& build, char* why, size_t why_size);

}  // namespace rui
