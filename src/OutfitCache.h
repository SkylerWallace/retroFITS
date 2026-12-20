#pragma once

#include "CustomModelImport.h"

#include <mutex>
#include <unordered_map>

namespace outfit_cache {

using Path = std::filesystem::path;
using Logger = void(*)(const char*);

// One trace per source archive. Keep the conversion decision across exceptions.
struct Trace {
    Logger log;
    std::string source;
    const char* cache = "none";
    const char* conversion = "unknown";
    bool required = false;
    bool published = false;

    explicit Trace(Logger logger) : log(logger) {}
    Trace(Logger logger, const std::wstring& plugin, const Path& toc);
    void Record(const std::string& event) const;
    bool SkipOnFailure(bool explicitProfile) const { return required || explicitProfile; }
};

// A repeat scan of the same path is normal. Only report distinct sources.
class Duplicates {
public:
    void Plugin(const Path& descriptor, Logger log);
    void Container(const Path& toc, Logger log);
private:
    std::mutex mutex;
    std::unordered_map<std::wstring, Path> first;
    std::unordered_map<std::wstring, std::vector<std::wstring>> warned;
    void Observe(const std::wstring& identity, const Path& path, Logger log);
};

// Each slot is one generated archive. Never edit the installed source files.
class Entry {
public:
    Entry(const Path& toc, Trace& trace) : toc(toc), trace(trace) {}
    Entry(const Entry&) = delete;
    Entry& operator=(const Entry&) = delete;
    ~Entry();
    const Path toc;
    bool Lookup();
    bool IsRepairing() const { return repairing; }
    void Invalid(const std::string& reason);
    Path Stage();
    void RenameStagedArchive(const Path& source) const;
    void Publish(const Path& output);
private:
    Trace& trace;
    Path staging;
    bool repairing = false;
};

custom_model_import::ImportedContainer PrepareInstalledPack(
    const Path& cacheRoot, const Path& toc, const std::wstring& plugin, Trace& trace,
    mesh_compatibility::Target target = mesh_compatibility::Target::Rebirth105);

struct StockRecipe {
    Path source, diskRecipe, legacyToc;
    std::string_view bundledRecipe, bundledProfile;
};

// The optional profile path is returned for bundled replacements only.
custom_model_import::ImportedContainer PrepareStockPack(
    const StockRecipe& stock, const std::wstring& plugin, Trace& trace,
    const startup::FreshHash& fresh, Path* profile = nullptr);

} // namespace outfit_cache
