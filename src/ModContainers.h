#pragma once

#include "MeshCompatibility.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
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

// Reads an unsigned UE4 IoStore mod. If legacy meshes are present, writes a
// compatible copy into a new output directory. Throws on malformed/unsupported
// data. The caller supplies the decoder, so the game DLL can reuse its Oodle.
Report Prepare(const std::filesystem::path& tocPath,
               const std::filesystem::path& outputDirectory, Decompress decode,
               mesh_compatibility::Target target = mesh_compatibility::Target::Rebirth105);
Sha256Digest Sha256(const std::filesystem::path& path);

// Apply a version-pinned metadata rewrite. Asset payloads come from the
// original local stock replacement and are never part of the recipe.
void PrepareStockFit(const std::filesystem::path& tocPath,
                     const std::filesystem::path& recipe,
                     const std::filesystem::path& outputDirectory, Decompress decode);

}
