#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include "../src/OutfitCache.h"
#include "../src/CacheWarmup.h"
#include "../src/CacheMaintenance.h"
#include "../src/Startup.h"

#include <algorithm>
#include <cassert>
#include <fstream>
#include <iostream>
#include <thread>

namespace fs = std::filesystem;
using namespace outfit_cache;
using mesh_compatibility::Target;
using mod_containers::Bytes;

static std::vector<std::string> messages;
static void Log(const char* s) { messages.emplace_back(s); }

// A stock-style mesh with two sections. Acc moves from the second section
// to the first after LOD0. Only the final LOD stores its buffers inline.
static void CheckTiara(unsigned lods) {
    Bytes mesh, bulk;
    auto put = [](Bytes& bytes, std::size_t at, auto value) {
        assert(at + sizeof(value) <= bytes.size());
        std::memcpy(bytes.data() + at, &value, sizeof(value));
    };
    auto append = [&](unsigned n) {
        const auto start = mesh.size();
        mesh.resize(start + n);
        return start;
    };
    auto word = [&](unsigned n) { put(mesh, append(4), n); };
    append(30);
    mesh[0] = 1;
    for (int i = 0; i < 3; ++i) put(mesh, 14 + i * 4, 1.0f);
    put(mesh, 26, 1.732f);
    word(2); append(80);
    for (unsigned stride : {12u, 40u, 12u}) { word(8); append(8 * stride); }
    word(1); word(lods);
    for (unsigned lod = 0; lod < lods; ++lod) {
        const unsigned tiara = lod ? 3 : 3351;
        const unsigned vertices = tiara + 2;
        append(10); word(0); word(2);
        for (int section = 0; section < 2; ++section) {
            const auto start = append(33);
            mesh[start + 1] = 1;
            word(2); word(7u | (3u << 16)); // Section bone indices 0 and 1.
            word(section == (lod ? 0 : 1) ? tiara + 1 : 1);
            append(30);
        }
        word(0);
        const bool streamed = lod + 1 < lods;
        const unsigned stride = lod ? 8 : 16;
        std::size_t positions, weights;
        if (streamed) {
            const auto start = append(185);
            positions = bulk.size();
            weights = positions + vertices * 12;
            bulk.resize(weights + vertices * stride);
            put(mesh, start + 12, vertices * (12 + stride));
            put(mesh, start + 16, std::uint64_t(positions));
            put(mesh, start + 49, vertices);
            put(mesh, start + 65, stride / 2);
            put(mesh, start + 93, vertices * 12);
            put(mesh, start + 121, vertices * 12);
            put(mesh, start + 125, vertices * stride);
        } else {
            append(6); mesh.push_back(2); word(2); word(0);
            append(8); word(12); word(vertices);
            positions = append(vertices * 12);
            append(2); word(1); word(vertices); append(8);
            for (int i = 0; i < 2; ++i) { word(4); word(vertices); append(4 * vertices); }
            append(6); word(stride / 2); append(16); word(vertices * stride);
            weights = append(vertices * stride);
        }
        auto& data = streamed ? bulk : mesh;
        for (unsigned i = 0; i < vertices; ++i) {
            // The other section also extends above the tiara threshold.
            put(data, positions + i * 12 + 8, i == (lod ? 0u : 1u) ? 145.0f : 170.0f);
            const auto pos = weights + i * stride;
            data[pos + stride / 2] = 255;
            if (i == (lod ? 0u : 1u)) {
                data[pos + 1] = 1;
                data[pos + stride / 2] = 160;
                data[pos + stride / 2 + 1] = 95;
            }
        }
    }
    const auto result = mesh_compatibility::WithoutTiara(mesh, bulk, 1, 160);
    assert(result.size() == lods);
    for (unsigned lod = 0; lod < lods; ++lod) {
        const auto& level = result[lod];
        const auto& jewelry = level[lod ? 0 : 1];
        assert(jewelry.bones[0] == 7 && jewelry.bones[1] == 3);
        assert(jewelry.weights[0] == 160 && jewelry.weights[1] == 95);
        assert((lod ? level.back() : level.front()).weights[0] == 255);
        for (std::size_t i = lod ? 1 : 2; i < level.size() - (lod ? 1 : 0); ++i)
            assert(!level[i].weights[0]);
    }
    assert(mesh_compatibility::WithoutTiara(mesh, bulk, 0, 160).empty());
    bulk.pop_back();
    assert(mesh_compatibility::WithoutTiara(mesh, bulk, 1, 160).empty());
}

