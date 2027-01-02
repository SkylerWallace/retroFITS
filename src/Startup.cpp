#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>

#include "Startup.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>

namespace startup {
namespace {
namespace fs = std::filesystem;
using Digest = mod_containers::Sha256Digest;
using Bytes = mod_containers::Bytes;
using Duration = Clock::duration;
struct Stats {
    std::mutex mutex;
    Clock::time_point start;
    std::atomic<bool> finished{false};
    std::array<Duration, static_cast<size_t>(Phase::Count)> totals{};
    std::array<unsigned, static_cast<size_t>(Event::Count)> counts{};
    std::array<std::pair<Duration, std::string>, 5> slowest{};
};
Stats stats;
long long Millis(Duration d) { return std::chrono::duration_cast<std::chrono::milliseconds>(d).count(); }
} // namespace

namespace records {

// NTFS ChangeTime also changes on a rewrite with a restored last-write time.
// Decline reuse on other filesystems, on links to redirected files, and while
// a writer is active. Never use the timestamps of a directory as a proxy.
std::string Stamp(const Path& path) {
    struct Handle {
        HANDLE value;
        ~Handle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    } file{CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                      nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
    if (file.value == INVALID_HANDLE_VALUE) return {};
    wchar_t type[32]{};
    BY_HANDLE_FILE_INFORMATION info{};
    FILE_BASIC_INFO times{};
    if (!GetVolumeInformationByHandleW(file.value, nullptr, 0, nullptr, nullptr, nullptr, type, 32) ||
        _wcsicmp(type, L"NTFS") || !GetFileInformationByHandle(file.value, &info) ||
        !GetFileInformationByHandleEx(file.value, FileBasicInfo, &times, sizeof(times)) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
        !times.ChangeTime.QuadPart || !times.LastWriteTime.QuadPart ||
        !(info.nFileIndexHigh || info.nFileIndexLow)) return {};
    const std::uint64_t fields[] = {
        info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow,
        info.nFileSizeHigh, info.nFileSizeLow, static_cast<std::uint64_t>(times.CreationTime.QuadPart),
        static_cast<std::uint64_t>(times.LastWriteTime.QuadPart), static_cast<std::uint64_t>(times.ChangeTime.QuadPart)
    };
    return std::string(reinterpret_cast<const char*>(fields), sizeof(fields));
}

static bool Checksum(const std::string& data, Digest& result) {
    return BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
        reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())), static_cast<ULONG>(data.size()),
        result.data(), static_cast<ULONG>(result.size())) >= 0;
}

std::string ReadRecord(const Path& path, size_t maxBytes) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return {};
    const auto n = static_cast<size_t>(in.tellg());
    if (n <= sizeof(Digest) || n > maxBytes + sizeof(Digest)) return {};
    std::string data(n - sizeof(Digest), '\0');
    Digest expected{}, actual{};
    in.seekg(0);
    if (!in.read(data.data(), data.size()) ||
        !in.read(reinterpret_cast<char*>(expected.data()), expected.size()) ||
        !Checksum(data, actual) || actual != expected) return {};
    return data;
}

