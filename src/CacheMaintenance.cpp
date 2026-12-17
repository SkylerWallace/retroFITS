#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "CacheMaintenance.h"
#include "CacheLocation.h"
#include "Startup.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <set>

namespace outfit_cache {
namespace {
namespace fs = std::filesystem;
using namespace startup::records;

struct Use {
    Path source, prepared;
    Target target;
    bool published;
    Path companion;
};
struct Totals {
    unsigned migrated = 0, removed = 0;
    std::uintmax_t bytes = 0, copied = 0;
};
std::mutex mutex;
std::vector<Use> uses;
std::map<Path, Totals> migrations;

bool Directory(const Path& path) {
    const auto attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) &&
           !(attr & FILE_ATTRIBUTE_REPARSE_POINT);
}

bool CacheRoot(const Path& root) {
    return root.filename() == L".retrocache" && root.parent_path().filename() == L"Mods" &&
           Directory(fits_cache::SourceEnd(root)) && Directory(root.parent_path()) && Directory(root);
}

struct Handle {
    HANDLE value = INVALID_HANDLE_VALUE;
    Handle() = default;
    Handle(const Handle&) = delete;
    ~Handle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};

// The path must be one exact archive. Never adopt a folder by prefix, recurse
// into a subdirectory, or delete files named by the contents of a record.
struct Archive {
    Path slot;
    std::vector<Path> files;
    std::string stamp;
    std::uintmax_t bytes = 0;

    bool Inspect(const Path& directory, const Path& expected, const Path& companion) {
        slot = directory;
        if (!Directory(slot)) return false;
        Path toc;
        for (const auto& item : fs::directory_iterator(slot)) {
            if (files.size() == 4) return false;
            const auto& file = item.path();
            const auto attr = GetFileAttributesW(file.c_str());
            if (attr == INVALID_FILE_ATTRIBUTES ||
                (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_READONLY)) ||
                fs::hard_link_count(file) != 1) return false;
            if (file.extension() == L".utoc") toc = file;
            files.push_back(file);
        }
        if (toc.empty() || (!expected.empty() && toc != expected)) return false;
        std::vector<Path> wanted{toc, Path(toc).replace_extension(L".pak"), Path(toc).replace_extension(L".ucas")};
        if (!companion.empty()) wanted.push_back(slot / companion);
        std::sort(files.begin(), files.end());
        std::sort(wanted.begin(), wanted.end());
        if (files != wanted) return false;
        for (const auto& file : files) {
            auto id = Stamp(file);
            if (id.empty()) return false;
            stamp += file.filename().u8string() + '\0' + id;
            bytes += fs::file_size(file);
        }
        return true;
    }

