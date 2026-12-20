#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "OutfitCache.h"
#include "CacheMaintenance.h"
#include "CacheLocation.h"
#include "Startup.h"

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
        startup::Timer validation(startup::Phase::Validate);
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

// A newly written file or directory can briefly be held without delete
// sharing. Bound the wait and never replace a competing entry.
static std::error_code RenameWithRetry(const Path& from, const Path& to) {
    for (unsigned attempt = 0;; ++attempt) {
        if (MoveFileW(from.c_str(), to.c_str())) return {};
        const auto code = GetLastError();
        if (attempt == 4 || (code != ERROR_SHARING_VIOLATION && code != ERROR_LOCK_VIOLATION &&
                             code != ERROR_ACCESS_DENIED)) {
            return {static_cast<int>(code), std::system_category()};
        }
        Sleep(5u << attempt); // 5 + 10 + 20 + 40 ms at most per rename
    }
}

void Entry::RenameStagedArchive(const Path& source) const {
    if (staging.empty()) throw std::logic_error("Archive has no staging directory");
    const auto output = staging / L"output";
    for (const auto* ext : {L".pak", L".utoc", L".ucas"}) {
        const auto from = output / source.filename().replace_extension(ext);
        const auto to = output / toc.filename().replace_extension(ext);
        if (from == to) continue;
        if (auto error = RenameWithRetry(from, to))
            throw fs::filesystem_error("Could not rename staged archive", from, to, error);
    }
}

void Entry::Publish(const Path& output) {
    {
        startup::Timer validation(startup::Phase::Validate);
        mod_containers::ValidateCache(output / toc.filename());
    }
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
        if (auto error = RenameWithRetry(slot, previous)) {
            throw fs::filesystem_error("Could not park previous cache", slot, previous, error);
        }
    }
    if (auto error = RenameWithRetry(output, slot)) {
        if (repairing && RenameWithRetry(previous, slot)) {
            trace.Record("old cache retained at " + previous.u8string());
        }
        throw fs::filesystem_error("Could not publish cache", output, slot, error);
    }
    trace.published = true;
    trace.cache = repairing ? "rebuilt" : "created";
    if (repairing) startup::Count(startup::Event::Rebuild);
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

static std::string ReadRig(const Path& cacheRoot, const std::wstring& plugin) {
    std::string rigRecipe;
    if (!plugin.empty()) {
        const auto path = fits_cache::SourceEnd(cacheRoot) / L"Mods" / L".rigrules" / (plugin + L".rfrig");
        std::error_code recipeError;
        const auto size = fs::file_size(path, recipeError);
        if (!recipeError && size && size <= 1024 * 1024) {
            std::ifstream input(path, std::ios::binary);
            rigRecipe.resize(static_cast<std::size_t>(size));
            if (!input.read(rigRecipe.data(), rigRecipe.size())) {
                throw std::runtime_error("Could not read the weapon rig recipe");
            }
        }
    }
    return rigRecipe;
}