void Publish(const Path& file, const std::string& data) {
    Digest sum{};
    if (!Checksum(data, sum)) return;
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    if (ec) return;
    static std::atomic<unsigned> serial{};
    const Path temp(file.wstring() + L"." + std::to_wstring(GetCurrentProcessId()) + L"." +
                    std::to_wstring(++serial) + L".tmp");
    HANDLE out = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) return;
    DWORD n{};
    const bool ok = WriteFile(out, data.data(), static_cast<DWORD>(data.size()), &n, nullptr) && n == data.size() &&
        WriteFile(out, sum.data(), static_cast<DWORD>(sum.size()), &n, nullptr) && n == sum.size();
    const bool closed = CloseHandle(out) != 0;
    if (!ok || !closed || !MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileW(temp.c_str());
}

} // namespace records
namespace {
using records::Stamp;
using records::ReadRecord;
using records::Publish;

std::string Triple(const std::array<Path, 3>& files) {
    std::string stamp;
    for (const auto& p : files) {
        const auto part = Stamp(p);
        if (part.empty()) return {};
        stamp += part;
    }
    return stamp;
}

std::string PreparedStamp(const Path& toc, const Path& original) {
    if (toc == original) return "native";
    return Triple({Path(toc).replace_extension(L".pak"), Path(toc).replace_extension(L".ucas"), toc});
}

constexpr size_t MaxRecord = 16 * 1024 * 1024;
constexpr unsigned MaxPackages = 4096;
void Put(std::string& dest, size_t n) {
    const auto v = static_cast<std::uint32_t>(n);
    dest.append(reinterpret_cast<const char*>(&v), sizeof(v));
}
bool Serialize(std::string& data, const std::vector<Bytes>& packages) {
    if (packages.size() > MaxPackages) return false;
    Put(data, packages.size());
    for (const auto& p : packages) {
        if (p.empty() || p.size() > MaxRecord || data.size() + p.size() + 4 > MaxRecord) return false;
        Put(data, p.size());
        data.append(reinterpret_cast<const char*>(p.data()), p.size());
    }
    return data.size() <= MaxRecord;
}

bool Deserialize(std::string_view& data, std::vector<Bytes>& packages) {
    auto get = [&](std::uint32_t& v) {
        if (data.size() < sizeof(v)) return false;
        std::memcpy(&v, data.data(), sizeof(v));
        data.remove_prefix(sizeof(v));
        return true;
    };
    std::uint32_t count{}, length{};
    if (!get(count) || count > MaxPackages) return false;
    for (unsigned i = 0; i < count; ++i) {
        if (!get(length) || !length || length > data.size()) return false;
        packages.emplace_back(data.begin(), data.begin() + length);
        data.remove_prefix(length);
    }
    return true;
}
} // namespace

std::string PortraitRoot(std::string_view path) {
    if (path.empty() || path.front() != '/') return {};
    const auto end = path.find('/', 1);
    if (end == path.npos || end > 256 || end + 1 == path.size()) return {};
    const auto name = path.substr(1, end - 1);
    if (name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != name.npos)
        return {};
    for (const std::string_view prefix : {"RetroFITSCapture_", "RetroFITSPortraits_", "RetroFITSGenerated_"}) {
        if (name.size() > prefix.size() && name.substr(0, prefix.size()) == prefix) return std::string(name);
    }
    return {};
}

void Begin() { stats.start = Clock::now(); }
void Count(Event event) {
    if (stats.finished) return;
    std::lock_guard lock(stats.mutex);
    ++stats.counts[static_cast<size_t>(event)];
}
Timer::~Timer() {
    if (stats.finished) return;
    const auto duration = Clock::now() - start;
    std::lock_guard lock(stats.mutex);
    stats.totals[static_cast<size_t>(phase)] += duration;
}
PackTime::~PackTime() {
    if (label.empty() || stats.finished) return;
    const auto duration = Clock::now() - start;
    std::lock_guard lock(stats.mutex);
    auto& top = stats.slowest;
    if (duration <= top.back().first) return;
    try {
        top.back() = {duration, label};
        std::sort(top.begin(), top.end(), std::greater<>());
    } catch (...) {} // Diagnostics must not interfere with loading.
}
void Finish(Logger log) {
    if (stats.finished.exchange(true)) return;
    std::lock_guard lock(stats.mutex);
    const auto ms = [](Phase p) { return Millis(stats.totals[static_cast<size_t>(p)]); };
    const auto count = [](Event e) { return stats.counts[static_cast<size_t>(e)]; };
    std::ostringstream out;
    out << "Startup profile elapsed_ms=" << Millis(Clock::now() - stats.start)
        << " inspect_ms=" << ms(Phase::Inspect) << " convert_ms=" << ms(Phase::Convert)
        << " validate_ms=" << ms(Phase::Validate) << " hash_ms=" << ms(Phase::Hash)
        << " mount_ms=" << ms(Phase::Mount) << " portraits_ms=" << ms(Phase::Portraits)
        << " discovery_hits=" << count(Event::Hit) << " discovery_misses=" << count(Event::Miss)
        << " hash_hits=" << count(Event::HashHit) << " hash_misses=" << count(Event::HashMiss)
        << " rebuilt=" << count(Event::Rebuild) << " portrait_packs=" << count(Event::Portrait) << "\r\n";
    for (const auto& [duration, label] : stats.slowest)
        if (!label.empty()) out << "Startup slow pack ms=" << Millis(duration) << " " << label << "\r\n";
    log(out.str().c_str());
}