static void Write(const Path& path, const Bytes& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    out.close();
    assert(out);
}

// One uncompressed, 16-byte header chunk and an empty UE4 v11 PAK index.
static void Fixture(const Path& toc) {
    fs::create_directories(toc.parent_path());
    Bytes table(144 + 12 + 10 + 12 + 33);
    std::memcpy(table.data(), "-==--==--==--==-", 16);
    table[16] = 2;
    table[20] = 144;
    table[24] = table[28] = 1;
    table[32] = 12;
    table[44] = 16;
    table[56] = 17;
    table[155] = 10;
    table[165] = table[171] = table[174] = 16;
    Bytes data(16, 42);
    assert(BCryptHash(BCRYPT_SHA1_ALG_HANDLE, nullptr, 0, data.data(), 16,
                      table.data() + 178, 20) >= 0);
    Write(toc, table);
    Write(Path(toc).replace_extension(".ucas"), data);
    Bytes pak(16 + 221);
    const auto footer = pak.size() - 204;
    const std::uint32_t magic = 0x5a6f12e1;
    std::memcpy(pak.data() + footer, &magic, 4);
    pak[footer + 4] = 11;
    pak[footer + 16] = 16;
    assert(BCryptHash(BCRYPT_SHA1_ALG_HANDLE, nullptr, 0, pak.data(), 16,
                      pak.data() + footer + 24, 20) >= 0);
    Write(Path(toc).replace_extension(".pak"), pak);
}

