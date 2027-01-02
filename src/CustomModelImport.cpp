#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "RebirthAddresses.h"
#include <windows.h>

#include "CustomModelImport.h"
#include "ModContainers.h"
#include "third_party/rebirth_addr/rebirth_addr.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <iterator>
#include <stdexcept>

namespace custom_model_import {
namespace {

using namespace rebirth_addresses;

std::uint8_t* RebirthImage() {
    return reinterpret_cast<std::uint8_t*>(GetModuleHandleW(L"ff7rebirth_.exe"));
}

using OodleDecompress = std::int64_t(*)(const void*, std::int64_t, void*, std::int64_t,
                                        int, int, int, void*, std::int64_t,
                                        void*, void*, void*, std::int64_t, int);

using mesh_compatibility::Target;

template<class Function, std::size_t N>
Function CheckedFunction(std::uintptr_t entry, const std::array<std::uint8_t, N>& signature) {
    const auto* image = RebirthImage();
    if (!image || !entry) {
        return nullptr;
    }
    const auto* address = reinterpret_cast<const std::uint8_t*>(entry);
    MEMORY_BASIC_INFORMATION region{};
    if (!VirtualQuery(address, &region, sizeof(region)) || region.AllocationBase != image ||
        region.State != MEM_COMMIT || region.Protect != PAGE_EXECUTE_READ ||
        address + signature.size() > static_cast<const std::uint8_t*>(region.BaseAddress) + region.RegionSize ||
        std::memcmp(address, signature.data(), signature.size()) != 0) {
        return nullptr;
    }
    return reinterpret_cast<Function>(address);
}

constexpr std::array<std::uint8_t, 32> kOodlePrologue = {
        0x3e, 0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54,
        0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81,
        0xec, 0xf8, 0x00, 0x00, 0x00, 0x48, 0x8d, 0x6c,
        0x24, 0x60, 0x48, 0xc7, 0x45, 0x40, 0xfe, 0xff,
};

OodleDecompress FindNamedOodleDecoder() {
    const auto* image = RebirthImage();
    if (!image) return nullptr;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    const auto* pe = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    const auto* sections = IMAGE_FIRST_SECTION(pe);
    const IMAGE_SECTION_HEADER* code = nullptr;
    const IMAGE_SECTION_HEADER* readOnly = nullptr;
    for (unsigned i = 0; i < pe->FileHeader.NumberOfSections; ++i) {
        if (std::memcmp(sections[i].Name, ".text\0", 6) == 0) code = &sections[i];
        if (std::memcmp(sections[i].Name, ".rdata\0", 7) == 0) readOnly = &sections[i];
    }
    if (!code || !readOnly) return nullptr;

    constexpr char name[] = "oo2::OodleLZ_Decompress";
    // The decoder passes its own name to Oodle's profiling callback. Match
    // that reference at a verified function entry in the PE exception table.
    constexpr std::size_t nameInstruction = 0x87;
    constexpr std::uint8_t loadName[] = {0x48, 0x8D, 0x0D};
    constexpr std::size_t nextInstruction = nameInstruction + sizeof(loadName) + sizeof(std::int32_t);
    const auto& exception = pe->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    const auto* functions = reinterpret_cast<const RUNTIME_FUNCTION*>(image + exception.VirtualAddress);
    const auto codeEnd = static_cast<std::size_t>(code->VirtualAddress) + code->Misc.VirtualSize;
    const auto dataEnd = static_cast<std::size_t>(readOnly->VirtualAddress) + readOnly->Misc.VirtualSize;
    OodleDecompress resolved = nullptr;
    for (std::size_t i = 0; i < exception.Size / sizeof(*functions); ++i) {
        const auto& entry = functions[i];
        const auto rva = static_cast<std::size_t>(entry.BeginAddress);
        if (rva < code->VirtualAddress || rva + nextInstruction > codeEnd ||
            rva + nextInstruction > entry.EndAddress) continue;
        if (std::memcmp(image + rva, kOodlePrologue.data(), kOodlePrologue.size()) != 0 ||
            std::memcmp(image + rva + nameInstruction, loadName, sizeof(loadName)) != 0) continue;
        std::int32_t displacement;
        std::memcpy(&displacement, image + rva + nameInstruction + sizeof(loadName), sizeof(displacement));
        const auto label = rva + nextInstruction + displacement;
        if (label < readOnly->VirtualAddress || label >= dataEnd || dataEnd - label < sizeof(name) ||
            std::memcmp(image + label, name, sizeof(name)) != 0) continue;
        const auto candidate = CheckedFunction<OodleDecompress>(
            reinterpret_cast<std::uintptr_t>(image + rva), kOodlePrologue);
        if (!candidate) continue;
        if (resolved && resolved != candidate) return nullptr;
        resolved = candidate;
    }
    return resolved;
}

OodleDecompress ResolveOodleDecoder() {
    static const auto decoder = [] {
        if (const auto named = FindNamedOodleDecoder()) return named;
        return CheckedFunction<OodleDecompress>(FindBinding(Binding::oodleDecompress), kOodlePrologue);
    }();
    return decoder;
}

bool Decode(const std::string& method, const mod_containers::Bytes& source,
            mod_containers::Bytes& destination) {
    if (method == "zlib") {
        using Uncompress = int(*)(void*, std::uint32_t*, const void*, std::uint32_t);
        static const auto uncompress = [] {
            auto entry = FindBinding(Binding::zlibUncompress);
            if (!entry) {
                entry = rebirth_addr::scan(
                    "56 57 53 48 81 EC 80 00 00 00 48 89 D6 48 8B 05 ?? ?? ?? ??"
                    " 48 31 E0 48 89 44 24 78 4C 89 44 24 20 44 89 4C 24 28"
                    " 48 89 4C 24 30 8B 02 89 44 24 38 0F 57 C0 0F 11 44 24 50 48 8D 15"
                ).address;
            }
            return reinterpret_cast<Uncompress>(entry);
        }();
        if (!uncompress) {
            return false;
        }
        auto size = static_cast<std::uint32_t>(destination.size());
        return uncompress(destination.data(), &size, source.data(),
                          static_cast<std::uint32_t>(source.size())) == 0 &&
               size == destination.size();
    }
    const auto decompress = ResolveOodleDecoder();
    if (!decompress || method != "oodle") {
        return false;
    }
    // Unreal writes some incompressible blocks with an Oodle copy flag and
    // two-byte header. Oodle handles these blocks as well as compressed ones.
    return decompress(source.data(), source.size(), destination.data(), destination.size(),
                      1, 1, 0, nullptr, 0, nullptr, nullptr, nullptr, 0, 3) ==
           static_cast<std::int64_t>(destination.size());
}

struct BorrowedString {
    const wchar_t* data;
    int count;
    int capacity;