Digest FreshHash::Verify(const Path& file) const {
    if (!stamp.empty() && stamp == Stamp(file)) return digest;
    return mod_containers::Sha256(file);
}

Digest DataHash(const Path& root, const Path& path, FreshHash* fresh) {
    if (fresh) fresh->stamp.clear();
    Timer timer(Phase::Hash);
    const auto stamp = Stamp(path);
    const auto file = root / L".discovery" / (std::to_wstring(fs::hash_value(path)) + L".sha256");
    if (!stamp.empty()) {
        const auto data = ReadRecord(file, 256);
        if (data.size() == stamp.size() + sizeof(Digest) && !data.compare(0, stamp.size(), stamp)) {
            Digest hash{};
            std::memcpy(hash.data(), data.data() + stamp.size(), hash.size());
            Count(Event::HashHit);
            return hash;
        }
    }
    Count(Event::HashMiss);
    auto hash = mod_containers::Sha256(path);
    if (!stamp.empty() && stamp == Stamp(path)) {
        if (fresh) {
            fresh->stamp = stamp;
            fresh->digest = hash;
        }
        Publish(file, stamp + std::string(reinterpret_cast<const char*>(hash.data()), hash.size()));
    }
    return hash;
}

Discovery::Discovery(const Path& slot, const Path& pak, const Path& data, const Path& toc)
    : file(slot.parent_path() / L".discovery" / (slot.filename().wstring() + L".rfi")),
      source{pak, data, toc}, sourceStamp(Triple(source)) {}

// The slot already includes the game target, source names, sizes, write times,
// and rig recipe. Retain cooked registrations only. Player effects, portraits,
// unlocks, and profile edits are resolved afresh for every run.
Lookup Discovery::Read(const Path& prepared, mod_containers::Report& report) const {
    if (sourceStamp.empty()) return Lookup::Miss;
    const auto data = ReadRecord(file, MaxRecord);
    std::string_view rest(data);
    const auto consume = [&](std::string_view value) {
        if (value.empty() || rest.substr(0, value.size()) != value) return false;
        rest.remove_prefix(value.size());
        return true;
    };
    // Older records lack mod metadata. Still check their source identity
    // before reusing the converted archive for a fresh inspection.
    const bool legacy = consume("RFI2/");
    if ((!legacy && !consume("RFI3/")) || !consume(file.filename().u8string())) return Lookup::Miss;
    if (!consume(sourceStamp)) return Lookup::SourceChanged;
    if (legacy || !consume(PreparedStamp(prepared, source[2]))) return Lookup::Miss;
    mod_containers::Report parsed;
    if (!Deserialize(rest, parsed.characterRegistrations) ||
        !Deserialize(rest, parsed.wardrobePackages) || !rest.empty()) return Lookup::Miss;
    report = std::move(parsed);
    return Lookup::Hit;
}

void Discovery::Save(const Path& prepared, const mod_containers::Report& report) const {
    if (sourceStamp.empty() || Triple(source) != sourceStamp) return;
    const auto stamp = PreparedStamp(prepared, source[2]);
    if (stamp.empty()) return;
    auto data = "RFI3/" + file.filename().u8string() + sourceStamp + stamp;
    if (Serialize(data, report.characterRegistrations) && Serialize(data, report.wardrobePackages))
        Publish(file, data);
}

} // namespace startup