// Substitute the game's decoder/mesh conversion only. The production slot, key,
// validation, publication, diagnostics, and fallback decision run unchanged.
enum class Mode { Convert, Native, Locked, FailedWrite, BadCacheRead, BadOutput };
static Mode mode;
static HANDLE held = INVALID_HANDLE_VALUE;
static Path heldStage;
static int conversions, inspections;
extern "C" std::uint64_t retrofits_cityhash64(const std::uint8_t*, std::size_t) { std::abort(); }
void dresscode_catalog::GroupPluginVariants(std::vector<Outfit>&, std::string_view) {}
mod_containers::Report custom_model_import::Inspect(
    const Path& toc, const mod_containers::ConversionOutput& begin, Target, std::string_view) {
    ++inspections;
    if (!begin && mode == Mode::BadCacheRead) throw std::runtime_error("Bad export");
    if (!begin || mode == Mode::Native) return {{}, 0, {{1,2,3}}, {{4,5}}};
    ++conversions;
    const auto output = begin();
    if (mode == Mode::FailedWrite) throw std::runtime_error("Write failed after conversion");
    const auto out = output / toc.filename();
    Fixture(out);
    if (mode == Mode::BadOutput) fs::resize_file(out, 6);
    if (mode == Mode::Locked) {
        heldStage = output.parent_path();
        held = CreateFileW(output.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        assert(held != INVALID_HANDLE_VALUE);
    }
    return {output, 1, {{1,2,3}}, {{4,5}}};
}

custom_model_import::ImportedContainer custom_model_import::ReadCatalog(
    const Path& toc, const mod_containers::Report& report) {
    if (report.characterRegistrations.empty() && report.wardrobePackages.empty()) return {toc, 0, {}, {}};
    assert(report.characterRegistrations == std::vector<Bytes>({{1,2,3}}));
    assert(report.wardrobePackages == std::vector<Bytes>({{4,5}}));
    return {report.convertedMeshes ? report.outputDirectory / toc.filename() : toc, report.convertedMeshes, {}, {}};
}

static void CheckCache(const Path& folder, Target target) {
    const auto source = folder / "Example.utoc";
    Fixture(source);
    const auto original = mod_containers::Sha256(source);
    const auto cache = folder / ".retrocache";
    const auto profile = folder / ".retroprofiles/Example.json";
    fs::create_directories(profile.parent_path());
    Write(profile, Bytes{1,2,3});
    const auto run = [&](Mode test, const char* status, bool skip = false) {
        mode = test;
        Trace trace(Log, L"Example", source);
        Path result;
        try {
            result = PrepareInstalledPack(cache, source, L"Example", trace, target).tocPath;
            assert(!skip);
            trace.Record("mount=accepted");
        } catch (const std::exception&) {
            assert(skip && trace.SkipOnFailure(false));
            trace.Record("mount=skipped");
        }
        if (held != INVALID_HANDLE_VALUE) {
            CloseHandle(held);
            held = INVALID_HANDLE_VALUE;
            // Windows cannot remove the staging directory while the fixture
            // holds it open without FILE_SHARE_DELETE. Check rollback first.
            assert(heldStage.parent_path() == cache && heldStage.filename().wstring().find(L'-') != Path::string_type::npos);
            assert(!fs::exists(Path(heldStage.wstring() + L"-previous")));
            fs::remove_all(heldStage);
        }
        assert(trace.cache == std::string(status));
        assert(messages.back().find("plugin=Example file=Example.utoc cache=") != std::string::npos);
        if (test == Mode::Native) {
            assert(!trace.SkipOnFailure(false) && trace.SkipOnFailure(true));
        }
        return result;
    };
    Write(cache, Bytes{3}); // A file blocks creation of the cache directory.
    assert(run(Mode::Native, "miss") == source); // Indexing must remain optional.
    run(Mode::Convert, "miss", true);
    assert(fs::file_size(cache) == 1);
    fs::remove(cache);
    run(Mode::Locked, "miss", true);
    run(Mode::FailedWrite, "miss", true);
    run(Mode::BadOutput, "miss", true);
    assert(fs::is_empty(cache));
    auto cached = run(Mode::Convert, "created");
    assert(cached != source);
    const auto index = cache / ".discovery" / (cached.parent_path().filename().wstring() + L".rfi");
    const int initial = inspections;
    const int before = conversions;
    assert(run(Mode::Convert, "hit") == cached && before == conversions);
    assert(inspections == initial && fs::is_regular_file(index));
    auto old = startup::records::ReadRecord(index, 1024 * 1024);
    assert(old.substr(0, 5) == "RFI3/");
    old[3] = '2';
    startup::records::Publish(index, old);
    assert(run(Mode::Convert, "hit") == cached && inspections == initial + 1 && conversions == before);
    assert(run(Mode::Convert, "hit") == cached && inspections == initial + 1);
    Write(index, Bytes{1,2,3}); // Bad metadata must not discard a healthy archive.
    assert(run(Mode::Convert, "hit") == cached && inspections == initial + 2);
    const auto unrelated = cache / "neighbor/keep.txt";
    fs::create_directories(unrelated.parent_path());
    Write(unrelated, Bytes{31});
    for (const char* extension : {".pak", ".utoc", ".ucas"}) {
        const auto file = Path(cached).replace_extension(extension);
        for (const auto damage : {0, 1, 2}) {
            if (damage == 0) fs::remove(file);
            if (damage == 1) fs::resize_file(file, 3);
            if (damage == 2) fs::resize_file(file, 0);
            assert(run(Mode::Convert, "rebuilt") == cached);
            mod_containers::ValidateCache(cached);
        }
    }
    auto pak = Path(cached).replace_extension(".pak");
    std::fstream(pak, std::ios::in | std::ios::out | std::ios::binary).put('!');
    run(Mode::Convert, "rebuilt");
    std::fstream(cached, std::ios::in | std::ios::out | std::ios::binary).seekp(166).put('!');
    run(Mode::Convert, "rebuilt");
    auto data = Path(cached).replace_extension(".ucas");
    std::fstream(data, std::ios::in | std::ios::out | std::ios::binary).put('!');
    run(Mode::Convert, "rebuilt");
    fs::remove(index);
    run(Mode::BadCacheRead, "rebuilt");
    // Failed publication must roll back the old directory, never fall back to source.
    fs::remove(pak);
    run(Mode::Locked, "invalid", true);
    assert(fs::exists(cached) && !fs::exists(pak));
    run(Mode::Convert, "rebuilt");
    assert(run(Mode::Convert, "hit") == cached);
    assert(original == mod_containers::Sha256(source));
    assert(fs::file_size(profile) == 3 && fs::file_size(unrelated) == 1);
    assert(std::distance(fs::directory_iterator(cache), fs::directory_iterator{}) == 3);

    Write(cached.parent_path() / "other.txt", Bytes{1, 2});
    fs::remove(pak);
    run(Mode::Convert, "rebuilt");
    bool preserved = false;
    for (const auto& item : fs::directory_iterator(cache)) {
        if (fs::exists(item.path() / "other.txt")) preserved = true;
    }
    assert(preserved);

    const auto wrapped = folder / "Wrapped.rfutoc";
    for (const auto* ext : {L"pak", L"utoc", L"ucas"}) {
        fs::copy_file(Path(source).replace_extension(ext),
                      Path(wrapped).replace_extension(std::wstring(L".rf") + ext));
    }
    mode = Mode::Native;
    Trace trace(Log, L"Wrapped", wrapped);
    const auto copy = PrepareInstalledPack(cache, wrapped, L"Wrapped", trace, target);
    assert(copy.tocPath.filename() == "Wrapped.utoc" && copy.tocPath.parent_path().parent_path() == cache);
    assert(trace.required && trace.cache == std::string("created"));
    fs::remove(copy.tocPath);
    Trace repair(Log, L"Wrapped", wrapped);
    assert(PrepareInstalledPack(cache, wrapped, L"Wrapped", repair, target).tocPath == copy.tocPath);
    assert(repair.cache == std::string("rebuilt") && mod_containers::Sha256(wrapped) == original);
}

static int decodes;
static bool DecodeTestBlock(const std::string& codec, const Bytes& input, Bytes& out) {
    assert(codec == "test" && input.size() == 16 && out.size() == 160);
    ++decodes;
    out[44] = 64;
    out[48] = 136;
    const std::uint64_t registration = 0xbc84a4240bbde881;
    std::memcpy(out.data() + 64 + 32, &registration, sizeof(registration));
    out.back() = 17;
    return true;
}

static void CheckPrefixReuse(const Path& folder) {
    const auto toc = folder / "Compressed.utoc";
    Fixture(toc);
    Bytes header(static_cast<std::size_t>(fs::file_size(toc)));
    std::ifstream(toc, std::ios::binary).read(reinterpret_cast<char*>(header.data()), header.size());
    header[36] = 1;
    header[40] = 8;
    header[44] = 160;
    header[155] = 2; // Export bundle
    header[165] = header[174] = 160;
    header[177] = 1;
    header.insert(header.begin() + 178, {'t','e','s','t',0,0,0,0});
    Write(toc, header);
    const auto result = mod_containers::Prepare(toc, {}, DecodeTestBlock);
    assert(decodes == 1); // Summary, export table, and whole registration share one block.
    assert(result.characterRegistrations.size() == 1 && result.characterRegistrations.front().back() == 17);
}

// Use production recipe parsing, hashing, writing, and validation here. This
// fixture has no meshes so the decoder and game are not needed.
static int stockBuilds;
mod_containers::Report custom_model_import::PrepareStockFitRebirth105(
    const Path& toc, const Path& recipe, const Path& out, std::string_view rig, const startup::FreshHash& fresh) {
    ++stockBuilds;
    return mod_containers::PrepareStockFit(toc, recipe, out, nullptr, rig, fresh);
}

static Bytes ReadBytes(const Path& file) {
    std::ifstream stream(file, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(stream), {});
}

static void CheckStock(const Path& root) {
    const auto toc = root / "Source.utoc";
    const auto data = root / "Source.ucas";
    const auto recipe = root / "stockfit.rfmap";
    const auto cache = root / ".retrocache";
    Fixture(toc);
    const auto tocHash = mod_containers::Sha256(toc);
    const auto dataHash = mod_containers::Sha256(data);
    const auto pak = ReadBytes(root / "Source.pak");
    const auto header = ReadBytes(toc);
    Bytes bytes{'R','F','S','T','O','C','K','1'};
    bytes.insert(bytes.end(), tocHash.begin(), tocHash.end());
    bytes.insert(bytes.end(), dataHash.begin(), dataHash.end());
    bytes.insert(bytes.end(), header.begin(), header.begin() + 156);
    auto append = [&](std::uint32_t v) {
        for (int n = 0; n < 4; ++n) bytes.push_back(static_cast<std::uint8_t>(v >> (8 * n)));
    };
    append(static_cast<std::uint32_t>(pak.size()));
    bytes.insert(bytes.end(), pak.begin(), pak.end());
    append(1);
    append(0);
    append(16);
    // A large replacement exercises asynchronous hashing on multi-core hosts.
    constexpr unsigned count = 300 * 1024;
    append(count);
    bytes.resize(bytes.size() + count, 51);
    Write(recipe, bytes);
    startup::FreshHash fresh;
    assert(startup::DataHash(cache, data, &fresh) == dataHash);
    assert(fresh.Verify(data) == dataHash);
    StockRecipe spec{toc, recipe, cache / "local/Example.utoc", {}, {}};
    auto run = [&] {
        Trace trace(Log, L"Example", toc);
        return PrepareStockPack(spec, L"Example", trace, fresh).tocPath;
    };
    const auto out = run();
    assert(stockBuilds == 1 && !fs::exists(spec.legacyToc));
    assert(out.filename() == "Example.utoc");
    mod_containers::ValidateCache(out);
    const auto generated = Path(out).replace_extension(".ucas");
    assert(ReadBytes(generated) == Bytes(count, 51));
    assert(out == run() && stockBuilds == 1);
    fs::resize_file(generated, 7);
    assert(out == run() && stockBuilds == 2);
    mod_containers::ValidateCache(out);
    const auto originalTime = fs::last_write_time(data);
    Write(data, Bytes(16, 43));
    fs::last_write_time(data, originalTime);
    assert(fresh.Verify(data) != dataHash);
    bool rejected = false;
    try { run(); } catch (const std::exception&) { rejected = true; }
    assert(rejected && stockBuilds == 3);
    mod_containers::ValidateCache(out); // Failed repair preserved the good copy.
    Write(data, Bytes(16, 42));
    fs::rename(toc, root / "Source.rfutoc");
    fs::rename(data, root / "Source.rfucas");
    spec.source = root / "Source.rfutoc";
    spec.legacyToc = cache / "private/Source.utoc";
    const auto wrapped = run();
    assert(ReadBytes(Path(wrapped).replace_extension(".ucas")) == ReadBytes(generated));
    assert(!fs::exists(data));
    spec.legacyToc = cache / "bundled/Example.utoc";
    spec.diskRecipe.clear();
    spec.bundledRecipe = {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    spec.bundledProfile = "{}";
    Trace bundle(Log, L"Example", spec.source);
    Path profile;
    const auto bundled = PrepareStockPack(spec, L"Example", bundle, fresh, &profile);
    assert(profile.parent_path() == bundled.tocPath.parent_path() && fs::file_size(profile) == 2);
    fs::remove(profile);
    PrepareStockPack(spec, L"Example", bundle, fresh, &profile);
    assert(fs::file_size(profile) == 2 && bundle.cache == std::string("rebuilt"));
}

static void CheckDiscovery(const Path& folder) {
    const auto source = folder / "Native.utoc";
    Fixture(source);
    const auto data = Path(source).replace_extension(".ucas");
    const auto root = folder / ".retrocache";
    mode = Mode::Native;
    auto read = [&](Target t) {
        Trace trace(Log, L"Native", source);
        assert(PrepareInstalledPack(root, source, L"Native", trace, t).tocPath == source);
    };
    const int before = inspections;
    read(Target::Rebirth105);
    Trace recipe(Log, L"Native", source);
    recipe.required = true; // already remapped by a loose recipe
    assert(PrepareInstalledPack(root, source, L"Native", recipe, Target::Rebirth105).tocPath == source);
    read(Target::Rebirth105);
    assert(inspections == before + 1);
    read(Target::Rebirth104);
    assert(inspections == before + 2);
    const auto first = startup::DataHash(root, data);
    assert(first == startup::DataHash(root, data));
    const auto time = fs::last_write_time(data);
    Write(data, Bytes(16, 43));
    fs::last_write_time(data, time);
    auto updated = startup::DataHash(root, data);
    assert(updated != first && updated == mod_containers::Sha256(data));
    read(Target::Rebirth105);
    assert(inspections == before + 3);
    assert(startup::PortraitRoot("/RetroFITSGenerated_ac2/Portraits/A.A") == "RetroFITSGenerated_ac2");
    assert(startup::PortraitRoot("/RetroFITSCapture_abc/P.A") == "RetroFITSCapture_abc");
    assert(startup::PortraitRoot("/RetroFITSPortraits_X/A.A") == "RetroFITSPortraits_X");
    for (auto invalid : {"", "/Game/X", "/RetroFITSGenerated_../X", "/RetroFITSGenerated_abc\\dir/X",
                         "/RetroFITSGenerated_X", "/RetroFITSGenerated_/Missing"})
        assert(startup::PortraitRoot(invalid).empty());
}

static void CheckMigration(const Path& end) {
    const auto root = end / "Mods/.retrocache";
    const auto toc = end / "Content/Paks/~mods/Original.utoc";
    Fixture(toc);
    auto tocHash = mod_containers::Sha256(toc);
    auto dataHash = mod_containers::Sha256(Path(toc).replace_extension(".ucas"));
    std::string recipe = "RFSTOCK1";
    recipe.append(reinterpret_cast<char*>(tocHash.data()), tocHash.size());
    recipe.append(reinterpret_cast<char*>(dataHash.data()), dataHash.size());
    StockRecipe spec{toc, {}, root / "loose-123-1/Example.utoc", recipe, "{}"};
    Fixture(spec.legacyToc);
    const auto old = spec.legacyToc.parent_path();
    const auto newSlot = root / "loose-123-1-fit105-v1";
    const auto profile = old / "retroFITS.json";
    Write(profile, {'{','}'});
    Trace trace(Log, L"Example", toc);
    mode = Mode::Convert;
    // Produce the old second-pass archive using the real key and publisher.
    const auto final = PrepareInstalledPack(root, spec.legacyToc, L"Example", trace).tocPath;
    const auto finalId = startup::records::Stamp(final);
    const int builds = conversions;
    const int recipes = stockBuilds;
    Path author;
    auto run = [&] {
        Trace attempt(Log, L"Example", toc);
        return PrepareStockPack(spec, L"Example", attempt, {}, &author).tocPath;
    };
    // Extra files, edited sidecars, mismatched sources, and a sharing violation
    // must never destroy the only usable copy or force another conversion.
    Write(old / "notes.txt", {1});
    assert(run() == final && author == profile && !fs::exists(newSlot));
    fs::remove(old / "notes.txt");
    Write(profile, {'{',' ','}'});
    assert(run() == final && fs::file_size(profile) == 3);
    Write(profile, {'{','}'});
    recipe.back() ^= 1;
    assert(run() == final && !fs::exists(newSlot));
    recipe.back() ^= 1;
    const auto lock = CreateFileW(final.parent_path().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    assert(lock != INVALID_HANDLE_VALUE);
    assert(run() == final && fs::exists(profile) && !fs::exists(final.parent_path() / "retroFITS.json"));
    CloseHandle(lock);
    const auto migrated = run();
    assert(migrated == newSlot / "Example.utoc" && author == newSlot / "retroFITS.json");
    assert(startup::records::Stamp(migrated) == finalId);
    assert(fs::exists(old) && !fs::exists(final.parent_path()));
    mod_containers::ValidateCache(spec.legacyToc); // Preserved until registration.
    assert(ReadBytes(author) == Bytes({'{','}'}));
    Maintain(root, Target::Rebirth105, Log);
    assert(!fs::exists(old));
    assert(messages.back().find("migrated=1 retired=1 reclaimed_bytes=464") != std::string::npos);
    const auto checks = inspections;
    assert(run() == migrated && conversions == builds && stockBuilds == recipes && inspections == checks);
    Maintain(root, Target::Rebirth105, Log);
    assert(messages.back().find("migrated=0 retired=0 reclaimed_bytes=0") != std::string::npos);
    assert(fs::exists(migrated) && fs::exists(toc));

    // A recipe needing no mesh edits has just one folder to move.
    spec.legacyToc = root / "stock-123/Example.utoc";
    Fixture(spec.legacyToc);
    spec.diskRecipe = end / "Mods/stockfit.rfmap";
    Write(spec.diskRecipe, Bytes(recipe.begin(), recipe.end()));
    mode = Mode::Native;
    const auto single = run();
    assert(single.parent_path() == root / "stock-123-fit105-v1" && !fs::exists(spec.legacyToc));
    mod_containers::ValidateCache(single);
    Maintain(root, Target::Rebirth105, Log);
    assert(messages.back().find("migrated=1 retired=1") != std::string::npos); // Superseded same source.
    assert(!fs::exists(migrated) && fs::exists(single));
}

static void CheckMaintenance(const Path& end) {
    const auto root = end / "Mods/.retrocache";
    const auto source = end / "Mods/Installed/Example.utoc";
    const auto profile = end / "Mods/.retroprofiles/Example.json";
    const auto portrait = end / ".retrocache/portraits/Example/Example.utoc";
    const auto other = root / "777/Example.utoc";
    Fixture(source);
    Fixture(portrait);
    Fixture(other); // A valid-looking, untracked archive is never a deletion candidate.
    fs::create_directories(profile.parent_path());
    Write(profile, {9});
    auto use = [&](Target target = Target::Rebirth105) {
        mode = Mode::Convert;
        Trace trace(Log, L"Example", source);
        return PrepareInstalledPack(root, source, L"Example", trace, target).tocPath;
    };
    auto sweep = [&] { Maintain(root, Target::Rebirth105, Log); };
    auto update = [&] { fs::last_write_time(source, fs::last_write_time(source) + std::chrono::seconds(1)); };
    const auto a = use();
    sweep();
    update();
    const auto b = use();
    assert(a != b && fs::exists(a));
    const auto lock = CreateFileW(a.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    assert(lock != INVALID_HANDLE_VALUE);
    sweep();
    mod_containers::ValidateCache(a);
    CloseHandle(lock);
    sweep(); // The source exists but this launch did not prepare it.
    assert(fs::exists(a) && fs::exists(b));
    assert(use() == b);
    sweep();
    assert(!fs::exists(a) && fs::exists(b));
    const auto legacy = use(Target::Rebirth104);
    Maintain(root, Target::Rebirth104, Log);
    assert(fs::exists(b) && legacy != b);
    const auto disabled = end / "Disabled.utoc";
    fs::rename(source, disabled);
    sweep();
    assert(fs::exists(b));
    fs::rename(disabled, source);
    // Seeing this source again resets the missing-launch count.
    Observe(source, b, Target::Rebirth105);
    sweep();
    fs::remove(source);
    sweep();
    assert(fs::exists(b));
    sweep();
    assert(!fs::exists(b) && fs::exists(legacy));

    Fixture(source);
    const auto changed = use();
    sweep();
    Write(Path(changed).replace_extension(".ucas"), Bytes(16, 43));
    update();
    const auto extra = use();
    sweep();
    Write(extra.parent_path() / "notes.bak", {1});
    update();
    const auto linked = use();
    sweep();
    fs::create_hard_link(linked, end / "keep.utoc");
    update();
    const auto damaged = use();
    sweep();
    const auto record = root / ".discovery" / (damaged.parent_path().filename().wstring() + L".rf105");
    Write(record, {9});
    fs::remove(source);
    sweep();
    sweep();
    for (const auto& file : {changed, extra, linked, damaged, other, portrait, profile, legacy})
        assert(fs::exists(file));
    assert(ReadBytes(profile) == Bytes({9}) && ReadBytes(extra.parent_path() / "notes.bak") == Bytes({1}));
}

static void CheckStagedRename(const Path& root) {
    Trace trace(Log, L"Generated", root / "Original.utoc");
    Entry entry(root / "published/Generated.utoc", trace);
    const auto output = entry.Stage() / "output";
    Fixture(output / "Original.utoc");
    HANDLE file = CreateFileW((output / "Original.ucas").c_str(), GENERIC_READ, FILE_SHARE_READ,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    assert(file != INVALID_HANDLE_VALUE);
    std::thread release([file] { Sleep(20); CloseHandle(file); });
    try {
        entry.RenameStagedArchive(root / "Original.utoc");
    } catch (...) {
        release.join();
        throw;
    }
    release.join();
    entry.RenameStagedArchive(entry.toc);
    mod_containers::ValidateCache(output / entry.toc.filename());
    Fixture(output / "Second.utoc");
    bool collision = false;
    try { entry.RenameStagedArchive("Second.utoc"); }
    catch (const fs::filesystem_error&) { collision = true; }
    assert(collision && fs::exists(output / "Second.pak"));
    mod_containers::ValidateCache(output / entry.toc.filename());
}

static void CheckTemporaryLock(const Path& root) {
    Trace trace(Log, L"Temporary", root / "Temporary.utoc");
    Entry entry(root / "published/Temporary.utoc", trace);
    assert(!entry.Lookup());
    const auto output = entry.Stage() / "output";
    Fixture(output / entry.toc.filename());
    HANDLE lock = CreateFileW(output.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    assert(lock != INVALID_HANDLE_VALUE);
    std::thread unlock([lock] { Sleep(20); CloseHandle(lock); });
    try {
        entry.Publish(output);
    } catch (...) {
        unlock.join();
        throw;
    }
    unlock.join();
    assert(trace.cache == std::string("created"));
    mod_containers::ValidateCache(entry.toc);
}

static void CheckWarnings(const Path& folder) {
    Duplicates warnings;
    const auto a = folder / "first/Example.utoc", b = folder / "second/Variant.utoc";
    Fixture(a);
    Fixture(b);
    messages.clear();
    for (int i = 0; i < 2; ++i) {
        warnings.Plugin(a.parent_path() / "Example.uplugin", Log);
        warnings.Container(a, Log);
    }
    assert(messages.empty());
    for (int i = 0; i < 2; ++i) {
        warnings.Plugin(b.parent_path() / "EXAMPLE.uplugin", Log);
        warnings.Container(b, Log);
    }
    assert(messages.size() == 2);
    for (const auto& msg : messages) {
        assert(msg.find("Warning: duplicate") != msg.npos && msg.find("first") != msg.npos &&
               msg.find("second") != msg.npos);
    }
    mod_containers::ValidateCache(a);
    mod_containers::ValidateCache(b);
}

static void CheckWarmup(const fs::path& end) {
    constexpr auto gib = 1024ull * 1024 * 1024;
    assert(warmup::Width(16, 16 * gib, 30) == 8);
    assert(warmup::Width(6, 16 * gib, 30) == 6);
    assert(warmup::Width(1, 16 * gib) == 1);
    assert(warmup::Width(4, gib - 1) == 0);
    assert(warmup::Width(warmup::Processors(0x55), 16 * gib, 30) == 4);
    assert(warmup::Processors(std::uintptr_t{1} << 63) == 1);
    assert(warmup::Processors(0) == 0);
    assert(warmup::Width(4, 3 * gib, 30) == 3);
    assert(warmup::Width(4, 16 * gib, 1) == 1);
    assert(warmup::Width(4, 16 * gib, 0) == 0);
    assert(warmup::Width(16, gib, 30) == 1);
    assert(warmup::Width(16, 16 * gib, 2) == 2);
    auto pack = [](const fs::path& folder, const char* name, uint64_t id) {
        fs::create_directories(folder);
        const auto file = folder / name;
        std::ofstream(fs::path(file).replace_extension(".pak")) << "pak";
        std::ofstream(fs::path(file).replace_extension(".ucas")) << "data";
        char header[64] = "-==--==--==--==-";
        std::memcpy(header + 56, &id, sizeof(id));
        std::ofstream(fs::path(file).replace_extension(".utoc"), std::ios::binary).write(header, 64);
    };
    const auto plugin = end / "Mods/Example";
    pack(plugin / "Content/Paks/WindowsNoEditor", "example", 1);
    std::ofstream(plugin / "Example.uplugin") << "{}";
    const auto loose = end / "Content/Paks/~mods";
    pack(loose, "first", 2);
    pack(loose / "copies", "duplicate", 2);
    pack(loose, "disabled", 3);
    pack(loose, "missing", 4);
    fs::remove(loose / "missing.ucas");
    const auto permit = [](const wchar_t* file) -> int { return fs::path(file).stem() != L"disabled"; };
    const auto legacy = warmup::Candidates(end, false, permit);
    assert(legacy.size() == 1 && legacy.front().plugin == L"Example");
    const auto packs = warmup::Candidates(end, true, permit);
    assert(packs.size() == 2 && warmup::Candidates(end, true, nullptr).size() == 3);
    std::atomic<unsigned> calls{};
    auto failed = warmup::Run(packs, 2, [&](const warmup::Pack& job) {
        ++calls;
        if (job.plugin.empty()) throw std::runtime_error("Simulated conversion failure");
    });
    assert(calls == 2 && failed == 1);
    const auto before = warmup::Inventory(packs);
    std::ofstream(fs::path(packs.front().pak).replace_extension(".ucas"), std::ios::app) << "changed";
    assert(before.empty() || warmup::Inventory(packs) != before);
}

int wmain(int argc, wchar_t** argv) {
    CheckTiara(5);
    CheckTiara(6);
    const auto folder = fs::temp_directory_path() /
        ("retrofits-cache-test-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
    assert(fs::create_directory(folder));
    CheckCache(folder / "104", Target::Rebirth104);
    CheckWarmup(folder / "warmup");
    CheckCache(folder / "105", Target::Rebirth105);
    CheckPrefixReuse(folder / "prefix");
    CheckStock(folder / "stock");
    CheckDiscovery(folder / "discovery");
    CheckMigration(folder / "migration");
    CheckMaintenance(folder / "maintenance");
    CheckTemporaryLock(folder / "temporary");
    CheckStagedRename(folder / "rename");
    CheckWarnings(folder / "duplicates");
    fs::remove_all(folder);
    std::cout << "Outfit cache tests passed\n";
    // Optional read-only compatibility check against existing installations.
    for (int i = 1; i < argc; ++i) {
        unsigned count = 0;
        for (const auto& file : fs::recursive_directory_iterator(argv[i])) {
            if (file.path().extension() != L".utoc") continue;
            try { mod_containers::ValidateCache(file.path()); }
            catch (const std::exception& e) {
                std::cerr << file.path().u8string() << ": " << e.what() << "\n";
                return 1;
            }
            ++count;
        }
        std::cout << "Validated " << count << " existing containers\n";
    }
}
