#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "OutfitCache.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace outfit_cache {
namespace fs = std::filesystem;

Trace::Trace(Logger logger, const std::wstring& plugin, const Path& toc)
    : log(logger), source("Pack plugin=" + (plugin.empty() ? std::string("(replacement)") : Path(plugin).u8string())
                         + " file=" + toc.filename().u8string()) {}

void Trace::Record(const std::string& event) const {
    log((source + " cache=" + cache + " conversion=" + conversion + " " + event + "\r\n").c_str());
}

static std::wstring Fold(std::wstring name) {
    CharLowerBuffW(name.data(), static_cast<DWORD>(name.size()));
    return name;
}

void Duplicates::Observe(const std::wstring& identity, const Path& path, Logger log) {
    const auto key = Fold(identity);
    const auto normalized = path.lexically_normal();
    const std::lock_guard lock(mutex);
    auto [it, inserted] = first.emplace(key, normalized);
    if (inserted || _wcsicmp(it->second.c_str(), normalized.c_str()) == 0) return;
    auto& paths = warned[key];
    const auto folded = Fold(normalized.wstring());
    if (std::find(paths.begin(), paths.end(), folded) != paths.end()) return;
    paths.push_back(folded);
    log(("Warning: duplicate " + Path(identity).u8string() + " in " + it->second.u8string() +
         " and " + normalized.u8string() + " (load order unchanged)\r\n").c_str());
}

void Duplicates::Plugin(const Path& descriptor, Logger log) {
    Observe(L"plugin " + descriptor.stem().wstring(), descriptor, log);
}

void Duplicates::Container(const Path& toc, Logger log) {
    // Read the source, never its converted copy. Some packs have no descriptor.
    std::ifstream file(toc, std::ios::binary);
    char header[64]{};
    if (!file.read(header, sizeof(header)) || std::memcmp(header, "-==--==--==--==-", 16)) return;
    std::uint64_t id{};
    std::memcpy(&id, header + 56, sizeof(id));
    if (id && id != UINT64_MAX) Observe(L"IoStore container " + std::to_wstring(id), toc, log);
}

Entry::~Entry() {
    if (staging.empty()) return;
    std::error_code ignored;
    fs::remove_all(staging, ignored);
}

void Entry::Invalid(const std::string& reason) {
    repairing = true;
    trace.cache = "invalid";
    trace.conversion = "pending";
    trace.Record("rebuilding: " + reason);
}

bool Entry::Lookup() {
    std::error_code error;
    if (!fs::exists(toc.parent_path(), error) && !error) {
        trace.cache = "miss";
        return false;
    }
    trace.required = true;
    if (error) throw fs::filesystem_error("Cannot inspect cache entry", toc.parent_path(), error);
    try {
        mod_containers::ValidateCache(toc);
        trace.cache = "hit";
        trace.conversion = "cached";
        return true;
    } catch (const std::exception& failure) {
        Invalid(failure.what());
        return false;
    }
}

Path Entry::Stage() {
    if (!staging.empty()) return staging;
    static std::atomic<unsigned> sequence{};
    const auto slot = toc.parent_path();
    fs::create_directories(slot.parent_path());
    auto unique = Path(slot.wstring() + L"-" + std::to_wstring(GetCurrentProcessId()) +
                       L"-" + std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(sequence++));
    if (!fs::create_directory(unique)) throw std::runtime_error("Cache staging directory already exists");
    staging = std::move(unique);
    return staging;
}

void Entry::Publish(const Path& output) {
    mod_containers::ValidateCache(output / toc.filename());
    const auto slot = toc.parent_path();
    // Never remove an existing entry before its replacement has passed validation.
    // Keep the old slot outside the temporary tree. Never recursively delete
    // an existing directory, even when its name matches the generated key.
    const Path previous(staging.wstring() + L"-previous");
    if (repairing) {
        const auto attrs = GetFileAttributesW(slot.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY) ||
            (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) {
            throw std::runtime_error("Cache entry is not a replaceable directory");
        }
        fs::rename(slot, previous);
    }
    try {
        fs::rename(output, slot);
    } catch (...) {
        if (repairing) {
            std::error_code rollback;
            fs::rename(previous, slot, rollback);
            if (rollback) {
                // Preserve the old entry when another process has taken the slot.
                trace.Record("old cache retained at " + previous.u8string());
            }
        }
        throw;
    }
    trace.cache = repairing ? "rebuilt" : "created";
    if (repairing) {
        std::error_code ignored;
        for (const auto* extension : {L".pak", L".utoc", L".ucas"}) {
            fs::remove(previous / toc.filename().replace_extension(extension), ignored);
        }
        for (const auto* extra : {L"appearances.tsv", L"retroFITS.json"}) {
            if (fs::is_regular_file(slot / extra, ignored)) fs::remove(previous / extra, ignored);
        }
        if (!fs::remove(previous, ignored)) trace.Record("remaining files preserved at " + previous.u8string());
    }
}