    explicit BorrowedString(const std::wstring& value)
        : data(value.c_str()), count(static_cast<int>(value.size()) + 1), capacity(count) {}
};

template<class T>
T Native(Binding binding) {
    return reinterpret_cast<T>(RequireBinding(binding));
}

template<class T>
T Field(const void* object, std::size_t offset) {
    return *reinterpret_cast<const T*>(static_cast<const std::uint8_t*>(object) + offset);
}

bool ValidPluginName(const std::wstring& plugin) {
    return plugin.size() <= 128 && std::all_of(plugin.begin(), plugin.end(), [](wchar_t c) {
        return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
               (c >= L'0' && c <= L'9') || c == L'_';
    });
}

void* FindPakPlatformFile() {
    auto* platform = *Native<void**>(Binding::platformFileManager);
    while (platform) {
        const auto* vtable = Field<void**>(platform, 0);
        constexpr auto nameIndex = steam105::platformFileGetNameSlot / sizeof(void*);
        constexpr auto lowerIndex = steam105::platformFileGetLowerLevelSlot / sizeof(void*);
        const auto getName = reinterpret_cast<const wchar_t*(*)(void*)>(vtable[nameIndex]);
        const auto getLowerLevel = reinterpret_cast<void*(*)(void*)>(vtable[lowerIndex]);
        const auto* name = getName(platform);
        if (name && CompareStringOrdinal(name, -1, L"PakFile", -1, TRUE) == CSTR_EQUAL) return platform;
        platform = getLowerLevel(platform);
    }
    return nullptr;
}

MountPakFunction originalMountPak105{};
LoadObjectFunction loadObject105{};
constexpr std::array<std::uint8_t, 23> kLoaderPrologue = {
    0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41,
    0x57, 0x48, 0x8d, 0x6c, 0x24, 0x88, 0xb8, 0x78, 0x01, 0x00, 0x00,
};

std::wstring Wide(const std::string& text) {
    if (text.empty() || text.size() > INT_MAX || text.find('\0') != text.npos) {
        return {};
    }
    const auto length = static_cast<int>(text.size());
    const auto count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length,
                                           nullptr, 0);
    if (!count) {
        return {};
    }
    std::wstring result(count, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length, result.data(), count);
    return result;
}

} // namespace

