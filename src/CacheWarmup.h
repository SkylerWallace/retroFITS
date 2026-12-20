#pragma once
#include "FitsCache.h"
#include "Startup.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <future>
#include <thread>
#include <unordered_set>

namespace outfit_cache::warmup {
namespace fs = std::filesystem;
using Permit = int(*)(const wchar_t*);

struct Pack {
    fs::path pak;
    std::wstring plugin;
    std::uintmax_t bytes;
};

// The host makes all profile and integrity decisions on the caller's thread.
// Only ordinary, deployed IoStore triples are candidates for speculative work.
inline std::vector<Pack> Candidates(const fs::path& end, bool loose, Permit permit) {
    std::vector<Pack> packs;
    std::unordered_set<std::uint64_t> containers;
    auto scan = [&](const fs::path& root, const std::wstring& plugin) {
        if (!fits_cache::Plain(root, true)) return;
        for (fs::recursive_directory_iterator it(root), last; it != last; ++it) {
            const auto& pak = it->path();
            if (it->is_directory()) {
                if (!fits_cache::Plain(pak, true) || pak.filename().native().front() == L'.')
                    it.disable_recursion_pending();
                continue;
            }
            if (_wcsicmp(pak.extension().c_str(), L".pak") || !fits_cache::Plain(pak, false)) continue;
            const auto toc = fs::path(pak).replace_extension(L".utoc");
            const auto data = fs::path(pak).replace_extension(L".ucas");
            if (!fits_cache::Plain(toc, false) || !fits_cache::Plain(data, false)) continue;
            char header[64]{};
            if (!std::ifstream(toc, std::ios::binary).read(header, sizeof(header)) ||
                std::memcmp(header, "-==--==--==--==-", 16)) continue;
            std::uint64_t id{};
            std::memcpy(&id, header + 56, sizeof(id));
            if (!id || id == UINT64_MAX || (permit && !permit(pak.c_str())) ||
                !containers.insert(id).second) continue;
            packs.push_back({pak, plugin, fs::file_size(data)});
        }
    };
    const auto mods = end / L"Mods";
    if (loose && fits_cache::Plain(end / L"Content", true) && fits_cache::Plain(end / L"Content/Paks", true))
        scan(end / L"Content/Paks/~mods", {});
    if (!fits_cache::Plain(mods, true)) return packs;
    for (const auto& folder : fs::directory_iterator(mods)) {
        const auto& dir = folder.path();
        if (!fits_cache::Plain(dir, true) || dir.filename().native().front() == L'.' ||
            !fits_cache::Plain(dir / L"Content", true) || fs::exists(dir / L"stockfit.rfmap")) continue;
        std::wstring plugin;
        for (const auto& file : fs::directory_iterator(dir)) {
            const auto& path = file.path();
            if (_wcsicmp(path.extension().c_str(), L".uplugin") || !fits_cache::Plain(path, false)) continue;
            if (!plugin.empty()) { plugin.clear(); break; }
            plugin = path.stem().wstring();
        }
        if (!plugin.empty()) scan(dir / L"Content/Paks", plugin);
    }
    std::sort(packs.begin(), packs.end(), [](const Pack& a, const Pack& b) {
        return a.bytes != b.bytes ? a.bytes > b.bytes : a.pak < b.pak;
    });
    return packs;
}

// This hint only avoids a second parallel pass. Ordinary mount requests
// always validate their own inputs, including recipes and cache contents.
inline std::string Inventory(const std::vector<Pack>& packs) {
    std::string data;
    for (const auto& pack : packs) {
        for (const auto* suffix : {L".pak", L".utoc", L".ucas"}) {
            auto stamp = startup::records::Stamp(fs::path(pack.pak).replace_extension(suffix));
            if (stamp.empty()) return {};
            data += stamp;
        }
    }
    return data;
}

// A game restricted to a subset of CPUs can still see the whole machine
// through hardware_concurrency(). Count only processors in its affinity mask.
inline unsigned Processors(std::uintptr_t mask) {
    unsigned count = 0;
    for (; mask; mask &= mask - 1) ++count;
    return count;
}

inline unsigned Width(unsigned processors, std::uint64_t available, size_t count = SIZE_MAX) {
    constexpr std::uint64_t gib = 1024ull * 1024 * 1024;
    // The caller participates, so this is a limit on total concurrent jobs.
    return static_cast<unsigned>(std::min<std::uint64_t>({8, processors, available / gib, count}));
}

// Each worker owns one conversion at a time. Join before the first mount
// so the normal path remains the only owner of acceptance and load order.
template<class Prepare>
unsigned Run(const std::vector<Pack>& packs, unsigned width, Prepare prepare) {
    std::atomic<size_t> next{};
    std::atomic<unsigned> failed{};
    auto worker = [&] {
        for (;;) {
            const auto i = next.fetch_add(1);
            if (i >= packs.size()) return;
            try { prepare(packs[i]); }
            catch (...) { ++failed; } // Ordinary preparation will retry and report errors.
        }
    };
    std::vector<std::future<void>> workers;
    for (unsigned i = 1; i < width; ++i) {
        try { workers.emplace_back(std::async(std::launch::async, worker)); }
        catch (const std::system_error&) { break; }
    }
    worker();
    for (auto& job : workers) job.get();
    return failed.load();
}
} // namespace outfit_cache::warmup
