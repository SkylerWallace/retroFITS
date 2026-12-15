#pragma once

#include "DresscodeCatalog.h"
#include "MeshCompatibility.h"
#include "ModContainers.h"

#include <cstddef>
#include <filesystem>
#include <string_view>
#include <vector>

namespace custom_model_import {

struct ImportedContainer {
    std::filesystem::path tocPath;
    std::size_t convertedMeshes;
    std::vector<dresscode_catalog::Outfit> outfits;
    std::vector<dresscode_catalog::Weapon> weapons;
};

// Call after Rebirth has initialized, outside of DllMain. This prepares a
// container for the game loader and leaves the input files untouched.
// The target must be the running Steam build. Mounting is a separate step.
mod_containers::Report Inspect(const std::filesystem::path& tocPath,
                               const mod_containers::ConversionOutput& beginConversion,
                               mesh_compatibility::Target target, std::string_view rigRecipe = {});
ImportedContainer ReadCatalog(const std::filesystem::path& tocPath, const mod_containers::Report& report);
mod_containers::Report PrepareStockFitRebirth105(
    const std::filesystem::path& tocPath, const std::filesystem::path& recipe,
    const std::filesystem::path& outputDirectory, std::string_view rigRecipe, const startup::FreshHash& fresh);
std::vector<mod_containers::StockOutfit> PrepareAutomaticStockFitRebirth105(
    const std::filesystem::path& tocPath, const std::filesystem::path& outputDirectory,
    std::wstring_view plugin, bool& recognized);

// Call on Rebirth's game thread after its package system has initialized.
// Pass the descriptor filename stem for a Dresscode content plugin. An empty
// name mounts a stock replacement, which uses the game's existing roots.
bool PackageSystemReadyRebirth105();
bool MountRebirth105(const ImportedContainer& imported, const std::wstring& plugin);
using MountPakFunction = bool(*)(void*, const wchar_t*, unsigned, const wchar_t*, bool);
using LoadObjectFunction = void*(*)(void*, void*, const wchar_t*, const wchar_t*, unsigned,
                                   void*, bool, void*);
void BindNativePackageFunctionsRebirth105(MountPakFunction mount, LoadObjectFunction load);
bool MountPakRebirth105(void* platform, const wchar_t* pak, unsigned priority,
                        const wchar_t* mountPoint, bool useIoStore);
void* LoadRebirth105(const dresscode_catalog::Outfit& outfit);
void* LoadMesh(const std::string& path, mesh_compatibility::Target target);
mesh_compatibility::SkinWeights SongstressWeights(std::string_view spec, int accessorySection, float tiaraHeight);
void* LoadNativeClass(const wchar_t* path, mesh_compatibility::Target target);

struct Appearance {
    void* mesh = nullptr;
    void* materialPack = nullptr;
};

Appearance LoadAppearanceRebirth105(const dresscode_catalog::Outfit& outfit);
// Call from the game thread after the plugin has mounted and the class exists.
Appearance LoadAppearance(const dresscode_catalog::Outfit& outfit,
                          mesh_compatibility::Target target);

}
