#pragma once

#include "ModContainers.h"

#include <array>
#include <chrono>
#include <string>

namespace startup {

using Clock = std::chrono::steady_clock;
using Path = std::filesystem::path;
using Logger = void(*)(const char*);

// Shared by the discovery index and the separate cache ownership records.
namespace records {
std::string Stamp(const Path& path);
std::string ReadRecord(const Path& file, size_t maxBytes);
void Publish(const Path& file, const std::string& data);
}

enum class Phase { Inspect, Convert, Validate, Hash, Mount, Portraits, Count };
enum class Event { Hit, Miss, HashHit, HashMiss, Portrait, Rebuild, Count };
std::string PortraitRoot(std::string_view path);
void Begin();
void Count(Event event);
void Finish(Logger log);

struct Timer {
    explicit Timer(Phase phase) : phase(phase) {}
    ~Timer();
    Phase phase;
    Clock::time_point start = Clock::now();
};

struct PackTime {
    explicit PackTime(const std::string& label) : label(label) {}
    ~PackTime();
    const std::string& label;
    Clock::time_point start = Clock::now();
};

// Optional acceleration only. Always fall back to real inspection if a file
// identity is unreliable, the record is stale, or the cache cannot be written.
// Only a digest computed from the source during this request may replace the
// recipe's full file read. A persisted discovery hint is never sufficient.
class FreshHash {
public:
    mod_containers::Sha256Digest Verify(const Path& file) const;
private:
    friend mod_containers::Sha256Digest DataHash(const Path&, const Path&, FreshHash*);
    std::string stamp;
    mod_containers::Sha256Digest digest{};
};
mod_containers::Sha256Digest DataHash(const Path& root, const Path& file, FreshHash* fresh = nullptr);
enum class Lookup { Miss, Hit, SourceChanged };
struct Discovery {
    Discovery(const Path& slot, const Path& pak, const Path& data, const Path& toc);
    Lookup Read(const Path& prepared, mod_containers::Report& report) const;
    void Save(const Path& prepared, const mod_containers::Report& report) const;
private:
    Path file;
    std::array<Path, 3> source;
    std::string sourceStamp;
};

} // namespace startup
