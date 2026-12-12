#pragma once

#include "MeshCompatibility.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace mod_containers {

using Bytes = std::vector<std::uint8_t>;
using Sha256Digest = std::array<std::uint8_t, 32>;
using Decompress = bool(*)(const std::string& method, const Bytes& source, Bytes& destination);

struct Report {
    std::size_t convertedMeshes = 0;
    std::vector<Bytes> characterRegistrations;
    std::vector<Bytes> wardrobePackages;
};

struct StockOutfit {
    std::uint8_t player;
    std::string mesh;
};

// Reads an unsigned UE4 IoStore mod. Writes a compatible copy into a new
// output directory when a mesh needs conversion or a known rig repair.
// Throws on malformed/unsupported data. The game DLL can supply its Oodle decoder.
Report Prepare(const std::filesystem::path& tocPath,
               const std::filesystem::path& outputDirectory, Decompress decode,
               mesh_compatibility::Target target = mesh_compatibility::Target::Rebirth105,
               std::string_view rigRecipe = {});
Sha256Digest Sha256(const std::filesystem::path& path);

// Apply a version-pinned metadata rewrite. Asset payloads come from the
// original local stock replacement and are never part of the recipe.
void PrepareStockFit(const std::filesystem::path& tocPath,
                     const std::filesystem::path& recipe,
                     const std::filesystem::path& outputDirectory, Decompress decode);

// Rewrite a loose outfit under /Game/RetroFITS and prepare its meshes for 1.005.
// Returns no registrations when the source does not contain a stock body mesh.
std::vector<StockOutfit> PrepareAutomaticStockFit(const std::filesystem::path& tocPath,
    const std::filesystem::path& outputDirectory, std::wstring_view plugin,
    Decompress decode, bool& recognized);

}
