#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <string_view>
#include <vector>

namespace native_registration {

struct ImageSection {
    std::uintptr_t start{};
    std::size_t size{};

    bool Contains(std::uintptr_t address, std::size_t length) const {
        return address >= start && length <= size && address - start <= size - length;
    }
};

struct Image {
    ImageSection code, readOnly;
};

// Index possible registration pairs only during installation. Later lookups
// use the live image, and each lookup still checks every matching wrapper.
class LookupPass {
    using Entries = std::vector<const std::byte*>;
    std::array<Entries, 256> buckets;
    inline static thread_local const LookupPass* active{};
    const LookupPass* previous = active;
    Image image;

    static std::uintptr_t Pointer(const std::byte* field) {
        std::uintptr_t value;
        std::memcpy(&value, field, sizeof(value));
        return value;
    }

    static std::size_t Count(ImageSection data) {
        const auto words = data.size / sizeof(std::uintptr_t);
        return words ? words - 1 : 0;
    }

public:
    explicit LookupPass(Image sections) : image(sections) {
        const auto& data = image.readOnly;
        if (!data.start || !image.code.start) return;
        const auto* base = reinterpret_cast<const std::byte*>(data.start);
        try {
            for (std::size_t i = 0; i < Count(data); ++i) {
                const auto* entry = base + i * sizeof(std::uintptr_t);
                const auto name = Pointer(entry);
                if (!data.Contains(name, 1) || !image.code.Contains(Pointer(entry + sizeof(name)), 1)) continue;
                buckets[*reinterpret_cast<const unsigned char*>(name)].push_back(entry);
            }
            active = this;
        } catch (const std::bad_alloc&) {
            // A partial index must never hide an ambiguous match.
            active = nullptr;
        }
    }

    LookupPass(const LookupPass&) = delete;
    LookupPass& operator=(const LookupPass&) = delete;
    ~LookupPass() { active = previous; }

    template<class Match>
    static std::uintptr_t Find(Image sections, std::string_view name, std::size_t wrapperSize, Match match) {
        const auto& code = sections.code;
        const auto& readOnly = sections.readOnly;
        if (!code.start || !readOnly.start || name.empty() || !wrapperSize) return 0;
        const Entries* entries = nullptr;
        if (active && active->image.code.start == code.start && active->image.code.size == code.size &&
            active->image.readOnly.start == readOnly.start && active->image.readOnly.size == readOnly.size) {
            entries = &active->buckets[static_cast<unsigned char>(name.front())];
        }
        const auto count = entries ? entries->size() : Count(readOnly);
        std::uintptr_t resolved{};
        for (std::size_t i = 0; i < count; ++i) {
            const auto* entry = entries ? (*entries)[i] :
                reinterpret_cast<const std::byte*>(readOnly.start) + i * sizeof(std::uintptr_t);
            const auto registeredName = Pointer(entry);
            if (!readOnly.Contains(registeredName, name.size() + 1)) continue;
            const auto* candidateName = reinterpret_cast<const char*>(registeredName);
            if (candidateName[name.size()] || std::memcmp(candidateName, name.data(), name.size()) != 0) continue;
            const auto wrapper = Pointer(entry + sizeof(registeredName));
            if (!code.Contains(wrapper, wrapperSize)) continue;
            const auto target = match(wrapper, code, readOnly);
            if (!target) continue;
            if (resolved && resolved != target) return 0;
            resolved = target;
        }
        return resolved;
    }
};

} // namespace native_registration
