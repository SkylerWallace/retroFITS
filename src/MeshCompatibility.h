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

// Converts a decompressed Rebirth UE4 IoStore export-bundle chunk. The input
// remains intact and converted receives a package only on success.
Result ConvertPackage(const std::vector<std::uint8_t>& input,
                      std::vector<std::uint8_t>& converted,
                      Target target = Target::Rebirth105);

}