mod_containers::Report Inspect(const std::filesystem::path& tocPath,
                               const mod_containers::ConversionOutput& beginConversion, Target target,
                               std::string_view rigRecipe) {
    if (!ResolveOodleDecoder()) {
        throw std::runtime_error("Rebirth's built-in Oodle decoder is unavailable for this version");
    }
    return mod_containers::Prepare(tocPath, beginConversion, Decode, target, rigRecipe);
}

ImportedContainer ReadCatalog(const std::filesystem::path& tocPath, const mod_containers::Report& report) {
    ImportedContainer imported{
        report.convertedMeshes ? report.outputDirectory / tocPath.filename() : tocPath,
        report.convertedMeshes, {}, {},
    };
    for (const auto& package : report.characterRegistrations) {
        auto registrations = dresscode_catalog::Read(package);
        imported.outfits.insert(imported.outfits.end(), std::make_move_iterator(registrations.outfits.begin()),
                                std::make_move_iterator(registrations.outfits.end()));
        imported.weapons.insert(imported.weapons.end(), std::make_move_iterator(registrations.weapons.begin()),
                                std::make_move_iterator(registrations.weapons.end()));
    }
    if (!imported.outfits.empty() && !report.wardrobePackages.empty()) {
        auto wardrobe = std::make_shared<dresscode_catalog::Wardrobe>();
        for (const auto& package : report.wardrobePackages) {
            dresscode_catalog::ReadWardrobe(package, *wardrobe);
        }
        for (auto& outfit : imported.outfits) {
            if (outfit.modName.empty()) outfit.modName = wardrobe->modName;
        }
        const bool palette = !wardrobe->colorKey.empty() && !wardrobe->colorSlot.empty() &&
            wardrobe->colors.size() >= 2;
        if (!wardrobe->settings.empty() && !wardrobe->controller.empty() &&
            (!wardrobe->slots.empty() || palette)) {
            for (auto& outfit : imported.outfits) {
                // Actor variants can reference a whitelisted mesh by a different
                // asset name. Check their resolved mesh before exposing controls.
                if (!outfit.actorPath.empty() || wardrobe->TargetsMesh(outfit.meshPath)) outfit.wardrobe = wardrobe;
            }
        }
    }
    return imported;
}

mod_containers::Report PrepareStockFitRebirth105(
    const std::filesystem::path& tocPath, const std::filesystem::path& recipe,
    const std::filesystem::path& outputDirectory, std::string_view rigRecipe, const startup::FreshHash& fresh) {
    return mod_containers::PrepareStockFit(tocPath, recipe, outputDirectory, Decode, rigRecipe, fresh);
}

std::vector<mod_containers::StockOutfit> PrepareAutomaticStockFitRebirth105(
    const std::filesystem::path& tocPath, const std::filesystem::path& outputDirectory,
    std::wstring_view plugin, bool& recognized) {
    return mod_containers::PrepareAutomaticStockFit(tocPath, outputDirectory, plugin, Decode, recognized);
}

bool PackageSystemReadyRebirth105() {
    return originalMountPak105 && ResolveOodleDecoder() && *Native<void**>(Binding::skeletalMeshClassPointer) &&
           *Native<void**>(Binding::pluginManagerReady) && FindPakPlatformFile();
}

void BindNativePackageFunctionsRebirth105(MountPakFunction mount, LoadObjectFunction load) {
    originalMountPak105 = mount;
    loadObject105 = CheckedFunction<LoadObjectFunction>(reinterpret_cast<std::uintptr_t>(load), kLoaderPrologue);
}

bool MountPakRebirth105(void* platform, const wchar_t* pak, unsigned priority,
                        const wchar_t* mountPoint, bool useIoStore) {
    return originalMountPak105 && originalMountPak105(platform, pak, priority, mountPoint, useIoStore);
}

bool MountRebirth105(const ImportedContainer& imported, const std::wstring& plugin) {
    if (!ResolveOodleDecoder() || !ValidPluginName(plugin)) {
        return false;
    }
    const auto* manager = Native<const void*>(Binding::contentMountManager);
    auto* registerRoot = Field<void*>(manager, 0xb8);
    if (!plugin.empty() && (!registerRoot || !Field<int>(manager, 0xc0))) {
        return false;
    }
    auto* pakFile = FindPakPlatformFile();
    if (!pakFile) {
        return false;
    }
    auto pakPath = std::filesystem::absolute(imported.tocPath);
    pakPath.replace_extension(L".pak");
    if (!MountPakRebirth105(pakFile, pakPath.generic_wstring().c_str(), 9, nullptr, true)) {
        return false;
    }
    if (!plugin.empty()) {
        const auto root = L"/" + plugin + L"/";
        const auto content = L"../../../End/Mods/" + plugin + L"/Content/";
        const BorrowedString virtualRoot(root), contentRoot(content);
        using Register = void(*)(void*, const BorrowedString*, const BorrowedString*);
        const auto delegate = Field<void*>(registerRoot, 0);
        Field<Register>(delegate, 0x48)(registerRoot, &virtualRoot, &contentRoot);
    }
    return true;
}

