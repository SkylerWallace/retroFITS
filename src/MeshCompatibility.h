#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace mesh_compatibility {

enum class Target { Rebirth104, Rebirth105 };

enum class Result {
    Unchanged,
    Converted,
    Unsupported,
};

struct SkinWeight {
    std::uint16_t bones[8]{};
    std::uint8_t weights[8]{};
};
using SkinWeights = std::vector<std::vector<SkinWeight>>;

// Per-component override for the vanilla LOVELESS dresses. An empty result
// means the package layout or the accessory section did not match.
SkinWeights WithoutTiara(const std::vector<std::uint8_t>& package,
                         const std::vector<std::uint8_t>& bulk,
                         int accessorySection, float tiaraHeight);

// Converts a decompressed Rebirth UE4 IoStore export-bundle chunk. The input
// remains intact and converted receives a package only on success.
Result ConvertPackage(const std::vector<std::uint8_t>& input,
                      std::vector<std::uint8_t>& converted,
                      Target target = Target::Rebirth105);

}
