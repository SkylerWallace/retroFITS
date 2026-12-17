#pragma once
#include "FitsCache.h"
#include <atomic>
#include <vector>
#include <stdexcept>

namespace fits_cache {
inline fs::path Archives(const fs::path& base) { return base / L"Mods" / L".retrocache"; }
inline fs::path Pictures(const fs::path& base) { return base / L".retrocache"; }

inline fs::path BrowseFolder(const fs::path& base, int choice) {
    if (choice != 1 && choice != 2) throw std::runtime_error("Invalid cache folder");
    const auto path = choice == 1 ? Archives(base) : Pictures(base);
    if (!Plain(base, true)) throw std::runtime_error("Cache unavailable");
    if (choice == 1) {
        fs::create_directory(path.parent_path());
        if (!Plain(path.parent_path(), true)) throw std::runtime_error("Invalid Mods folder");
    }
    fs::create_directory(path);
    if (!Plain(path, true)) throw std::runtime_error("Invalid cache folder");
    return path;
}

// One atomic record per installation. The old base remains authoritative
// until both trees have been verified at the destination.
struct Location {
    fs::path game, active, pending;
    int action{}; // 1/2 choose and move/leave, 3/4 default and move/leave
    fs::path File() const { return game / "Binaries/Win64/retroFITS.cache"; }

    void Save() const {
        const auto file = File();
        const auto temp = file.wstring() + L"." + std::to_wstring(GetCurrentProcessId());
        const auto data = active.u8string() + "\n" + pending.u8string() + "\n" + std::to_string(action);
        HANDLE out = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (out == INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot stage cache location");
        DWORD written{};
        const bool ok = WriteFile(out, data.data(), DWORD(data.size()), &written, nullptr) && written == data.size();
        CloseHandle(out);
        if (!ok || !MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(temp.c_str());
            throw std::runtime_error("Cannot save cache location");
        }
    }

    void Validate(const fs::path& base, bool create) const {
        if (base == game) return;
        if (!base.is_absolute() || base.lexically_normal() != base || base.filename() != L"retroFITS-Cache" ||
            base.native().size() > 140 || GetDriveTypeW(base.root_path().c_str()) != DRIVE_FIXED)
            throw std::runtime_error("Invalid cache directory");
        for (auto part = base.parent_path(); part != part.root_path(); part = part.parent_path()) {
            if (!Plain(part, true) || !_wcsicmp(part.filename().c_str(), L".retrocache") ||
                !_wcsicmp(part.filename().c_str(), L"retroFITS-Cache"))
                throw std::runtime_error("Unsafe or nested cache path");
        }
        const auto owner = base / ".installation";
        if (create && fs::create_directory(base)) {
            std::ofstream file(owner, std::ios::binary);
            file << game.u8string();
            file.close();
            if (!file) throw std::runtime_error("Cannot mark cache directory");
        }
        if (!Plain(base, true) || !Plain(owner, false) || fs::file_size(owner) > 2048)
            throw std::runtime_error("Unrecognized cache directory");
        std::string installation;
        std::ifstream file(owner, std::ios::binary);
        std::getline(file, installation);
        if (installation != game.u8string()) throw std::runtime_error("Cache belongs to a different installation");
    }

    void Stage(int choice, const fs::path& folder = {}) {
        if (choice < 0 || choice > 4) throw std::runtime_error("Invalid cache action");
        Location next{game, active, {}, choice};
        if (choice) {
            next.pending = choice <= 2 ? folder / L"retroFITS-Cache" : game;
            next.Validate(next.pending, true);
            if (!_wcsicmp(active.c_str(), next.pending.c_str())) {
                next.pending.clear();
                next.action = 0;
            }
        }
        next.Save();
        *this = std::move(next);
    }

    static bool Same(const fs::path& a, const fs::path& b) {
        if (!Plain(b, false) || fs::file_size(a) != fs::file_size(b)) return false;
        std::ifstream left(a, std::ios::binary), right(b, std::ios::binary);
        char x[16384], y[16384];
        while (left && right) {
            left.read(x, sizeof x);
            right.read(y, sizeof y);
            if (left.gcount() != right.gcount() || memcmp(x, y, size_t(left.gcount()))) return false;
        }
        return left.eof() && right.eof() && !left.bad() && !right.bad();
    }

    void Start() {
        if (!fs::exists(File())) return;
        if (!Plain(File(), false) || fs::file_size(File()) > 4096) throw std::runtime_error("Invalid cache configuration");
        std::ifstream input(File(), std::ios::binary);
        std::string current, future;
        int choice{};
        if (!std::getline(input, current) || !std::getline(input, future) || !(input >> choice) ||
            choice < 0 || choice > 4) throw std::runtime_error("Invalid cache configuration");
        input.close();
        auto base = fs::u8path(current);
        Validate(base, false);
        active = base;
        pending = fs::u8path(future);
        action = choice;
        if (!action) return;
        Validate(pending, false);
        if (!_wcsicmp(active.c_str(), pending.c_str()) || fs::equivalent(active, pending))
            throw std::runtime_error("Duplicate cache paths");
        for (const auto& parent : {active, pending}) {
            for (const auto& dir : {parent / "Mods", Archives(parent), Pictures(parent)})
                if (fs::exists(dir) && !Plain(dir, true)) throw std::runtime_error("Unsafe cache root");
        }
        ClearBeforeMount(Pictures(active));
        std::vector<fs::path> originals, directories;
        if (action % 2) for (const auto& source : {Pictures(active), Archives(active)}) {
            if (!fs::exists(source)) continue;
            for (const auto& entry : fs::recursive_directory_iterator(source)) {
                const auto& from = entry.path();
                const auto to = pending / from.lexically_relative(active);
                if (Plain(from, true)) {
                    directories.push_back(from);
                    if (fs::exists(to) && !Plain(to, true)) throw std::runtime_error("Unsafe cache destination");
                    continue;
                }
                if (!Plain(from, false) || fs::hard_link_count(from) != 1)
                    throw std::runtime_error("Unsafe cache file");
                fs::create_directories(to.parent_path());
                if (!fs::exists(to)) fs::copy_file(from, to);
                if (!Same(from, to)) throw std::runtime_error("Cache transfer conflict");
                originals.push_back(from);
            }
        }
        Location next{game, pending, {}, 0};
        next.Save();
        *this = std::move(next);
        for (const auto& file : originals) fs::remove(file);
        // The portrait publisher expects an absent slot when rebuilding.
        for (auto dir = directories.rbegin(); dir != directories.rend(); ++dir)
            if (Plain(*dir, true) && fs::is_empty(*dir)) fs::remove(*dir);
    }
};

// Only an explicit game directory can establish a relocated cache.
// Independent cache roots used by maintenance can belong to other installs.
inline std::atomic<const Location*> installation{};
inline Location& Current(const fs::path& end) {
    static Location location = [&] {
        Location initial{end, end, {}, 0};
        try { initial.Start(); }
        catch (...) { OutputDebugStringW(L"retroFITS: cache relocation failed. Check destination and permissions.\n"); }
        return initial;
    }();
    installation.store(&location);
    return location;
}

inline fs::path ArchiveRoot(const fs::path& mods) {
    return Archives(Current(mods.parent_path()).active);
}
inline fs::path PortraitRoot(const fs::path& end) {
    return Pictures(Current(end).active);
}
inline fs::path SourceEnd(const fs::path& root) {
    const auto base = root.parent_path().parent_path();
    const auto* active = installation.load();
    return active && base == active->active ? active->game : base;
}
}