static LoadObjectFunction ObjectLoader(Target target) {
    return target == Target::Rebirth104
        ? CheckedFunction<LoadObjectFunction>(FindBinding(Binding::loadGameObject), kLoaderPrologue)
        : loadObject105;
}

void* LoadNativeClass(const wchar_t* path, Target target) {
    const auto load = ObjectLoader(target);
    auto* meshClass = *Native<void**>(Binding::skeletalMeshClassPointer);
    auto* type = meshClass ? Field<void*>(meshClass, 0x10) : nullptr;
    return load && type ? load(type, nullptr, path, nullptr, 0, nullptr, true, nullptr) : nullptr;
}

static void* LoadAppearanceAsset(const std::string& assetPath, bool actor, Target target) {
    const auto load = ObjectLoader(target);
    if (!load || !ResolveOodleDecoder()) {
        return nullptr;
    }
    auto* meshClass = *Native<void**>(Binding::skeletalMeshClassPointer);
    if (!meshClass) {
        return nullptr;
    }
    auto path = Wide(assetPath);
    if (path.empty() || path.front() != L'/' || path.find(L'.') == path.npos) {
        return nullptr;
    }
    if (actor && (path.size() < 2 || path.compare(path.size() - 2, 2, L"_C") != 0)) {
        path += L"_C";
    }
    auto* type = actor ? Field<void*>(meshClass, 0x10) : meshClass;
    return type ? load(type, nullptr, path.c_str(), nullptr, 0, nullptr, true, nullptr) : nullptr;
}

void* LoadRebirth105(const dresscode_catalog::Outfit& outfit) {
    return LoadAppearanceAsset(outfit.AppearanceAsset(), !outfit.actorPath.empty(), Target::Rebirth105);
}

void* LoadMesh(const std::string& path, Target target) {
    return LoadAppearanceAsset(path, false, target);
}

mesh_compatibility::SkinWeights SongstressWeights(std::string_view spec, int accessorySection, float tiaraHeight) {
    wchar_t executable[MAX_PATH]{};
    const auto length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
    if (!length || length >= MAX_PATH) return {};
    const auto end = std::filesystem::path(executable).parent_path().parent_path().parent_path();
    return mod_containers::SongstressWeights(end / L"Content/Paks/pakchunk10-WindowsNoEditor.utoc",
                                            spec, accessorySection, tiaraHeight, Decode);
}

Appearance LoadAppearanceRebirth105(const dresscode_catalog::Outfit& outfit) {
    return LoadAppearance(outfit, Target::Rebirth105);
}

Appearance LoadAppearance(const dresscode_catalog::Outfit& outfit, Target target) {
    auto* asset = LoadAppearanceAsset(outfit.AppearanceAsset(), !outfit.actorPath.empty(), target);
    if (outfit.actorPath.empty()) {
        return {asset, nullptr};
    }
    // Dresscode actor Blueprints can use EndPlayerCharacter purely as a
    // container for their body and EndMaterialPack. Read its default object
    // and keep the game character's own actor class and animation Blueprint.
    std::uint64_t playerClassName = 0;
    Native<void(*)(std::uint64_t*, const char*, int)>(Binding::constructName)(&playerClassName, "EndPlayerCharacter", 1);
    auto* base = asset;
    while (base && Field<std::uint64_t>(base, 0x18) != playerClassName) {
        base = Field<void*>(base, 0x40);
    }
    if (!base) {
        return {LoadAppearanceAsset(outfit.meshPath, false, target), nullptr};
    }
    const auto* defaults = Field<void*>(asset, 0x118);
    const auto* component = defaults ? Field<void*>(defaults, 0x288) : nullptr;
    if (auto* mesh = component ? Field<void*>(component, target == Target::Rebirth104 ? 0x518 : 0x508) : nullptr) {
        return {mesh, Field<void*>(defaults, target == Target::Rebirth104 ? 0x1300 : 0x1320)};
    }
    return {LoadAppearanceAsset(outfit.meshPath, false, target), nullptr};
}

} // namespace custom_model_import