static custom_model_import::ImportedContainer PrepareInstalled(
    const Path& cacheRoot, const Path& toc, const std::wstring& plugin, Trace& trace,
    Target target, mod_containers::Report& report) {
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
    const auto rigRecipe = ReadRig(cacheRoot, plugin);
    if (!rigRecipe.empty()) key += L"-rig-" + std::to_wstring(std::hash<std::string>{}(rigRecipe));
    for (const auto& sidecar : {pak, data, toc}) {
        key += L"." + std::to_wstring(fs::file_size(sidecar)) + L"." +
               std::to_wstring(fs::last_write_time(sidecar).time_since_epoch().count());
    }
    const auto cache = cacheRoot / std::to_wstring(std::hash<std::wstring>{}(key));
    Entry entry(cache / tocName, trace);
    const startup::Discovery discovery(cache, pak, data, toc);
    const auto catalog = [&](const Path& source, const mod_containers::Report& report) {
        auto imported = custom_model_import::ReadCatalog(source, report);
        if (!plugin.empty()) {
            dresscode_catalog::GroupPluginVariants(imported.outfits, Path(plugin).u8string());
        }
        return imported;
    };

    bool cached = entry.Lookup();
    // A loose replacement may require its recipe even when its result
    // already has compatible meshes. Only a damaged slot forbids reuse.
    if (cached || (!wrapped && !entry.IsRepairing())) {
        const auto& path = cached ? entry.toc : toc;
        const auto status = discovery.Read(path, report);
        if (status == startup::Lookup::Hit) {
            try {
                auto imported = catalog(path, report);
                startup::Count(startup::Event::Hit);
                if (!cached) trace.conversion = "native";
                trace.Record("discovery=hit");
                return imported;
            } catch (const std::exception&) {
                trace.Record("invalid discovery record, inspecting archive");
            }
        } else if (cached && status == startup::Lookup::SourceChanged) {
            entry.Invalid("source identity changed");
            cached = false;
        }
    }
    startup::Count(startup::Event::Miss);
    if (cached) {
        try {
            trace.Record("reading cached pack");
            report = custom_model_import::Inspect(entry.toc, {}, target);
            auto imported = catalog(entry.toc, report);
            discovery.Save(entry.toc, report);
            return imported;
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

    report = custom_model_import::Inspect(input, [&] {
        // Decide before attempting any writes, including staging. A failed
        // conversion must never make the native hook mount the original.
        trace.required = true;
        trace.conversion = "required";
        trace.Record("building compatible copy");
        return entry.Stage() / L"output";
    }, target, rigRecipe);
    auto imported = catalog(input, report);
    trace.conversion = imported.convertedMeshes ? "converted" : (wrapped ? "unwrapped" : "native");
    if (imported.convertedMeshes || wrapped) {
        trace.required = true;
        entry.Publish(imported.tocPath.parent_path());
        imported.tocPath = entry.toc;
    }
    discovery.Save(imported.tocPath, report);
    return imported;
}

custom_model_import::ImportedContainer PrepareInstalledPack(
    const Path& cacheRoot, const Path& toc, const std::wstring& plugin, Trace& trace, Target target) {
    mod_containers::Report report;
    auto imported = PrepareInstalled(cacheRoot, toc, plugin, trace, target, report);
    Observe(toc, imported.tocPath, target, trace.published);
    return imported;
}

static void WriteStockResource(const std::filesystem::path& path, std::string_view bytes) {
    if (bytes.empty()) throw std::runtime_error("Missing bundled stock FIT resource");
    std::ofstream output(path, std::ios::binary);
    output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    output.close();
    if (!output) throw std::runtime_error("Could not write bundled stock FIT resource");
}

custom_model_import::ImportedContainer PrepareStockPack(
    const StockRecipe& stock, const std::wstring& plugin, Trace& trace,
    const startup::FreshHash& fresh, Path* profile) {
    trace.required = true;
    const auto legacy = stock.legacyToc.parent_path();
    const auto cache = legacy.parent_path();
    const auto rig = ReadRig(cache, plugin);
    // A fused output already reflects the current rig. Keep its identity
    // separate from an older recipe-only cache, even if the rig is removed.
    auto name = legacy.filename().wstring() + L"-fit105-v1";
    if (!rig.empty()) name += L"-rig-" + std::to_wstring(std::hash<std::string>{}(rig));
    const auto slot = cache / name;
    const bool bundled = stock.diskRecipe.empty();
    if (bundled && !profile) throw std::runtime_error("Missing stock profile destination");
    Entry entry(slot / stock.legacyToc.filename(), trace);
    if (bundled) *profile = slot / L"retroFITS.json";
    const auto data = Path(stock.source).replace_extension(
        stock.source.extension() == L".rfutoc" ? L".rfucas" : L".ucas");
    // Embedded recipe and profile digests are already part of the slot name.
    const startup::Discovery discovery(slot, bundled ? stock.source : stock.diskRecipe, data, stock.source);
    const auto track = [&] {
        Observe(stock.source, entry.toc, Target::Rebirth105, trace.published, bundled ? L"retroFITS.json" : L"");
    };
    if (!fs::exists(slot) && fs::exists(legacy)) {
        Entry previous(stock.legacyToc, trace);
        if (previous.Lookup() && (!bundled || fs::is_regular_file(legacy / L"retroFITS.json"))) {
            trace.Record("stock recipe ready");
            mod_containers::Report report;
            auto result = PrepareInstalled(cache, stock.legacyToc, plugin, trace, Target::Rebirth105, report);
            if (Migrate(stock, result.tocPath, entry.toc, fresh, trace)) {
                result.tocPath = entry.toc;
                trace.cache = "migrated";
                trace.published = true;
                track();
                discovery.Save(entry.toc, report);
            } else if (bundled) {
                *profile = legacy / L"retroFITS.json";
            }
            return result;
        }
    }
    const auto catalog = [&](const mod_containers::Report& report) {
        auto result = custom_model_import::ReadCatalog(entry.toc, report);
        result.tocPath = entry.toc;
        dresscode_catalog::GroupPluginVariants(result.outfits, Path(plugin).u8string());
        return result;
    };
    trace.Record("preparing");
    if (entry.Lookup()) {
        try {
            if (bundled && !fs::is_regular_file(*profile)) throw std::runtime_error("missing bundled outfit profile");
            mod_containers::Report report;
            const auto status = discovery.Read(entry.toc, report);
            if (status == startup::Lookup::SourceChanged) throw std::runtime_error("stock source changed");
            if (status == startup::Lookup::Hit) {
                auto result = catalog(report);
                startup::Count(startup::Event::Hit);
                trace.Record("discovery=hit");
                track();
                return result;
            }
            trace.Record("reading cached pack");
            report = custom_model_import::Inspect(entry.toc, {}, mesh_compatibility::Target::Rebirth105);
            auto result = catalog(report);
            discovery.Save(entry.toc, report);
            startup::Count(startup::Event::Miss);
            track();
            return result;
        } catch (const std::exception& failure) {
            entry.Invalid(failure.what());
        }
    }

    startup::Count(startup::Event::Miss);
    trace.conversion = "required";
    trace.Record("building stock and mesh changes together");
    const auto stage = entry.Stage();
    const auto output = stage / L"output";
    const auto recipe = bundled ? stage / L"stockfit.rfmap" : stock.diskRecipe;
    if (bundled) WriteStockResource(recipe, stock.bundledRecipe);
    auto report = custom_model_import::PrepareStockFitRebirth105(stock.source, recipe, output, rig, fresh);
    // Deployment tools can rename the loose source to set load priority.
    entry.RenameStagedArchive(stock.source);
    if (bundled) WriteStockResource(output / L"retroFITS.json", stock.bundledProfile);
    auto result = catalog(report);
    trace.conversion = "converted";
    entry.Publish(output);
    discovery.Save(entry.toc, report);
    trace.Record("stock recipe ready");
    track();
    return result;
}

} // namespace outfit_cache
