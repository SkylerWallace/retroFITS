#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include "../src/OutfitCache.h"

#include <algorithm>
#include <cassert>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
using namespace outfit_cache;
using mesh_compatibility::Target;
using mod_containers::Bytes;

static std::vector<std::string> messages;
static void Log(const char* s) { messages.emplace_back(s); }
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
// validation, publication, diagnostics and fallback decision run unchanged.
enum class Mode { Convert, Native, Locked, FailedWrite, BadCacheRead, BadOutput };
static Mode mode;
static HANDLE held = INVALID_HANDLE_VALUE;
static Path heldStage;
static int conversions;
extern "C" std::uint64_t retrofits_cityhash64(const std::uint8_t*, std::size_t) { std::abort(); }
void dresscode_catalog::GroupPluginVariants(std::vector<Outfit>&, std::string_view) {}
custom_model_import::ImportedContainer custom_model_import::Prepare(
    const Path& toc, const mod_containers::ConversionOutput& begin, Target, std::string_view) {
    if (!begin && mode == Mode::BadCacheRead) throw std::runtime_error("Bad export");
    if (!begin || mode == Mode::Native) return {toc, 0, {}, {}};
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
    return {out, 1, {}, {}};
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
    assert(run(Mode::Native, "miss") == source);
    assert(!fs::exists(cache)); // Compatible archives do not need a writable cache.
    Write(cache, Bytes{3}); // A file blocks creation of the cache directory.
    run(Mode::Convert, "miss", true);
    assert(fs::file_size(cache) == 1);
    fs::remove(cache);
    run(Mode::Locked, "miss", true);
    run(Mode::FailedWrite, "miss", true);
    run(Mode::BadOutput, "miss", true);
    assert(fs::is_empty(cache));
    auto cached = run(Mode::Convert, "created");
    assert(cached != source);
    const int before = conversions;
    assert(run(Mode::Convert, "hit") == cached && before == conversions);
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
    run(Mode::BadCacheRead, "rebuilt");
    // Failed publication must roll back the old directory, never fall back to source.
    fs::remove(pak);
    run(Mode::Locked, "invalid", true);
    assert(fs::exists(cached) && !fs::exists(pak));
    run(Mode::Convert, "rebuilt");
    assert(run(Mode::Convert, "hit") == cached);
    assert(original == mod_containers::Sha256(source));
    assert(fs::file_size(profile) == 3 && fs::file_size(unrelated) == 1);
    assert(std::distance(fs::directory_iterator(cache), fs::directory_iterator{}) == 2);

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

int wmain(int argc, wchar_t** argv) {
    const auto folder = fs::temp_directory_path() /
        ("retrofits-cache-test-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
    assert(fs::create_directory(folder));
    CheckCache(folder / "104", Target::Rebirth104);
    CheckCache(folder / "105", Target::Rebirth105);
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
