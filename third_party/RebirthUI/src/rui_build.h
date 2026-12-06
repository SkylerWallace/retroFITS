#pragma once
#include <stddef.h>
#include <stdint.h>

namespace rui {

struct BuildSites;

enum BuildId : int { BuildSteam105 = 1, BuildEpic105 = 2 };

struct BuildInfo {
    const char* name;
    uint32_t timestamp;
    uint32_t image_size;
    BuildId id;
    const BuildSites* sites;
};

const BuildInfo* CurrentBuild();

// The known build whose PE header matches the image mapped at base, or null (why says which header it saw).
const BuildInfo* IdentifyImage(const uint8_t* base, char* why, size_t why_size);

// Checks every byte the hook layer and the screen rely on, in the running exe (rui_game_install.cpp). No writes.
bool CheckSites(const BuildInfo& build, char* why, size_t why_size);

}  // namespace rui