    // Open the entire set before marking anything for deletion. The directory
    // and files cannot be renamed under us, and an in-use pack is left alone.
    bool Retire(Totals& totals) const {
        {
            Handle dir;
            dir.value = CreateFileW(slot.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
            if (dir.value == INVALID_HANDLE_VALUE || !Directory(slot)) return false;
            Handle handles[4];
            std::string current;
            for (size_t i = 0; i < files.size(); ++i) {
                auto& handle = handles[i].value;
                handle = CreateFileW(files[i].c_str(), DELETE | FILE_READ_ATTRIBUTES, FILE_SHARE_READ,
                                     nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
                BY_HANDLE_FILE_INFORMATION info{};
                if (handle == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(handle, &info) ||
                    info.nNumberOfLinks != 1) return false;
                current += files[i].filename().u8string() + '\0' + Stamp(files[i]);
            }
            if (current != stamp) return false;
            FILE_DISPOSITION_INFO disposition{TRUE};
            for (size_t i = 0; i < files.size(); ++i) {
                if (!SetFileInformationByHandle(handles[i].value, FileDispositionInfo, &disposition, sizeof(disposition))) {
                    disposition.DeleteFile = FALSE;
                    while (i) SetFileInformationByHandle(handles[--i].value, FileDispositionInfo, &disposition, sizeof(disposition));
                    return false;
                }
            }
        }
        RemoveDirectoryW(slot.c_str()); // Only succeeds if still empty.
        totals.bytes += bytes;
        ++totals.removed;
        return true;
    }
};

bool Pinned(const StockRecipe& stock, const startup::FreshHash& fresh) {
    char header[72];
    if (stock.diskRecipe.empty()) {
        if (stock.bundledRecipe.size() < sizeof(header)) return false;
        std::memcpy(header, stock.bundledRecipe.data(), sizeof(header));
    } else if (!std::ifstream(stock.diskRecipe, std::ios::binary).read(header, sizeof(header))) return false;
    if (std::memcmp(header, "RFSTOCK1", 8)) return false;
    const auto toc = mod_containers::Sha256(stock.source);
    if (std::memcmp(header + 8, toc.data(), toc.size())) return false;
    const auto data = fresh.Verify(Path(stock.source).replace_extension(
        stock.source.extension() == L".rfutoc" ? L".rfucas" : L".ucas"));
    return !std::memcmp(header + 40, data.data(), data.size());
}

bool MatchesProfile(const Path& file, std::string_view expected) {
    if (expected.empty() || fs::file_size(file) != expected.size()) return false;
    std::string content(expected.size(), '\0');
    return std::ifstream(file, std::ios::binary).read(content.data(), content.size()) && content == expected;
}

constexpr auto kProfile = L"retroFITS.json";
constexpr auto kTable = L"appearances.tsv";
constexpr auto k105 = Target::Rebirth105;

bool SourcePath(const Path& relative) {
    if (relative.empty() || relative.has_root_path() || relative.lexically_normal() != relative ||
        relative.native().find_first_of(L":\r\n\t") != std::wstring::npos ||
        relative.native().find(L'\0') != std::wstring::npos) return false;
    const auto name = relative.generic_wstring();
    return ((name.find(L"Mods/") == 0 && name.find(L"Mods/.") != 0) ||
            name.find(L"Content/Paks/~mods/") == 0) &&
           (relative.extension() == L".utoc" || relative.extension() == L".rfutoc");
}

// Each checksummed record is bound to its own name, target, and NTFS file
// identities. Source paths are only used to check existence, never to delete.
struct Owner {
    Path source, companion;
    std::string stamp;
    bool absent = false;

    bool Read(const Path& record) {
        const auto data = ReadRecord(record, 16384);
        const auto prefix = "RFC1\n" + record.filename().u8string() + "\n";
        if (data.compare(0, prefix.size(), prefix)) return false;
        const auto a = data.find('\n', prefix.size());
        if (a == data.npos) return false;
        const auto b = data.find('\n', a + 1);
        if (b == data.npos || b + 2 >= data.size() || (data.back() != '0' && data.back() != '1')) return false;
        source = fs::u8path(data.substr(prefix.size(), a - prefix.size()));
        companion = fs::u8path(data.substr(a + 1, b - a - 1));
        stamp = data.substr(b + 1, data.size() - b - 2);
        absent = data.back() == '1';
        return SourcePath(source) && (companion.empty() || companion == kProfile || companion == kTable);
    }

    void Save(const Path& record) const {
        const auto data = "RFC1\n" + record.filename().u8string() + "\n" + source.generic_u8string() +
                          "\n" + companion.u8string() + "\n" + stamp;
        Publish(record, data + (absent ? '1' : '0'));
    }

    void Missing(const Path& record, bool missing) {
        if (absent == missing) return;
        absent = missing;
        Save(record);
    }
};

void Sweep(const Path& root, Target target, const std::vector<Use>& current, Totals& totals) {
    if (!CacheRoot(root)) return;
    const auto index = root / L".discovery";
    std::error_code ec;
    fs::create_directory(index, ec);
    if (ec || !Directory(index)) return;
    const auto end = fits_cache::SourceEnd(root);
    const auto extension = target == k105 ? L".rf105" : L".rf104";
    std::set<Path> live, sources;
    for (const auto& item : current) {
        if (item.target != target) continue;
        const auto source = item.source.lexically_relative(end);
        if (!SourcePath(source)) continue;
        sources.insert(source);
        const auto slot = item.prepared.parent_path();
        if (slot.parent_path() != root || item.prepared == item.source) continue;
        live.insert(slot);
        const auto record = index / (slot.filename().wstring() + extension);
        if (fs::exists(record)) {
            Owner owner;
            if (Stamp(record).empty() || !owner.Read(record)) continue;
            if (!item.published) {
                owner.Missing(record, false);
                continue;
            }
        }
        // Never assume an existing, untracked JSON sidecar is disposable.
        if (!item.published && item.companion == kProfile) continue;
        Archive pack;
        if (!pack.Inspect(slot, item.prepared, item.companion)) continue;
        Owner{source, item.companion, pack.stamp}.Save(record);
    }
    for (const auto& item : fs::directory_iterator(index)) {
        const auto& record = item.path();
        if (record.extension() != extension || record.stem().empty() ||
            record.stem().wstring().front() == L'.') continue;
        const auto slot = root / record.stem();
        if (live.count(slot) || !Directory(slot) || Stamp(record).empty()) continue;
        Owner owner;
        if (!owner.Read(record)) continue;
        // A skipped mount is not proof of removal. Require a replacement
        // for this source or two completed starts with a confirmed absence.
        if (!sources.count(owner.source)) {
            const auto attr = GetFileAttributesW((end / owner.source).c_str());
            const auto error = GetLastError();
            const bool gone = attr == INVALID_FILE_ATTRIBUTES &&
                              (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND);
            if (!gone || !owner.absent) {
                owner.Missing(record, gone);
                continue;
            }
        }
        Archive pack;
        if (pack.Inspect(slot, {}, owner.companion) && pack.stamp == owner.stamp &&
            pack.Retire(totals)) DeleteFileW(record.c_str());
    }
}
} // namespace

void Observe(const Path& source, const Path& prepared, Target target, bool published, const wchar_t* companion) noexcept {
    try {
        std::lock_guard lock(mutex);
        uses.push_back({source, prepared, target, published, companion});
    } catch (...) {} // Optional housekeeping must not affect a mount.
}

void Maintain(const Path& root, Target target, Logger log) noexcept {
    try {
        std::vector<Use> current;
        Totals totals;
        {
            std::lock_guard lock(mutex);
            current.swap(uses);
            totals = migrations[root];
            migrations.erase(root);
        }
        Sweep(root, target, current, totals);
        totals.bytes -= std::min(totals.copied, totals.bytes);
        log(("Cache maintenance migrated=" + std::to_string(totals.migrated) +
             " retired=" + std::to_string(totals.removed) +
             " reclaimed_bytes=" + std::to_string(totals.bytes) + "\r\n").c_str());
    } catch (...) {
        log("Cache maintenance incomplete, keeping remaining entries\r\n");
    }
}

bool Migrate(const StockRecipe& stock, const Path& finalToc, const Path& destination,
             const startup::FreshHash& fresh, Trace& trace) {
    const auto legacy = stock.legacyToc.parent_path();
    const auto root = legacy.parent_path();
    const auto final = finalToc.parent_path();
    const auto slot = destination.parent_path();
    const bool bundled = stock.diskRecipe.empty();
    const auto profile = legacy / kProfile;
    const auto copy = final / kProfile;
    Archive intermediate, ready;
    try {
        if (slot.parent_path() != root || final.parent_path() != root || !CacheRoot(root) ||
            finalToc.filename() != destination.filename() ||
            !intermediate.Inspect(legacy, stock.legacyToc, bundled ? kProfile : L"") ||
            (bundled && !MatchesProfile(profile, stock.bundledProfile)) ||
            (final != legacy && !ready.Inspect(final, finalToc, {})) || !Pinned(stock, fresh)) return false;
        // The old second pass is byte-equivalent to the combined result.
        // Move it intact in one same-volume rename. Never replace a winner.
        const bool copyProfile = bundled && final != legacy;
        if (copyProfile && !CopyFileW(profile.c_str(), copy.c_str(), TRUE)) return false;
        if (!MoveFileW(final.c_str(), slot.c_str())) {
            if (copyProfile) DeleteFileW(copy.c_str());
            return false;
        }
    } catch (...) { return false; }
    // The rename is the commit point. No subsequent error may redirect the
    // loader to the old path or trigger another conversion.
    try {
        std::lock_guard lock(mutex);
        auto& totals = migrations[root];
        ++totals.migrated;
        if (final != legacy) {
            // Keep old intermediates during early mounting. The normal sweep
            // can retire them only once the replacement reaches registration.
            // An interrupted startup can finish that work next time.
            if (bundled) totals.copied += stock.bundledProfile.size();
            const auto relative = stock.source.lexically_relative(fits_cache::SourceEnd(root));
            const auto index = root / L".discovery";
            const auto record = index / (legacy.filename().wstring() + L".rf105");
            if (Directory(index) && SourcePath(relative) && !fs::exists(record))
                Owner{relative, bundled ? kProfile : L"", intermediate.stamp}.Save(record);
        }
        trace.Record("legacy archive migrated");
    } catch (...) {}
    return true;
}

} // namespace outfit_cache
