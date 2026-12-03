#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace portrait_png {
struct Image {
    std::uint32_t width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
};

// Resolve a relative PNG under a trusted portrait directory.
std::filesystem::path Resolve(const std::filesystem::path& root,
                              const std::filesystem::path& relative);
Image Decode(const std::filesystem::path& png);
}