custom_model_import::ImportedContainer PrepareInstalledPack(
    const Path& cacheRoot, const Path& toc, const std::wstring& plugin, Trace& trace,
    mesh_compatibility::Target target) {
    trace.cache = "checking";
    trace.conversion = "pending";
    trace.Record("preparing");
    // Include all three source files so a replaced data file gets its own
    // cache even when the mod retains the same filename.
    auto pak = toc;
    pak.replace_extension(L".pak");
    auto wrappedPak = toc;
    wrappedPak.replace_extension(L".rfpak");
    const bool privateContainer = toc.extension() == L".rfutoc";
    const bool wrapped = privateContainer || (!fs::exists(pak) && fs::is_regular_file(wrappedPak));
    if (wrapped) {
        trace.required = true;
        pak = wrappedPak;
    }
    auto data = toc;
    data.replace_extension(privateContainer ? L".rfucas" : L".ucas");
    auto tocName = toc.filename();
    tocName.replace_extension(L".utoc");
    std::wstring key = plugin + L"-" + toc.stem().wstring() + (wrapped ? L"-wrapped-1" : L"-1");
    const bool legacy = target == mesh_compatibility::Target::Rebirth104;
    if (legacy) {
        key += L"-1.004";
    }
    std::string rigRecipe;
    if (!plugin.empty()) {
        const auto path = cacheRoot.parent_path() / L".rigrules" / (plugin + L".rfrig");
        std::error_code recipeError;
        const auto size = fs::file_size(path, recipeError);
        if (!recipeError && size && size <= 1024 * 1024) {
            std::ifstream input(path, std::ios::binary);
            rigRecipe.resize(static_cast<std::size_t>(size));
            if (!input.read(rigRecipe.data(), rigRecipe.size())) {
                throw std::runtime_error("Could not read the weapon rig recipe");
            }
            key += L"-rig-" + std::to_wstring(std::hash<std::string>{}(rigRecipe));
        }
    }
    for (const auto& sidecar : {pak, data, toc}) {
        key += L"." + std::to_wstring(fs::file_size(sidecar)) + L"." +
               std::to_wstring(fs::last_write_time(sidecar).time_since_epoch().count());
    }
    const auto cache = cacheRoot / std::to_wstring(std::hash<std::wstring>{}(key));
    Entry entry(cache / tocName, trace);
    const auto prepare = [&](const Path& source, const mod_containers::ConversionOutput& begin) {
        auto imported = custom_model_import::Prepare(source, begin, target,
            begin ? std::string_view(rigRecipe) : std::string_view{});
        if (!plugin.empty()) {
            dresscode_catalog::GroupPluginVariants(imported.outfits, Path(plugin).u8string());
        }
        return imported;
    };

    if (entry.Lookup()) {
        try {
            trace.Record("reading cached pack");
            return prepare(entry.toc, {});
        } catch (const std::exception& failure) {
            entry.Invalid(failure.what());
        }
    }
    trace.Record("reading source pack");
    auto input = toc;
    if (wrapped) {
        const auto folder = entry.Stage() / L"input";
        fs::create_directory(folder);
        input = folder / tocName;
        fs::copy_file(toc, input);
        fs::copy_file(data, Path(input).replace_extension(L".ucas"));
        fs::copy_file(pak, Path(input).replace_extension(L".pak"));
    }

    auto imported = prepare(input, [&] {
        // Decide before attempting any writes, including staging. A failed
        // conversion must never make the native hook mount the original.
        trace.required = true;
        trace.conversion = "required";
        trace.Record("building compatible copy");
        return entry.Stage() / L"output";
    });
    trace.conversion = imported.convertedMeshes ? "converted" : (wrapped ? "unwrapped" : "native");
    if (imported.convertedMeshes || wrapped) {
        trace.required = true;
        entry.Publish(imported.tocPath.parent_path());
        imported.tocPath = entry.toc;
    }
    return imported;
}

} // namespace outfit_cache
