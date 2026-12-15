#pragma once

#include "MeshCompatibility.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace startup { class FreshHash; }

namespace mod_containers {

using Bytes = std::vector<std::uint8_t>;
using Sha256Digest = std::array<std::uint8_t, 32>;
using Decompress = bool(*)(const std::string& method, const Bytes& source, Bytes& destination);

// Only invoked on the first incompatible mesh, before any cache I/O.
// An empty callback means the input is an already prepared, read-only copy.
using ConversionOutput = std::function<std::filesystem::path()>;

struct Report {
    std::filesystem::path outputDirectory;
    std::size_t convertedMeshes = 0;
    std::vector<Bytes> characterRegistrations;
    std::vector<Bytes> wardrobePackages;
};

struct StockOutfit {
    std::uint8_t player;
    std::string mesh;
    bool weapon = false;
};

// Reads an unsigned UE4 IoStore mod. Writes a compatible copy into a new
// output directory when a mesh needs conversion or a known rig repair.
// Throws on malformed/unsupported data. The game DLL can supply its Oodle decoder.
Report Prepare(const std::filesystem::path& tocPath,
               const ConversionOutput& beginConversion, Decompress decode,
               mesh_compatibility::Target target = mesh_compatibility::Target::Rebirth105,
               std::string_view rigRecipe = {});

// Validate the cached PAK index and all IoStore extents without decompressing textures.
void ValidateCache(const std::filesystem::path& tocPath);
Sha256Digest Sha256(const std::filesystem::path& path);

mesh_compatibility::SkinWeights SongstressWeights(const std::filesystem::path& tocPath,
    std::string_view spec, int accessorySection, float tiaraHeight, Decompress decode);

// Apply a version-pinned metadata rewrite. Asset payloads come from the
// original local stock replacement and are never part of the recipe.
// Convert meshes against the rewritten package metadata before writing the
// single final archive. The input may retain its private .rfutoc extension.
Report PrepareStockFit(const std::filesystem::path& tocPath,
                       const std::filesystem::path& recipe,
                       const std::filesystem::path& outputDirectory, Decompress decode,
                       std::string_view rigRecipe, const startup::FreshHash& fresh);

// Relocate loose body and weapon replacements for 1.005. Unrelated packs pass through.
std::vector<StockOutfit> PrepareAutomaticStockFit(const std::filesystem::path& tocPath,
    const std::filesystem::path& outputDirectory, std::wstring_view plugin,
    Decompress decode, bool& recognized);

}
