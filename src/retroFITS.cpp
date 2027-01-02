#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "RebirthAddresses.h"
#include "third_party/rebirth_addr/rebirth_addr.h"
#include <windows.h>
#include <Xinput.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#include "third_party/reFramework/DualMode.h"
#define RF_FITS_CLIENT
#include "third_party/reFramework/RetroFitsPair.h"
#include "FitsOptions.h"
#include <functional>
#include <atomic>
#include <deque>
#include <memory>
#include "CustomModelImport.h"
#include "ModContainers.h"
#include "ModularNativeBindings.h"
#include "NativePortrait.h"
#include "NativeRegistrations.h"
#include "OptionalBindings.h"
#include "OutfitEffects.h"
#include "FitElemental.h"
#include "OutfitEditor.h"
#include "OutfitRefresh.h"
#include "Loveless.h"
#include "OutfitCache.h"
#include "CacheWarmup.h"
#include "CacheMaintenance.h"
#include "CacheLocation.h"
#include "Startup.h"
#include <unordered_set>
#include "OutfitAppearance.h"
#include "OutfitTicker.h"
#include "ChangingRoom.h"
#include "PlayerRoster.h"
#include "MateriaCatalog.h"
#include "ShopOwnership.h"
#include "Version.h"
#include "WeaponInventory.h"
#include "WeaponAppearances.h"
#include "UnrealCall.h"

#include <cstdio>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

using namespace rebirth_addresses;

constexpr int kWeapon = 0;
constexpr int kArmor = 1;
constexpr int kAccessories = 2;
constexpr int kOutfits = 3;
constexpr wchar_t kLogName[] = L"retroFITS.log";
constexpr wchar_t kLabel[] = L"FITS";
constexpr wchar_t kChooseOutfit[] = L"FITS\n\nChoose an outfit.";
constexpr wchar_t kNoOutfits[] = L"FITS\n\nNo alternate outfits are available for this character.";
constexpr wchar_t kOkay[] = L"OK";
constexpr wchar_t kCancel[] = L"Cancel";
constexpr wchar_t kDefaultOutfit[] = L"Default Outfit";

std::byte* game;

bool legacyRuntime = false;

// The host context is borrowed only during startup. Keep just the
// process-lifetime service entry points that the running game needs.
bool hosted{}, equipmentConnected{};
int (*connectEquipment)(const RF_FitsPair*){};
int (*layoutRoom)(const RF_RoomRect*,const RF_RoomRect*,float,RF_RoomLayout*){};
bool FrameworkOwnsLayout() { return hosted; }

// UE4 FString and TArray are borrowed for calls that copy their input.
template<class T>
struct GameArray {
    const T* data;
    int count;
    int capacity;
};
static_assert(sizeof(GameArray<wchar_t>) == 16);

template<std::size_t N>
constexpr GameArray<wchar_t> GameText(const wchar_t (&text)[N]) {
    return {text, static_cast<int>(N), static_cast<int>(N)};
}

template<class T>
T ImageAt(std::size_t rva) {
    return reinterpret_cast<T>(game + rva);
}

template<class T>
T At(Binding binding) {
    return reinterpret_cast<T>(RequireBinding(binding));
}

using ObjectSetter = void(*)(void*, void*);

using native_registration::ImageSection;

native_registration::Image NativeImage() {
    const auto* pe = ImageAt<const IMAGE_NT_HEADERS64*>(ImageAt<const IMAGE_DOS_HEADER*>(0)->e_lfanew);
    auto* header = IMAGE_FIRST_SECTION(pe);
    ImageSection code, readOnly;
    for (unsigned i = 0; i < pe->FileHeader.NumberOfSections; ++i, ++header) {
        const ImageSection section{ImageAt<std::uintptr_t>(header->VirtualAddress), header->Misc.VirtualSize};
        if (std::memcmp(header->Name, ".text\0", 6) == 0) code = section;
        if (std::memcmp(header->Name, ".rdata\0", 7) == 0) readOnly = section;
    }
    return {code, readOnly};
}

template<class Match>
std::uintptr_t FindRegisteredNative(std::string_view name, std::size_t wrapperSize, Match match) {
    return native_registration::LookupPass::Find(NativeImage(), name, wrapperSize, match);
}

ObjectSetter MaterialPackSetter() {
    constexpr std::uint8_t arguments[] = {
        0x48, 0x39, 0x7b, 0x20, 0x48, 0x8b, 0xce, 0x48, 0x8b, 0x54, 0x24, 0x38,
        0x40, 0x0f, 0x95, 0xc7, 0x48, 0x01, 0x7b, 0x20, 0xe8,
    };
    constexpr std::uint8_t epilogue[] = {
        0x48, 0x8b, 0x5c, 0x24, 0x30, 0x48, 0x8b, 0x74, 0x24, 0x40,
        0x48, 0x83, 0xc4, 0x20, 0x5f, 0xc3,
    };
    constexpr std::size_t argumentOffset = 0x5f;
    constexpr auto displacementOffset = argumentOffset + sizeof(arguments);
    constexpr auto next = displacementOffset + sizeof(std::int32_t);

    static const auto setter = FindRegisteredNative("SetMaterialPack", next + sizeof(epilogue),
        [&](std::uintptr_t wrapper, const ImageSection& code, const ImageSection&) -> std::uintptr_t {
        const auto* instructions = reinterpret_cast<const std::uint8_t*>(wrapper);
        if (std::memcmp(instructions + argumentOffset, arguments, sizeof(arguments)) != 0 ||
            std::memcmp(instructions + next, epilogue, sizeof(epilogue)) != 0) return 0;
        std::int32_t displacement;
        std::memcpy(&displacement, instructions + displacementOffset, sizeof(displacement));
        const auto target = wrapper + next + displacement;
        return code.Contains(target, 1) ? target : 0;
    });
    return reinterpret_cast<ObjectSetter>(setter);
}

std::size_t SkeletalMeshSetterSlot() {
    // The wrapper supplies a mesh pointer and a reinitialize-pose flag before
    // dispatching through the component's vtable. The slot varies by build.
    constexpr std::uint8_t arguments[] = {
        0x39, 0x7c, 0x24, 0x30, 0x48, 0x8b, 0xce, 0x48, 0x8b, 0x54, 0x24, 0x38,
        0x41, 0x0f, 0x95, 0xc0, 0x48, 0x39, 0x7b, 0x20, 0x40, 0x0f, 0x95, 0xc7,
        0x48, 0x01, 0x7b, 0x20, 0x48, 0x8b, 0x06, 0xff, 0x90,
    };
    constexpr std::uint8_t epilogue[] = {
        0x48, 0x8b, 0x5c, 0x24, 0x40, 0x48, 0x8b, 0x74, 0x24, 0x48,
        0x48, 0x83, 0xc4, 0x20, 0x5f, 0xc3,
    };
    constexpr std::size_t argumentOffset = 0x9d;
    constexpr auto slotOffset = argumentOffset + sizeof(arguments);
    constexpr auto next = slotOffset + sizeof(std::uint32_t);
    static const auto slot = FindRegisteredNative("SetSkeletalMesh", next + sizeof(epilogue),
        [&](std::uintptr_t wrapper, const ImageSection&, const ImageSection&) -> std::uintptr_t {
        const auto* instructions = reinterpret_cast<const std::uint8_t*>(wrapper);
        if (std::memcmp(instructions + argumentOffset, arguments, sizeof(arguments)) != 0 ||
            std::memcmp(instructions + next, epilogue, sizeof(epilogue)) != 0) return 0;
        std::uint32_t displacement;
        std::memcpy(&displacement, instructions + slotOffset, sizeof(displacement));
        return displacement && displacement < 0x2000 && displacement % sizeof(void*) == 0
            ? displacement : 0;
    });
    return slot;
}

template<class T>
T Field(void* object, std::size_t offset) {
    return *reinterpret_cast<T*>(static_cast<std::byte*>(object) + offset);
}

void Log(const char* line) {
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetTempPathW(MAX_PATH, path);
    if (!length || length + ARRAYSIZE(kLogName) > MAX_PATH) {
        return;
    }
    std::memcpy(path + length, kLogName, sizeof(kLogName));
    HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(file, line, static_cast<DWORD>(std::strlen(line)), &written, nullptr);
        CloseHandle(file);
    }
}

// Registration names belong to Unreal's exec wrappers. Resolve the direct
// native call or tail jump after checking the wrapper's argument setup.
struct StatEntrySlot {
    int index;
    std::byte* entry;
};

struct NativeBranch {
    std::size_t offset{};
    std::array<std::uint8_t, 13> prefix{};
    std::array<std::uint8_t, 3> suffix{};
    std::size_t instructionSize{5};
    std::size_t tableOffsetPlusOne{};
};

struct NamedNativeCall {
    const char* name;
    std::size_t branchOffset;
    std::array<std::uint8_t, 13> argumentBytes;
    std::array<std::uint8_t, 3> returnBytes;
    Binding (*fallback)();
    std::size_t calleeOffset;
    std::array<std::uint8_t, 5> calleeBytes;
    std::size_t branchOffset104{};
    std::array<NativeBranch, 11> hops{};
    std::size_t pointerTableOffset{};
    Binding expectedTarget104{};
};

constexpr NamedNativeCall kNamedPlaceMenuActor{
    "K2_SetActorLocationAndRotation", 0x27E,
    {0x44, 0x24, 0x70, 0x89, 0x44, 0x24, 0x78, 0x4C, 0x89, 0x7C, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x9C},
    [] { return Binding::placeMenuActor; },
    0, {},
};

constexpr NamedNativeCall kNamedRemoveMenuActor{
    "DestroyActorBP", 0x70,
    {0x8B, 0x4C, 0x24, 0x38, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::removeMenuActor; },
    0, {},
};

constexpr NamedNativeCall kNamedRequestFieldUpdate{
    "StartPlayerStream", 0x67,
    {0x8A, 0x4C, 0x24, 0x38, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::requestFieldUpdate; },
    0, {},
};

constexpr NamedNativeCall kNamedGetFieldPlayer{
    "GetPartyLeaderType", 0x1F,
    {0xD8, 0x48, 0x39, 0x42, 0x20, 0x0F, 0x95, 0xC0, 0x48, 0x01, 0x42, 0x20, 0xE8}, {0x88, 0x03, 0x48},
    [] { return Binding::getFieldPlayer; },
    0, {},
};

constexpr NamedNativeCall kNamedRefreshItems{
    "RefreshItems", 0x1E,
    {0x20, 0x0F, 0x95, 0xC0, 0x48, 0x01, 0x42, 0x20, 0x48, 0x83, 0xC4, 0x28, 0xE9}, {},
    [] { return kEquipment.refreshCategories.target; },
    13, {0x48, 0x8B, 0x89, 0xC8, 0x08},
};

constexpr NamedNativeCall kNamedSetItemCount{
    "SetItemCount", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return kEquipment.setItemCount; },
    13, {0x89, 0x91, 0x38, 0x08, 0x00},
};

constexpr NamedNativeCall kNamedSetDesiredCount{
    "SetDesiredCount", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return kEquipment.setVisibleRows; },
    0, {0x48, 0x8B, 0x81, 0xC8, 0x08},
};

constexpr NamedNativeCall kNamedSetVariableItemSize{
    "SetHasVariableSizeItem", 0x74,
    {0x48, 0x39, 0x7B, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return kEquipment.setScrollEnabled; },
    0, {},
};

constexpr NamedNativeCall kNamedSetRenderOpacity{
    "SetRenderOpacity", 0x79,
    {0x10, 0x4C, 0x24, 0x38, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return kEquipment.setWidgetOpacity; },
    0, {},
};

constexpr NamedNativeCall kNamedSetCanvasOffsets{
    "SetOffsets", 0x84,
    {0x8B, 0xCE, 0x48, 0x01, 0x7B, 0x20, 0xC5, 0xF8, 0x11, 0x44, 0x24, 0x30, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::setCanvasOffsets; },
    22, {0x48, 0x8B, 0x49, 0x70, 0x48},
};


constexpr NamedNativeCall kNamedGetWidgetVisibility{
    "GetVisibility", 0x1F,
    {0xD8, 0x48, 0x39, 0x42, 0x20, 0x0F, 0x95, 0xC0, 0x48, 0x01, 0x42, 0x20, 0xE8}, {0x88, 0x03, 0x48},
    [] { return Binding::getWidgetVisibility; },
    0, {},
    0, {}, 0,
    Binding::getWidgetVisibility,
};

constexpr NamedNativeCall kNamedGetListRow{
    "GetChildAt", 0x13F,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::getListRow; },
    1, {0x89, 0x5C, 0x24, 0x10, 0x48}, 0, {}, 0, Binding::getListRow,
};

constexpr NamedNativeCall kNamedSetCanvasLayer{
    "SetZOrder", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::setCanvasLayer; },
    16, {0x48, 0x8B, 0x49, 0x70, 0x48}, 0, {}, 0, Binding::setCanvasLayer,
};

constexpr NamedNativeCall kNamedGetSlateScrollEnd{
    "GetScrollOffsetOfEnd", 0x2B,
    {0x48, 0x8B, 0x89, 0x70, 0x08, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x07, 0xE8}, {0xEB, 0x04, 0xC5},
    [] { return Binding::getSlateScrollEnd; },
    0, {},
    0, {}, 0,
    Binding::getSlateScrollEnd,
};

constexpr NamedNativeCall kNamedSetSlateScrollOffset{
    "SetScrollOffset", 0x85,
    {0xFA, 0x11, 0x8F, 0x68, 0x08, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x05, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::setSlateScrollOffset; },
    0, {},
    0, {}, 0,
    Binding::setSlateScrollOffset,
};

constexpr NamedNativeCall kNamedSetPickerScrollOffset{
    "SetScrollOffset", 0xBF,
    {0x48, 0x39, 0x7B, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::setPickerScrollOffset; },
    0, {}, 0, {}, 0, Binding::setPickerScrollOffset,
};

constexpr NamedNativeCall kNamedSetPickerRowColor{
    "SetColorAndOpacity", 0x7A,
    {0x8B, 0xCE, 0x48, 0x01, 0x7B, 0x20, 0xC5, 0xF9, 0x7F, 0x44, 0x24, 0x30, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::setPickerRowColor; },
    6, {0x89, 0x74, 0x24, 0x18, 0x48}, 0, {}, 0, Binding::setPickerRowColor,
};

constexpr NamedNativeCall kNamedSetPickerLayer{
    "AddToViewportEx", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::setPickerLayer; },
    0, {},
};

constexpr NamedNativeCall kNamedSetBillboardSoftImage{
    "SetImagePath", 0x117,
    {0x48, 0x8B, 0xD0, 0x44, 0x8A, 0xCB, 0x44, 0x8A, 0xC6, 0x49, 0x8B, 0xCE, 0xE8}, {0x48, 0x8B, 0x4D},
    [] { return Binding::setBillboardSoftImage; },
    0, {},
    0, {}, 0,
    Binding::setBillboardSoftImage,
};

constexpr NamedNativeCall kNamedIsBattleActive{
    "IsInBattle", 0x1F,
    {0xD8, 0x48, 0x39, 0x42, 0x20, 0x0F, 0x95, 0xC0, 0x48, 0x01, 0x42, 0x20, 0xE8}, {0x88, 0x03, 0x48},
    [] { return Binding::isBattleActive; },
    0, {}, 0, {}, 0, Binding::isBattleActive,
};

constexpr NamedNativeCall kNamedTestStoryFlag{
    "IsStoryFlag", 0x5A,
    {0x48, 0x39, 0x7B, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::testStoryFlag; },
    0, {},
    0, {}, 0,
    Binding::testStoryFlag,
};

constexpr NamedNativeCall kNamedCloseMessagePanel{
    "HideMessageWindow", 0xC3,
    {0xE8, 0x8C, 0x7E, 0xCA, 0xFD, 0x84, 0xC0, 0x74, 0x08, 0x48, 0x8B, 0xCB, 0xE8}, {0x48, 0x83, 0xC4},
    [] { return Binding::closeMessagePanel; },
    0, {}, 0, {}, 0, Binding::closeMessagePanel,
};

constexpr NamedNativeCall kNamedSetWidgetPivot{
    "SetRenderTransformPivot", 0x6E,
    {0x8B, 0x54, 0x24, 0x38, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::setWidgetPivot; },
    0, {},
};

constexpr NamedNativeCall kNamedSetupCategory{
    "OnEquipCategorySetupItem", 0xF4,
    {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return kEquipment.setupCategory.target; },
    0, {}, 0x173,
};

constexpr NamedNativeCall kNamedSelectCategory{
    "OnEquipCategorySelectedIndexChanged", 0x8B,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return kEquipment.selectCategory.target; },
    0, {}, 0x137,
};

constexpr NamedNativeCall kNamedPressCategory{
    "OnEquipCategoryPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return kEquipment.pressCategory.target; },
    0, {}, 0x0,
};

constexpr NamedNativeCall kNamedSetupPicker{
    "OnEquipIdListSetupItem", 0x173,
    {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return kEquipment.setupPicker.target; },
    6, {0x08, 0x00, 0x00, 0x48, 0x89}, 0x0,
};

constexpr NamedNativeCall kNamedSelectPicker{
    "OnEquipIdListSelectedIndexChanged", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return kEquipment.selectPicker.target; },
    0, {0x48, 0x89, 0x5C, 0x24, 0x08}, 0x0,
};

constexpr NamedNativeCall kNamedPressPicker{
    "OnEquipIdListPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return kEquipment.pressPicker.target; },
    0, {0x48, 0x89, 0x5C, 0x24, 0x10}, 0x0,
};

constexpr NamedNativeCall kNamedSetupStatusRow{
    "OnStatusListSetupItem", 0xF4,
    {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::setupStatusRow; },
    15, {0x89, 0x74, 0x24, 0x18, 0x48}, 0x173,
};

constexpr NamedNativeCall kNamedSetupExpandedStatusRow{
    "OnAdditionalStatusListSetupItem", 0x173,
    {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::setupExpandedStatusRow; },
    0, {}, 0x0,
};

constexpr NamedNativeCall kNamedOpenNewGameOptions{
    "OnNewGame", 0x1E,
    {0x20, 0x0F, 0x95, 0xC0, 0x48, 0x01, 0x42, 0x20, 0x48, 0x83, 0xC4, 0x28, 0xE9}, {0xCC, 0xB8, 0x28},
    [] { return Binding::openNewGameOptions; },
    0, {}, 0x0,
};

constexpr NamedNativeCall kNamedBuildChangingRoom{
    "OnScrollBoxMemberPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::buildChangingRoom; },
    0, {}, 0x0,
    {},
    0,
    Binding::buildChangingRoom,
};

constexpr NamedNativeCall kNamedSetupChangingRoomRow{
    "OnScrollBoxClothesSetupItem", 0x173,
    {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::setupChangingRoomRow; },
    0, {}, 0x0,
    {},
    0,
    Binding::setupChangingRoomRow,
};

constexpr NamedNativeCall kNamedHighlightChangingRoomRow{
    "OnScrollBoxClothesSelectedIndexChanged", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::highlightChangingRoomRow; },
    0, {}, 0x0,
    {},
    0,
    Binding::highlightChangingRoomRow,
};

constexpr NamedNativeCall kNamedPressChangingRoomOutfit{
    "OnScrollBoxClothesPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::pressChangingRoomOutfit; },
    0, {}, 0x0,
    {},
    0,
    Binding::pressChangingRoomOutfit,
};

constexpr NamedNativeCall kNamedMakeSoftObjectPath{
    "MakeSoftObjectPath", 0x8C,
    {0x48, 0x8D, 0x4C, 0x24, 0x58, 0x0F, 0x95, 0xC0, 0x48, 0x01, 0x43, 0x20, 0xE8}, {0x83, 0x7C, 0x24},
    [] { return Binding::makeSoftObjectPath; },
    0, {}, 0x0,
};

constexpr NamedNativeCall kNamedGetPartyActor{
    "GetPlayerActor", 0xB2,
    {0x8A, 0x4C, 0x24, 0x40, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::getPartyActor; },
    0, {}, 0, {}, 0, Binding::getPartyActor,
};

constexpr NamedNativeCall kNamedCreateWidgetInWorld{
    "Create", 0x1E9,
    {0xEB, 0x22, 0x4C, 0x8B, 0x45, 0xE0, 0x48, 0x8B, 0xD7, 0x48, 0x8B, 0xC8, 0xE8}, {0x48, 0x8B, 0xD8},
    [] { return Binding::createWidgetInWorld; },
    0, {},
    0, {}, 0,
    Binding::createWidgetInWorld,
};

constexpr NamedNativeCall kNamedCreateWidgetObject{
    "SpawnObject", 0x159,
    {0x4C, 0x8B, 0xC7, 0x48, 0x8B, 0xCE, 0x48, 0x1B, 0xD2, 0x48, 0x23, 0xD3, 0xE8}, {0x48, 0x8B, 0xF8},
    [] { return Binding::createWidgetObject; },
    0, {},
    0, {}, 0,
    Binding::createWidgetObject,
};

constexpr NamedNativeCall kNamedFindChangingRoomBillboard{
    "OnCellCleanup", 0x77,
    {0x74, 0x42, 0x48, 0x8D, 0x15, 0x5C, 0x33, 0x70, 0x07, 0x48, 0x8B, 0xCB, 0xE8}, {0x48, 0x85, 0xC0},
    [] { return Binding::findChangingRoomBillboard; },
    0, {}, 0, {}, 0,
    Binding::findChangingRoomBillboard,
};
static_assert(kNamedFindChangingRoomBillboard.expectedTarget104 == Binding::findChangingRoomBillboard);

constexpr NamedNativeCall kNamedGetWorldFromObject{
    "SpawnDecalAttached", 0x287,
    {0x8B, 0x96, 0xA0, 0x00, 0x00, 0x00, 0x41, 0xB8, 0x01, 0x00, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0xD8},
    [] { return Binding::getWorldFromObject; },
    0, {},
    0, {}, 0,
    Binding::getWorldFromObject,
};

constexpr NamedNativeCall kNamedLookupAccessoryEffects{
    "BPGetCurrentEquipment", 0xF5,
    {0x4F, 0x6E, 0x0A, 0x00, 0x48, 0x8B, 0x55, 0xD0, 0x48, 0x8D, 0x4D, 0xD8, 0xE8}, {0x48, 0x8B, 0x4D},
    [] { return Binding::lookupAccessoryEffects; },
    0, {},
};

constexpr NamedNativeCall kNamedLookupAccessoryEffects104{
    "BPGetCurrentEquipment", 0xF5,
    {0x93, 0x66, 0x0A, 0x00, 0x48, 0x8B, 0x55, 0xD0, 0x48, 0x8D, 0x4D, 0xD8, 0xE8}, {0x48, 0x8B, 0x4D},
    [] { return Binding::lookupAccessoryEffects; },
    0, {}, 0, {}, 0, Binding::lookupAccessoryEffects,
};

constexpr NamedNativeCall kNamedReserveShopProductNames{
    "GetDataTableRowNames", 0xF3,
    {0xE8, 0x70, 0x3F, 0x6D, 0xFB, 0xEB, 0x0A, 0x33, 0xD2, 0x48, 0x8B, 0xCF, 0xE8}, {0x48, 0x8B, 0x4D},
    [] { return Binding::reserveShopProductNames; },
    0, {}, 0, {}, 0,
    Binding::reserveShopProductNames,
};
static_assert(kNamedReserveShopProductNames.expectedTarget104 == Binding::reserveShopProductNames);

constexpr NamedNativeCall kNamedShowOptionDialog{
    "ShowMessageWindow", 0x1D9,
    {0x24, 0x20, 0x4C, 0x8D, 0x45, 0xE8, 0x48, 0x8B, 0xD3, 0x48, 0x8B, 0xC8, 0xE8}, {0x48, 0x8D, 0x4D},
    [] { return Binding::showOptionDialog; },
    0, {},
    0, {}, 0,
    Binding::showOptionDialog,
};

constexpr NamedNativeCall kNamedShowRankUpNotice{
    "AddMessageLog_AnyThread", 0x174,
    {0x43, 0x20, 0x8A, 0x45, 0x18, 0x8A, 0x4D, 0xE1, 0x88, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x4D},
    [] { return Binding::showRankUpNotice; },
    0, {},
};

constexpr NamedNativeCall kNamedInvalidateWidget{
    "SetRenderTranslation", 0x77,
    {0x48, 0x01, 0x7B, 0x20, 0xC5, 0xFB, 0x11, 0x86, 0x90, 0x00, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::invalidateWidget; },
    0, {},
};

constexpr NamedNativeCall kNamedFindNamedPanel{
    "OnAreaReportListSetupItem", 0x269,
    {0x24, 0x28, 0x48, 0x8D, 0x15, 0x96, 0xCB, 0x45, 0x05, 0x48, 0x8B, 0xCE, 0xE8}, {0x48, 0x85, 0xC0},
    [] { return Binding::findNamedPanel; },
    0, {}, 0, {}, 0,
    Binding::findNamedPanel,
};
static_assert(kNamedFindNamedPanel.expectedTarget104 == Binding::findNamedPanel);

constexpr NamedNativeCall kNamedSetSlateBrushTint{
    "GetSlateValue", 0x2F,
    {0x20, 0xE8, 0x27, 0xE6, 0xFC, 0xFF, 0x48, 0x8B, 0xD0, 0x48, 0x8B, 0xCB, 0xE8}, {0x48, 0x8D, 0x4C},
    [] { return Binding::setSlateBrushTint; },
    0, {},
    0, {}, 0,
    Binding::setSlateBrushTint,
};

constexpr NamedNativeCall kNamedAssignGameString{
    "SetStringPropertyByName", 0x14A,
    {0x10, 0x48, 0x63, 0x48, 0x4C, 0x48, 0x8D, 0x55, 0xD0, 0x48, 0x03, 0xCF, 0xE8}, {0x48, 0x8B, 0x4D},
    [] { return Binding::assignGameString; },
    0, {},
};

constexpr NamedNativeCall kNamedFindNamedTextWidget{
    "OnAreaReportListSetupItem", 0x243,
    {0x24, 0x28, 0x48, 0x8D, 0x15, 0xDC, 0xCB, 0x45, 0x05, 0x48, 0x8B, 0xCE, 0xE8}, {0x48, 0x85, 0xC0},
    [] { return Binding::findNamedTextWidget; },
    0, {}, 0, {}, 0,
    Binding::findNamedTextWidget,
};
static_assert(kNamedFindNamedTextWidget.expectedTarget104 == Binding::findNamedTextWidget);

constexpr NamedNativeCall kNamedInitializeGameString{
    "MakeLiteralString", 0x7F,
    {0x20, 0x48, 0x8D, 0x4D, 0xF0, 0x0F, 0x95, 0xC0, 0x48, 0x01, 0x43, 0x20, 0xE8}, {0x48, 0x8D, 0x55},
    [] { return Binding::initializeGameString; },
    0, {},
    0, {}, 0,
    Binding::initializeGameString,
};

constexpr NamedNativeCall kNamedPlayWidgetAnimation{
    "PlayAnimationByName", 0x257,
    {0x55, 0x50, 0xC5, 0xFA, 0x11, 0x44, 0x24, 0x28, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x9C},
    [] { return Binding::playWidgetAnimation; },
    0, {},
};

constexpr NamedNativeCall kNamedSetEquipmentManualLabel{
    "SetText", 0x88,
    {0x20, 0xE8, 0x7E, 0x80, 0xBA, 0xFC, 0x48, 0x8B, 0xD0, 0x48, 0x8B, 0xCF, 0xE8}, {0x48, 0x8B, 0x4C},
    [] { return Binding::setEquipmentManualLabel; },
    0, {},
};

constexpr NamedNativeCall kNamedSetLabelText{
    "OnAreaReportListSetupItem", 0x255,
    {0x85, 0xC0, 0x74, 0x12, 0x48, 0x8D, 0x54, 0x24, 0x28, 0x48, 0x8B, 0xC8, 0xE8}, {0x48, 0x8B, 0x7C},
    [] { return Binding::setLabelText; },
    0, {},
    0, {}, 0,
    Binding::setLabelText,
};

constexpr NamedNativeCall kNamedSetSlateBrushResource{
    "SetBrushResourceObject", 0x7F,
    {0x01, 0x00, 0x00, 0x48, 0x39, 0x53, 0x48, 0x74, 0x39, 0x48, 0x8B, 0xCB, 0xE8}, {0x48, 0x8B, 0x8F},
    [] { return Binding::setSlateBrushResource; },
    0, {},
    0, {}, 0,
    Binding::setSlateBrushResource,
};

constexpr NamedNativeCall kNamedConstructName{
    "OnTipListSetupItem", 0x1D1,
    {0x15, 0xA6, 0xEA, 0xED, 0x01, 0x48, 0x8D, 0x0D, 0x5F, 0xCF, 0x5F, 0x05, 0xE8}, {0x48, 0x8D, 0x0D},
    [] { return Binding::constructName; },
    0, {},
};

constexpr NamedNativeCall kNamedNameToString{
    "Conv_NameToString", 0x6E,
    {0x43, 0x20, 0x48, 0x8B, 0x44, 0x24, 0x48, 0x48, 0x89, 0x44, 0x24, 0x58, 0xE8}, {0x48, 0x8D, 0x54},
    [] { return Binding::nameToString; },
    0, {},
};

constexpr NamedNativeCall kNamedSelectIcon{
    "OnAreaReportListSetupItem", 0x28E,
    {0x48, 0x85, 0xC0, 0x74, 0x0C, 0x41, 0x0F, 0xB6, 0xD7, 0x48, 0x8B, 0xC8, 0xE8}, {0x48, 0x85, 0xFF},
    [] { return Binding::selectIcon; },
    0, {},
};

constexpr NamedNativeCall kNamedDestroyString{
    "ActivateReverbEffect", 0x24D,
    {0x48, 0x8B, 0xCF, 0xE8, 0x5F, 0xA0, 0x18, 0xFD, 0x48, 0x8D, 0x4D, 0xF7, 0xE8}, {0x48, 0x85, 0xDB},
    [] { return Binding::destroyString; },
    0, {},
};

constexpr NamedNativeCall kNamedEquipmentFindWidget{
    "OnActionTypeListSetupItem", 0x10E,
    {0x74, 0x65, 0x48, 0x8D, 0x15, 0x9D, 0x01, 0x80, 0x07, 0x48, 0x8B, 0xCB, 0xE8}, {0x48, 0x8B, 0xD8},
    [] { return Binding::equipmentFindWidget; },
    0, {},
};

constexpr NamedNativeCall kNamedGetDialogManager{
    "BPHideBattleTutorialWindow", 0x68,
    {0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0x48, 0x8B, 0x5C, 0x24, 0x38, 0xE8}, {0x48, 0x8B, 0xD3},
    [] { return Binding::getDialogManager; },
    0, {},
    0, {}, 0,
    Binding::getDialogManager,
};

constexpr NamedNativeCall kNamedGrowNativeArray{
    "Add", 0x90,
    {0x89, 0x45, 0x30, 0x3B, 0x45, 0x34, 0x7E, 0x09, 0x48, 0x8D, 0x4D, 0x28, 0xE8}, {0x48, 0x8B, 0x45},
    [] { return legacyRuntime ? Binding::growBattleEffectsArray : Binding::growNativeArray; },
    0, {},
};

constexpr NamedNativeCall kNamedIsObjectOfClass{
    "AddChildToCanvas", 0x138,
    {0xE8, 0x87, 0x56, 0xD9, 0xFC, 0x48, 0x8B, 0x4B, 0x10, 0x48, 0x8B, 0xD0, 0xE8}, {0x84, 0xC0, 0x75},
    [] { return Binding::isObjectOfClass; },
    0, {},
};

constexpr NamedNativeCall kNamedResolveWeakObject{
    "AddSpecialStateEffect", 0x7E,
    {0x43, 0x20, 0x48, 0x8B, 0x44, 0x24, 0x30, 0x48, 0x89, 0x44, 0x24, 0x38, 0xE8}, {0x4C, 0x8B, 0xC8},
    [] { return Binding::resolveWeakObject; },
    0, {},
};

constexpr NamedNativeCall kNamedSetWeakObject{
    "CacheAchievementDescriptions", 0xC8,
    {0xFD, 0xFF, 0x48, 0x8B, 0xD3, 0x48, 0x8B, 0xF8, 0x48, 0x8D, 0x48, 0x50, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::setWeakObject; },
    0, {},
};

constexpr NamedNativeCall kNamedSpawnPartyActor{
    "CreateLevelSequencePlayer", 0x26E,
    {0x00, 0x45, 0x33, 0xC0, 0x48, 0x8B, 0xCE, 0x48, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x49, 0x8B, 0xD7},
    [] { return Binding::spawnPartyActor; },
    0, {},
};

constexpr NamedNativeCall kNamedCollectBattleStartEffects{
    "SetEnableEquipmentSkillFrogAlways", 0xB7,
    {0x01, 0xE8, 0x61, 0x05, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return legacyRuntime ? Binding::battleStartEffectsTarget : Binding::collectBattleStartEffects; },
    0, {}, 0,
    {{
        {0x15C, {0xF3, 0xFD, 0x8A, 0xD3, 0x48, 0x8D, 0x8C, 0x24, 0x80, 0x00, 0x00, 0x00, 0xE8}, {0x33, 0xDB, 0x85}},
    }},
    0,
    Binding::battleStartEffectsTarget,
};

constexpr NamedNativeCall kNamedConstructMateriaRecord{
    "GetMateriaParam", 0x278,
    {0x85, 0xFF, 0x74, 0x4B, 0x48, 0x8B, 0xCF, 0xEB, 0xE1, 0x41, 0x8B, 0xCF, 0xE8}, {0x41, 0x8B, 0xD7},
    [] { return Binding::constructMateriaRecord; },
    0, {}, 0,
    {{
        {0x16, {0xCF, 0x00, 0x48, 0x2B, 0xE0, 0x8B, 0xD9, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xE8}, {0x48, 0x8D, 0x54}},
    }},
};

constexpr NamedNativeCall kNamedCountInventoryItem{
    "OnChapterListSetupItem", 0x173,
    {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::countInventoryItem; },
    0, {}, 0,
    {{
        {0x148, {0x6F, 0x4C, 0x8D, 0x24, 0xC7, 0xEB, 0x1B, 0x48, 0x8B, 0x0F, 0x33, 0xD2, 0xE8}, {0x85, 0xC0, 0x41}},
    }},
    0,
    Binding::countInventoryItem,
};

constexpr NamedNativeCall kNamedFindCostumeVariant{
    "OnScrollBoxClothesPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::findCostumeVariant; },
    0, {}, 0,
    {{
        {0x2F9, {0x7D, 0x23, 0x40, 0x8A, 0xCE, 0x48, 0x89, 0x97, 0x5C, 0x04, 0x00, 0x00, 0xE8}, {0x8B, 0xD0, 0x40}},
    }},
    0,
    Binding::findCostumeVariant,
};

constexpr NamedNativeCall kNamedFindPreviewActor{
    "FindActorFromLevel", 0xEC,
    {0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0x48, 0x8B, 0x4D, 0x38, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::findPreviewActor; },
    0, {}, 0,
    {{
        {0x11, {0xE8, 0x7E, 0xD9, 0x9A, 0xFF, 0x48, 0x2B, 0xE0, 0x48, 0x83, 0xC4, 0x28, 0xE9}, {0xCC, 0xCC, 0xB8}},
    }},
    0,
    Binding::findPreviewActor,
};

constexpr NamedNativeCall kNamedFindPreviewClass{
    "AddAttachEffect", 0x13B,
    {0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0x48, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::findPreviewClass; },
    0, {}, 0,
    {{
        {0x82, {0x8B, 0x0D, 0x9C, 0xF1, 0x85, 0x05, 0x45, 0x33, 0xC0, 0x48, 0x8B, 0xD3, 0xE8}, {0x48, 0x8B, 0xD8}},
    }},
    0,
    Binding::findPreviewClass,
};

constexpr NamedNativeCall kNamedGetCanvasSlotClass{
    "AddChildToCanvas", 0x7B,
    {0x8B, 0x54, 0x24, 0x38, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::getCanvasSlotClass; },
    0, {}, 0,
    {{
        {0x1C, {0x6C, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD8, 0x48, 0x85, 0xC0, 0x74, 0x1E, 0xE8}, {0x48, 0x8B, 0x4B}},
    }},
};

constexpr NamedNativeCall kNamedGetEquippedCostumeSpec{
    "OnScrollBoxMemberPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::getEquippedCostumeSpec; },
    0, {}, 0,
    {{
        {0xA9, {0x04, 0x00, 0x00, 0x7D, 0x11, 0x45, 0x8A, 0xC4, 0x48, 0x8D, 0x4D, 0x67, 0xE8}, {0x48, 0x8B, 0x18}},
    }},
    0, Binding::getEquippedCostumeSpec,
};

constexpr NamedNativeCall kNamedGetFieldWorld{
    "GetGroupIndividualMember", 0x93,
    {0x40, 0x0F, 0x95, 0xC0, 0x48, 0x01, 0x43, 0x20, 0x48, 0x8B, 0x5D, 0x38, 0xE8}, {0x48, 0x85, 0xC0},
    [] { return Binding::getFieldWorld; },
    0, {}, 0,
    {{
        {0xD, {0x28, 0x00, 0x00, 0x00, 0xE8, 0x26, 0x47, 0x8D, 0x01, 0x48, 0x2B, 0xE0, 0xE8}, {0x48, 0x8B, 0xC8}},
    }},
    0,
    Binding::getFieldWorld,
};

constexpr NamedNativeCall kNamedGetGil{
    "OnListItemPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::getGil; },
    0, {}, 0,
    {{
        {0x17A, {0x39, 0xBF, 0xB4, 0x04, 0x00, 0x00, 0x0F, 0x8E, 0x20, 0x01, 0x00, 0x00, 0xE8}, {0x39, 0x87, 0xB4}},
    }},
    0,
    Binding::getGil,
};

constexpr NamedNativeCall kNamedGrowSpellList{
    "GetSpawnedEffect", 0x9A,
    {0x00, 0x33, 0xD2, 0x48, 0xC7, 0x44, 0x24, 0x28, 0x00, 0x00, 0x00, 0x00, 0xE8}, {0x48, 0x63, 0x44},
    [] { return Binding::growSpellList; },
    0, {}, 0,
    {{
        {0xA6, {0x89, 0x34, 0xF0, 0x48, 0x83, 0xC3, 0x08, 0xEB, 0xD6, 0x48, 0x8B, 0xCF, 0xE8}, {0xEB, 0xBA, 0x48}},
    }},
};

constexpr NamedNativeCall kNamedPreviewBaseline{
    "UpdateEquipmentInfo", 0x246,
    {0x44, 0x8A, 0x45, 0xF0, 0x40, 0x0F, 0x95, 0xC6, 0x48, 0x01, 0x73, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::previewBaseline; },
    0, {}, 0,
    {{
        {0x3D, {0x8B, 0xE9, 0x41, 0x8A, 0xD4, 0x48, 0x8D, 0x8D, 0xB0, 0x00, 0x00, 0x00, 0xE8}, {0x8B, 0x85, 0x00}},
    }},
};

constexpr NamedNativeCall kNamedQueueChangingRoomRefresh{
    "OnScrollBoxClothesPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::queueChangingRoomRefresh; },
    0, {}, 0,
    {{
        {0x30D, {0x8A, 0xCE, 0xE8, 0x4C, 0x59, 0x7D, 0x00, 0x33, 0xD2, 0x48, 0x8B, 0xCF, 0xE8}, {0x48, 0x8D, 0x15}},
    }},
    0,
    Binding::queueChangingRoomRefresh,
};

constexpr NamedNativeCall kNamedRefreshCostumeIcon{
    "OnAutoSettingSetupItem", 0xF4,
    {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::refreshCostumeIcon; },
    0, {}, 0,
    {{
        {0x1AE, {0x3B, 0xB5, 0xA4, 0x07, 0x00, 0x00, 0x0F, 0x84, 0x08, 0x01, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x9F}},
    }},
};

constexpr NamedNativeCall kNamedRefreshWidgetBillboard{
    "SetImagePath", 0x117,
    {0x48, 0x8B, 0xD0, 0x44, 0x8A, 0xCB, 0x44, 0x8A, 0xC6, 0x49, 0x8B, 0xCE, 0xE8}, {0x48, 0x8B, 0x4D},
    [] { return Binding::refreshWidgetBillboard; },
    0, {}, 0,
    {{
        {0x1D5, {0x01, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x0F, 0x84, 0x90, 0xFE, 0xFF, 0xFF, 0xE8}, {0xE9, 0x86, 0xFE}},
    }},
    0,
    Binding::refreshWidgetBillboard,
};

constexpr NamedNativeCall kNamedSelectListItem{
    "OnCradDeckListPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::selectListItem; },
    0, {}, 0,
    {{
        {0xD4, {0xC6, 0x44, 0x24, 0x20, 0x00, 0x48, 0x8B, 0x89, 0xF0, 0x03, 0x00, 0x00, 0xE8}, {0xEB, 0x49, 0x48}},
    }},
    0, Binding::selectListItem,
};

constexpr NamedNativeCall kNamedSetCostumeVariant{
    "OnScrollBoxClothesPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::setCostumeVariant; },
    0, {}, 0,
    {{
        {0x303, {0x00, 0x00, 0xE8, 0xEE, 0x6A, 0xFF, 0xFF, 0x8B, 0xD0, 0x40, 0x8A, 0xCE, 0xE8}, {0x33, 0xD2, 0x48}},
    }},
    0, Binding::setCostumeVariant,
};

constexpr NamedNativeCall kNamedSetInputHandled{
    "Handled", 0x36,
    {0x42, 0x20, 0x49, 0x8B, 0xD8, 0x0F, 0x95, 0xC0, 0x48, 0x01, 0x42, 0x20, 0xE8}, {0x48, 0x8B, 0xD0},
    [] { return Binding::setInputHandled; },
    0, {}, 0,
    {{
        {0x2E, {0x8B, 0xD9, 0xE8, 0xA7, 0x12, 0x41, 0xFC, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0xD0}},
    }},
    0, Binding::setInputHandled,
};

constexpr NamedNativeCall kNamedTestChangingRoomOutfit{
    "OnScrollBoxClothesPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::testChangingRoomOutfit; },
    0, {}, 0,
    {{
        {0x6D, {0x80, 0xB9, 0x6F, 0x04, 0x00, 0x00, 0x00, 0x74, 0x10, 0x48, 0x8B, 0xCB, 0xE8}, {0x84, 0xC0, 0x0F}},
    }},
    0,
    Binding::testChangingRoomOutfit,
};

constexpr NamedNativeCall kNamedAddInventoryCurrency{
    "OnPressedItemInternal", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::addInventoryCurrency; },
    0, {}, 0,
    {{
        {0x342, {0x00, 0x00, 0x00, 0x45, 0x8A, 0xC5, 0x48, 0x8B, 0xC8, 0x8B, 0x52, 0x5C, 0xE8}, {0x48, 0x8B, 0x07}},
        {0x334, {0x4C, 0x24, 0x40, 0x8B, 0xD6, 0x49, 0x8B, 0x9E, 0xA0, 0x04, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0xCB}},
    }},
    0, Binding::addInventoryCurrency,
};

constexpr NamedNativeCall kNamedGetCostumeVariant{
    "OnScrollBoxMemberPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::getCostumeVariant; },
    0, {}, 0,
    {{
        {0xA9, {0x04, 0x00, 0x00, 0x7D, 0x11, 0x45, 0x8A, 0xC4, 0x48, 0x8D, 0x4D, 0x67, 0xE8}, {0x48, 0x8B, 0x18}},
        {0x21, {0x48, 0x2B, 0xE0, 0x48, 0x8B, 0xD9, 0x45, 0x8A, 0xC8, 0x41, 0x8A, 0xC8, 0xE8}, {0x41, 0x8A, 0xD1}},
    }},
    0,
    Binding::getCostumeVariant,
};

constexpr NamedNativeCall kNamedLoadGameObject{
    "GetAsset", 0x9F,
    {0x38, 0x48, 0x39, 0x5F, 0x20, 0x0F, 0x95, 0xC3, 0x48, 0x01, 0x5F, 0x20, 0xE8}, {0x48, 0x8D, 0x4D},
    [] { return Binding::loadGameObject; },
    0, {}, 0,
    {{
        {0x78, {0xFD, 0x39, 0x78, 0x08, 0x74, 0x03, 0x48, 0x8B, 0x18, 0x48, 0x8B, 0xD3, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x33, {0x44, 0x24, 0x20, 0x00, 0x00, 0x00, 0x00, 0x4C, 0x8B, 0xC3, 0x33, 0xD2, 0xE8}, {0x48, 0x83, 0xC4}},
    }},
    0, Binding::loadGameObject,
};

constexpr NamedNativeCall kNamedLoadMateriaRecord{
    "GetMateriaParam", 0x278,
    {0x85, 0xFF, 0x74, 0x4B, 0x48, 0x8B, 0xCF, 0xEB, 0xE1, 0x41, 0x8B, 0xCF, 0xE8}, {0x41, 0x8B, 0xD7},
    [] { return Binding::loadMateriaRecord; },
    0, {}, 0,
    {{
        {0x22, {0xE8, 0x21, 0xB1, 0xD3, 0xFF, 0x48, 0x8D, 0x54, 0x24, 0x20, 0x8B, 0xCB, 0xE8}, {0x4C, 0x8B, 0x84}},
        {0x60, {0x38, 0xE8, 0x82, 0x57, 0x39, 0xFF, 0x48, 0x8B, 0xCB, 0x48, 0x8B, 0x10, 0xE8}, {0x8B, 0x57, 0x08}},
    }},
};

constexpr NamedNativeCall kNamedLookupShopCurrency{
    "OnShopSwimAerithCellSetup", 0x173,
    {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::lookupShopCurrency; },
    0, {}, 0,
    {{
        {0x472, {0x8D, 0x4D, 0x40, 0xE8, 0xFE, 0xDE, 0x4A, 0xFD, 0x48, 0x8D, 0x4D, 0x40, 0xE8}, {0x44, 0x8B, 0xC0}},
        {0x15, {0xFE, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0x11, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x44}},
    }},
    0,
    Binding::lookupShopCurrency,
};

constexpr NamedNativeCall kNamedPreviewDestroyRequest{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::previewDestroyRequest; },
    0, {}, 0,
    {{
        {0x8F, {0x8D, 0x60, 0x0B, 0x00, 0x00, 0x4C, 0x89, 0xA5, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x362, {0x86, 0xA4, 0x20, 0x00, 0x00, 0x41, 0x89, 0x85, 0xAC, 0x20, 0x00, 0x00, 0xE8}, {0x48, 0x85, 0xFF}},
    }},
};

constexpr NamedNativeCall kNamedPreviewRecalculate{
    "OnListCompareItem", 0x173,
    {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::previewRecalculate; },
    0, {}, 0,
    {{
        {0x7E8, {0x92, 0x9C, 0x05, 0x00, 0x00, 0x48, 0x8D, 0x8D, 0xC0, 0x23, 0x00, 0x00, 0xE8}, {0x8B, 0x95, 0x64}},
        {0x90, {0x44, 0x89, 0x45, 0x33, 0x44, 0x88, 0x45, 0x37, 0xC6, 0x45, 0xD7, 0x01, 0xE8}, {0x48, 0x8D, 0x4C}},
    }},
};

constexpr NamedNativeCall kNamedRegisterAccessorySource{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::registerAccessorySource; },
    0, {}, 0,
    {{
        {0x72, {0x84, 0x29, 0x01, 0x00, 0x00, 0x48, 0x8D, 0x8D, 0x68, 0x0B, 0x00, 0x00, 0xE8}, {0x4C, 0x8D, 0x25}},
        {0x66C, {0x00, 0x00, 0x48, 0x8B, 0x15, 0x8B, 0x49, 0xDE, 0x07, 0x48, 0x8B, 0xCD, 0xE8}, {0x48, 0x8B, 0x15}},
    }},
    0, Binding::registerAccessorySource,
};

constexpr NamedNativeCall kNamedShowPickupNotice{
    "OnBoxDestroyedCallback", 0x163,
    {0x03, 0x00, 0x00, 0xFF, 0x83, 0x2C, 0x04, 0x00, 0x00, 0x48, 0x8B, 0xCB, 0xE8}, {0x48, 0x3B, 0xBB},
    [] { return Binding::showPickupNotice; },
    0, {}, 0,
    {{
        {0x3A, {0x8D, 0x4C, 0x24, 0x30, 0xE8, 0x9D, 0xA5, 0x5B, 0xFD, 0x48, 0x8B, 0x10, 0xE8}, {0x48, 0x8B, 0xCB}},
        {0x49A, {0x45, 0xA0, 0x40, 0x88, 0x7C, 0x24, 0x28, 0x8A, 0xD3, 0x48, 0x8B, 0xC8, 0xE8}, {0x48, 0x8D, 0x4D}},
    }},
};

constexpr NamedNativeCall kNamedTickMenuPreview{
    "UpdateMenu", 0x6E,
    {0x10, 0x44, 0x24, 0x38, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::tickMenuPreview; },
    0, {}, 0,
    {{
        {0x2D, {0x8B, 0xC8, 0xC5, 0xF8, 0x28, 0x74, 0x24, 0x20, 0x48, 0x83, 0xC4, 0x38, 0xE9}, {0xCC, 0xCC, 0x48}},
        {0x4D, {0xE8, 0xE2, 0xFD, 0xFF, 0xFF, 0x48, 0x8B, 0x8B, 0xE0, 0x00, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x8B}},
    }},
};

constexpr NamedNativeCall kNamedAllocateArmorStat{
    "SetAIActionStatusRecastTime", 0x29F,
    {0xFE, 0xC5, 0xF8, 0x28, 0xD6, 0x48, 0x8D, 0x55, 0xD8, 0x49, 0x8B, 0xCF, 0xE8}, {0x48, 0x8B, 0x4D},
    [] { return Binding::allocateArmorStat; },
    0, {}, 0,
    {{
        {0xF3, {0x4C, 0x8D, 0x44, 0x24, 0x20, 0x48, 0x8B, 0x8D, 0x30, 0x05, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x58, {0x89, 0x44, 0x24, 0x20, 0x48, 0x8D, 0x54, 0x24, 0x58, 0x48, 0x8B, 0xCB, 0xE8}, {0x48, 0x8B, 0x5C}},
        {0x2B, {0xEA, 0x49, 0x8B, 0xF8, 0x48, 0x8D, 0x54, 0x24, 0x30, 0x48, 0x8B, 0xF1, 0xE8}, {0x48, 0x8B, 0x5C}},
    }},
};

constexpr NamedNativeCall kNamedBuildMainMenuSpells{
    "OnLeftMenuSelectedIndexChanged", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return legacyRuntime ? Binding::mainMenuSpellsTarget : Binding::buildMainMenuSpells; },
    0, {}, 0,
    {{
        {0x186, {0x9F, 0xD8, 0x04, 0x00, 0x00, 0x48, 0x89, 0x04, 0xE9, 0x48, 0x8B, 0xCB, 0xE8}, {0x48, 0x8D, 0x54}},
        {0x26, {0x0D, 0x69, 0x94, 0x47, 0x05, 0x48, 0x8B, 0x89, 0x90, 0x04, 0x00, 0x00, 0xE8}, {0x48, 0x83, 0xC4}},
    }},
    0,
    Binding::mainMenuSpellsTarget,
};

constexpr NamedNativeCall kNamedCalculateCharacterStats{
    "OnArmorMateriaPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::calculateCharacterStats; },
    0, {}, 0,
    {{
        {0x258, {0x90, 0x04, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x08, 0x40, 0x8A, 0xD7, 0xE8}, {0x48, 0x8B, 0xCB}},
        {0x2C, {0x12, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x0A, 0x33, 0xD2, 0x48, 0x8B, 0xC8, 0xE8}, {0x8A, 0xD3, 0x48}},
    }},
};

constexpr NamedNativeCall kNamedCloseEquipmentPicker{
    "OnEquipIdListPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return legacyRuntime ? Binding::backEquipmentPicker : Binding::closeEquipmentPicker; },
    0, {}, 0,
    {{
        {0x563, {0x00, 0x00, 0xEB, 0x0D, 0x83, 0xF8, 0x02, 0x75, 0x08, 0x48, 0x8B, 0xCB, 0xE8}, {0x48, 0x8D, 0x4D}},
    }},
    0, Binding::backEquipmentPicker,
};

constexpr NamedNativeCall kNamedFindAccessorySource{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::findAccessorySource; },
    0, {}, 0,
    {{
        {0x8F, {0x8D, 0x60, 0x0B, 0x00, 0x00, 0x4C, 0x89, 0xA5, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x317, {0x4D, 0x28, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x60, 0xE8}, {0x8B, 0x86, 0xA8}},
        {0x3DE, {0x48, 0x8B, 0x15, 0x33, 0x2D, 0x43, 0x08, 0x48, 0x89, 0x44, 0x24, 0x28, 0xE8}, {0x48, 0x83, 0xC3}},
        {0x4C, {0x00, 0x00, 0x00, 0x48, 0x85, 0xD2, 0x0F, 0x84, 0x77, 0x01, 0x00, 0x00, 0xE8}, {0x48, 0x89, 0x45}},
    }},
    0, Binding::findAccessorySource,
};

constexpr NamedNativeCall kNamedFlushOutfitPackageLoads{
    "ClearSkinWeightOverride", 0x155,
    {0x00, 0x48, 0x8D, 0x0C, 0xC8, 0x48, 0x83, 0x79, 0x18, 0x00, 0x74, 0x0D, 0xE8}, {0x48, 0x8B, 0xCF},
    [] { return Binding::flushOutfitPackageLoads; },
    0, {}, 0,
    {{
        {0x22, {0x48, 0x85, 0xC9, 0x74, 0x14, 0xE8, 0xFC, 0x3D, 0x17, 0xFC, 0x33, 0xC9, 0xE8}, {0x48, 0x8B, 0xCB}},
        {0x136, {0xE8, 0x51, 0xA3, 0x3D, 0xFC, 0x33, 0xD2, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xE8}, {0x48, 0x85, 0xDB}},
        {0x19, {0xC4, 0x67, 0x01, 0x48, 0x2B, 0xE0, 0x40, 0x8A, 0xFA, 0x48, 0x8B, 0xD9, 0xE8}, {0x84, 0xC0, 0x74}},
        {0x21, {0x48, 0x8B, 0xD9, 0x40, 0x38, 0x3D, 0xF9, 0x26, 0x17, 0x08, 0x74, 0x26, 0xE8}, {0x48, 0x8B, 0x0B}},
        {0xB0, {0x08, 0x48, 0x8B, 0x51, 0x48, 0x48, 0x8B, 0xC8, 0xFF, 0xD2, 0x33, 0xC9, 0xE8}, {0x48, 0x83, 0xC4}},
        {0xCD, {0x5F, 0x41, 0x5E, 0x5D, 0xC3, 0x44, 0x88, 0x3D, 0x67, 0xA6, 0x16, 0x08, 0xE8}, {0x44, 0x38, 0x3D}},
    }},
};

constexpr NamedNativeCall kNamedGetMenuWorld{
    "OnBeginOverlap", 0x345,
    {0x8B, 0x45, 0x8B, 0x44, 0x88, 0x64, 0x24, 0x28, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x9C},
    [] { return Binding::getMenuWorld; },
    0, {}, 0,
    {{
        {0x2CF, {0x24, 0x50, 0xC5, 0x7B, 0x11, 0x4C, 0x24, 0x50, 0x89, 0x74, 0x24, 0x58, 0xE8}, {0x4D, 0x85, 0xF6}},
        {0x3DF, {0x50, 0x48, 0x8D, 0x8D, 0xC0, 0x00, 0x00, 0x00, 0x48, 0x89, 0x45, 0x40, 0xE8}, {0x8B, 0x08, 0x89}},
        {0x27, {0x48, 0x83, 0xFF, 0x4C, 0x8B, 0xC3, 0x48, 0x8B, 0xD7, 0x48, 0x8B, 0xC8, 0xE8}, {0x48, 0x8B, 0x5C}},
        {0x51, {0xE0, 0x48, 0x85, 0xDB, 0x75, 0x1E, 0x84, 0xC0, 0x74, 0x09, 0x8A, 0xC8, 0xE8}, {0xEB, 0x05, 0xE8}},
    }},
};

constexpr NamedNativeCall kNamedMergeAccessoryEffects{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::mergeAccessoryEffects; },
    0, {}, 0,
    {{
        {0x8F, {0x8D, 0x60, 0x0B, 0x00, 0x00, 0x4C, 0x89, 0xA5, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x317, {0x4D, 0x28, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x60, 0xE8}, {0x8B, 0x86, 0xA8}},
        {0x96A, {0x03, 0x00, 0x00, 0x88, 0x44, 0x24, 0x60, 0x4C, 0x89, 0x64, 0x24, 0x48, 0xE8}, {0xBB, 0x01, 0x00}},
    }},
    0, Binding::mergeAccessoryEffects,
};

constexpr NamedNativeCall kNamedReadSave{
    "OnSaveDataClicked", 0xCD,
    {0x8B, 0x81, 0x00, 0x01, 0x00, 0x00, 0x89, 0x98, 0x44, 0x03, 0x00, 0x00, 0xE8}, {0xC7, 0x87, 0x00},
    [] { return Binding::readSave; },
    0, {}, 0,
    {{
        {0x63, {0x24, 0x20, 0x44, 0x8A, 0xCB, 0x48, 0x8B, 0x89, 0x00, 0x01, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x4C}},
        {0x94, {0x80, 0xBE, 0x90, 0x01, 0x00, 0x00, 0x00, 0x75, 0x0F, 0x49, 0x8B, 0xCE, 0xE8}, {0x41, 0x89, 0x86}},
        {0x50, {0x4C, 0x8D, 0x43, 0x08, 0x49, 0x8B, 0xCA, 0x48, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x0F}},
        {0x229, {0xCF, 0x48, 0xC7, 0x87, 0xB0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x03}},
        {0x16, {0xE1, 0x00, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0xD9, 0x48, 0x83, 0xC1, 0x08, 0xE8}, {0xF0, 0xFF, 0x8B}},
        {0x881, {0x84, 0x08, 0x91, 0x01, 0x00, 0x00, 0x02, 0xEB, 0x37, 0x49, 0x8B, 0xCE, 0xE8}, {0x49, 0x8B, 0x46}},
    }},
};

constexpr NamedNativeCall kNamedRemoveAccessoryEffects{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::removeAccessoryEffects; },
    0, {}, 0,
    {{
        {0x8F, {0x8D, 0x60, 0x0B, 0x00, 0x00, 0x4C, 0x89, 0xA5, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x317, {0x4D, 0x28, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x60, 0xE8}, {0x8B, 0x86, 0xA8}},
        {0x328, {0x43, 0x08, 0x4C, 0x8D, 0xBE, 0x40, 0x20, 0x00, 0x00, 0x49, 0x8B, 0xCF, 0xE8}, {0xE8, 0xD6, 0x0A}},
    }},
    0, Binding::removeAccessoryEffects,
};

constexpr NamedNativeCall kNamedWriteSave{
    "OnSaveDataClicked", 0xCD,
    {0x8B, 0x81, 0x00, 0x01, 0x00, 0x00, 0x89, 0x98, 0x44, 0x03, 0x00, 0x00, 0xE8}, {0xC7, 0x87, 0x00},
    [] { return Binding::writeSave; },
    0, {}, 0,
    {{
        {0x63, {0x24, 0x20, 0x44, 0x8A, 0xCB, 0x48, 0x8B, 0x89, 0x00, 0x01, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x4C}},
        {0x94, {0x80, 0xBE, 0x90, 0x01, 0x00, 0x00, 0x00, 0x75, 0x0F, 0x49, 0x8B, 0xCE, 0xE8}, {0x41, 0x89, 0x86}},
        {0x50, {0x4C, 0x8D, 0x43, 0x08, 0x49, 0x8B, 0xCA, 0x48, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x0F}},
        {0x229, {0xCF, 0x48, 0xC7, 0x87, 0xB0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x03}},
        {0x16, {0xE1, 0x00, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0xD9, 0x48, 0x83, 0xC1, 0x08, 0xE8}, {0xF0, 0xFF, 0x8B}},
        {0x8A8, {0xBC, 0x08, 0x91, 0x01, 0x00, 0x00, 0x02, 0x74, 0x13, 0x49, 0x8B, 0xCE, 0xE8}, {0x49, 0x8B, 0xCE}},
    }},
};

constexpr NamedNativeCall kNamedAccumulateMateriaEffects{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::accumulateMateriaEffects; },
    0, {}, 0,
    {{
        {0x8F, {0x8D, 0x60, 0x0B, 0x00, 0x00, 0x4C, 0x89, 0xA5, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x317, {0x4D, 0x28, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x60, 0xE8}, {0x8B, 0x86, 0xA8}},
        {0x1260, {0xCC, 0xE8, 0x7A, 0x21, 0x58, 0x00, 0x48, 0x8B, 0xD3, 0x49, 0x8B, 0xCE, 0xE8}, {0x03, 0xFE, 0xEB}},
    }},
};

constexpr NamedNativeCall kNamedAccumulateMateriaSecondaryStats{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::accumulateMateriaSecondaryStats; },
    0, {}, 0,
    {{
        {0x8F, {0x8D, 0x60, 0x0B, 0x00, 0x00, 0x4C, 0x89, 0xA5, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x317, {0x4D, 0x28, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x60, 0xE8}, {0x8B, 0x86, 0xA8}},
        {0x1255, {0xD8, 0xE8, 0xED, 0x1F, 0x58, 0x00, 0x48, 0x8B, 0xD3, 0x49, 0x8B, 0xCC, 0xE8}, {0x48, 0x8B, 0xD3}},
    }},
};

constexpr NamedNativeCall kNamedAccumulateMateriaStats{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::accumulateMateriaStats; },
    0, {}, 0,
    {{
        {0x8F, {0x8D, 0x60, 0x0B, 0x00, 0x00, 0x4C, 0x89, 0xA5, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x317, {0x4D, 0x28, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x60, 0xE8}, {0x8B, 0x86, 0xA8}},
        {0x124A, {0x2D, 0xBD, 0xFF, 0x48, 0x8B, 0xD0, 0x49, 0x8B, 0xCE, 0x48, 0x8B, 0xD8, 0xE8}, {0x48, 0x8B, 0xD3}},
    }},
};

constexpr NamedNativeCall kNamedAppendMateriaAbility{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::appendMateriaAbility; },
    0, {}, 0,
    {{
        {0x8F, {0x8D, 0x60, 0x0B, 0x00, 0x00, 0x4C, 0x89, 0xA5, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x317, {0x4D, 0x28, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x60, 0xE8}, {0x8B, 0x86, 0xA8}},
        {0x166A, {0x4C, 0x8B, 0xC0, 0x49, 0x8B, 0xCF, 0x48, 0x8B, 0xD7, 0x48, 0x8B, 0xD8, 0xE8}, {0x4C, 0x8B, 0xC3}},
        {0xB2, {0x00, 0x44, 0x8B, 0xC0, 0x48, 0x89, 0x4C, 0x24, 0x20, 0x48, 0x8B, 0xCE, 0xE8}, {0x48, 0x8B, 0x4D}},
    }},
    0,
    Binding::appendMateriaAbility,
};

constexpr NamedNativeCall kNamedCollectNativeAbilities{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::collectNativeAbilities; },
    0, {}, 0,
    {{
        {0x8F, {0x8D, 0x60, 0x0B, 0x00, 0x00, 0x4C, 0x89, 0xA5, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x317, {0x4D, 0x28, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x60, 0xE8}, {0x8B, 0x86, 0xA8}},
        {0x1591, {0xD8, 0x02, 0x00, 0x00, 0x49, 0x8B, 0xCF, 0x48, 0x8D, 0x54, 0x24, 0x28, 0xE8}, {0x8A, 0x86, 0x80}},
    }},
    0,
    Binding::collectNativeAbilities,
};

constexpr NamedNativeCall kNamedDispatchLinkedMateria{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::dispatchLinkedMateria; },
    0, {}, 0,
    {{
        {0x8F, {0x8D, 0x60, 0x0B, 0x00, 0x00, 0x4C, 0x89, 0xA5, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x317, {0x4D, 0x28, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x60, 0xE8}, {0x8B, 0x86, 0xA8}},
        {0x166A, {0x4C, 0x8B, 0xC0, 0x49, 0x8B, 0xCF, 0x48, 0x8B, 0xD7, 0x48, 0x8B, 0xD8, 0xE8}, {0x4C, 0x8B, 0xC3}},
    }},
    0,
    Binding::dispatchLinkedMateria,
};

constexpr NamedNativeCall kNamedFindArmorStat{
    "OnAcquisionSetup", 0x173,
    {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::findArmorStat; },
    0, {}, 0,
    {{
        {0x114, {0x38, 0x48, 0xC1, 0xE9, 0x20, 0x89, 0x4D, 0x3C, 0x48, 0x8B, 0x4D, 0x38, 0xE8}, {0x8B, 0xD8, 0x45}},
        {0x63, {0xFA, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xFF, 0xD2, 0xB1, 0x6A, 0x8B, 0xF8, 0xE8}, {0xBA, 0x64, 0x00}},
        {0x5B, {0x28, 0x21, 0x00, 0x00, 0x44, 0x8A, 0xC5, 0x48, 0x8D, 0x54, 0x24, 0x78, 0xE8}, {0x44, 0x8A, 0xC5}},
    }},
};

constexpr NamedNativeCall kNamedInsertArmorStat{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::insertArmorStat; },
    0, {}, 0,
    {{
        {0x8F, {0x8D, 0x60, 0x0B, 0x00, 0x00, 0x4C, 0x89, 0xA5, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x317, {0x4D, 0x28, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x60, 0xE8}, {0x8B, 0x86, 0xA8}},
        {0x1255, {0xD8, 0xE8, 0xED, 0x1F, 0x58, 0x00, 0x48, 0x8B, 0xD3, 0x49, 0x8B, 0xCC, 0xE8}, {0x48, 0x8B, 0xD3}},
        {0x166, {0x48, 0x89, 0x74, 0x24, 0x28, 0x48, 0x8B, 0xCB, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x63, 0x4D}},
    }},
};

constexpr NamedNativeCall kNamedMergeArmorStats{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::mergeArmorStats; },
    0, {}, 0,
    {{
        {0x8F, {0x8D, 0x60, 0x0B, 0x00, 0x00, 0x4C, 0x89, 0xA5, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}},
        {0x317, {0x4D, 0x28, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x60, 0xE8}, {0x8B, 0x86, 0xA8}},
        {0x12E4, {0x8B, 0xD7, 0x48, 0x8D, 0x9E, 0x40, 0x20, 0x00, 0x00, 0x48, 0x8B, 0xCB, 0xE8}, {0x49, 0x8B, 0xD4}},
    }},
};

constexpr NamedNativeCall kNamedMergeDerivedStats{
    "OnArmorMateriaPressedItem", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::mergeDerivedStats; },
    0, {}, 0,
    {{
        {0x258, {0x90, 0x04, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x08, 0x40, 0x8A, 0xD7, 0xE8}, {0x48, 0x8B, 0xCB}},
        {0x2C, {0x12, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x0A, 0x33, 0xD2, 0x48, 0x8B, 0xC8, 0xE8}, {0x8A, 0xD3, 0x48}},
        {0x40F, {0x83, 0xF8, 0x04, 0x00, 0x00, 0x48, 0x8D, 0x8B, 0x90, 0x04, 0x00, 0x00, 0xE8}, {0x4C, 0x8D, 0x83}},
    }},
};

constexpr NamedNativeCall kNamedTestAcquisitionFlag{
    "BPShowEventProgress", 0xC4,
    {0xE8, 0xE3, 0x6E, 0xC2, 0xFC, 0x48, 0x8B, 0x4D, 0x18, 0x48, 0x8B, 0xD0, 0xE8}, {0x48, 0x8B, 0x4D},
    [] { return Binding::testAcquisitionFlag; },
    0, {}, 0,
    {{
        {0x65, {0x00, 0x00, 0x00, 0x48, 0xC7, 0x44, 0x24, 0x48, 0x00, 0x00, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x4C}},
        {0x30C, {0x78, 0x02, 0x00, 0x00, 0x4C, 0x8D, 0x44, 0x24, 0x60, 0x48, 0x8B, 0xCB, 0xE8}, {0xEB, 0x6A, 0x48}},
        {0x11A7, {0x74, 0x0F, 0x49, 0x8B, 0x96, 0xA8, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xCE, 0xE8}, {0x41, 0x0F, 0xB6}},
        {0x94, {0xDF, 0xFF, 0xFF, 0x48, 0x8B, 0xCE, 0x88, 0x86, 0x71, 0x01, 0x00, 0x00, 0xE8}, {0xC7, 0x86, 0x80}},
        {0x146, {0x2C, 0xC6, 0x4D, 0x3B, 0xF5, 0x74, 0x1C, 0x49, 0x8B, 0x0E, 0x33, 0xD2, 0xE8}, {0x84, 0xC0, 0x74}},
        {0x25, {0x05, 0x48, 0x8B, 0x89, 0x98, 0x02, 0x00, 0x00, 0x48, 0x83, 0xC4, 0x28, 0xE9}, {0xCC, 0xCC, 0x48}},
        {0xAD, {0x00, 0xEB, 0xAB, 0x45, 0x8A, 0xCE, 0x4C, 0x8B, 0xC3, 0x48, 0x8B, 0xD7, 0xE8}, {0x48, 0x8B, 0x4C}},
    }},
    0,
    Binding::testAcquisitionFlag,
};

constexpr NamedNativeCall kNamedAppendShopProductNames{
    "UpdateMenu", 0x6E,
    {0x10, 0x44, 0x24, 0x38, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::appendShopProductNames; },
    0, {}, 0,
    {{
        {0x2D, {0x8B, 0xC8, 0xC5, 0xF8, 0x28, 0x74, 0x24, 0x20, 0x48, 0x83, 0xC4, 0x38, 0xE9}, {0xCC, 0xCC, 0x48}, 5},
        {0x1D8, {0xE8, 0x37, 0x0B, 0x00, 0x00, 0x48, 0x8B, 0x8B, 0x78, 0x01, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0xBB}, 5},
        {0x2E, {0x8B, 0xD9, 0xE8, 0xEA, 0x5F, 0xA6, 0xFF, 0x33, 0xED, 0x84, 0xC0, 0x0F, 0x85}, {0x48, 0x8B, 0x5C}, 6},
        {0x131, {0x00, 0x48, 0x8D, 0x93, 0x90, 0x08, 0x00, 0x00, 0x48, 0x8D, 0x4B, 0x40, 0xE8}, {0x40, 0x8A, 0xF8}, 5},
        {0xA87, {0x58, 0x45, 0x8A, 0x04, 0x24, 0x88, 0x54, 0x24, 0x20, 0x48, 0x8B, 0x10, 0xE8}, {0xEB, 0x58, 0x48}, 5},
        {0x502, {0xE0, 0x48, 0x89, 0x45, 0xE8, 0x48, 0x8D, 0x55, 0xD8, 0x49, 0x8B, 0xCB, 0xE8}, {0x48, 0x83, 0xC6}, 5},
    }},
    0,
    Binding::appendShopProductNames,
};

constexpr NamedNativeCall kNamedBuildShopProducts{
    "UpdateMenu", 0x6E,
    {0x10, 0x44, 0x24, 0x38, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::buildShopProducts; },
    0, {}, 0,
    {{
        {0x2D, {0x8B, 0xC8, 0xC5, 0xF8, 0x28, 0x74, 0x24, 0x20, 0x48, 0x83, 0xC4, 0x38, 0xE9}, {0xCC, 0xCC, 0x48}, 5},
        {0x1D8, {0xE8, 0x37, 0x0B, 0x00, 0x00, 0x48, 0x8B, 0x8B, 0x78, 0x01, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0xBB}, 5},
        {0x2E, {0x8B, 0xD9, 0xE8, 0xEA, 0x5F, 0xA6, 0xFF, 0x33, 0xED, 0x84, 0xC0, 0x0F, 0x85}, {0x48, 0x8B, 0x5C}, 6},
        {0x131, {0x00, 0x48, 0x8D, 0x93, 0x90, 0x08, 0x00, 0x00, 0x48, 0x8D, 0x4B, 0x40, 0xE8}, {0x40, 0x8A, 0xF8}, 5},
        {0xA87, {0x58, 0x45, 0x8A, 0x04, 0x24, 0x88, 0x54, 0x24, 0x20, 0x48, 0x8B, 0x10, 0xE8}, {0xEB, 0x58, 0x48}, 5},
    }},
    0,
    Binding::buildShopProducts,
};

constexpr NamedNativeCall kNamedCheckShopProductStock{
    "UpdateMenu", 0x6E,
    {0x10, 0x44, 0x24, 0x38, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::checkShopProductStock; },
    0, {}, 0,
    {{
        {0x2D, {0x8B, 0xC8, 0xC5, 0xF8, 0x28, 0x74, 0x24, 0x20, 0x48, 0x83, 0xC4, 0x38, 0xE9}, {0xCC, 0xCC, 0x48}, 5},
        {0x1D8, {0xE8, 0x37, 0x0B, 0x00, 0x00, 0x48, 0x8B, 0x8B, 0x78, 0x01, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0xBB}, 5},
        {0x2E, {0x8B, 0xD9, 0xE8, 0xEA, 0x5F, 0xA6, 0xFF, 0x33, 0xED, 0x84, 0xC0, 0x0F, 0x85}, {0x48, 0x8B, 0x5C}, 6},
        {0x131, {0x00, 0x48, 0x8D, 0x93, 0x90, 0x08, 0x00, 0x00, 0x48, 0x8D, 0x4B, 0x40, 0xE8}, {0x40, 0x8A, 0xF8}, 5},
        {0x450, {0x5D, 0xFF, 0xFF, 0x84, 0xC0, 0x74, 0x0E, 0x8B, 0xD6, 0x49, 0x8B, 0xCE, 0xE8}, {0x84, 0xC0, 0xEB}, 5},
    }},
    0,
    Binding::checkShopProductStock,
};

constexpr NamedNativeCall kNamedFormatShopBuyConfirmation{
    "UpdateMenu", 0x6E,
    {0x10, 0x44, 0x24, 0x38, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::formatShopBuyConfirmation; },
    0, {}, 0,
    {{
        {0x2D, {0x8B, 0xC8, 0xC5, 0xF8, 0x28, 0x74, 0x24, 0x20, 0x48, 0x83, 0xC4, 0x38, 0xE9}, {0xCC, 0xCC, 0x48}, 5},
        {0x1D8, {0xE8, 0x37, 0x0B, 0x00, 0x00, 0x48, 0x8B, 0x8B, 0x78, 0x01, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0xBB}, 5},
        {0x2E, {0x8B, 0xD9, 0xE8, 0xEA, 0x5F, 0xA6, 0xFF, 0x33, 0xED, 0x84, 0xC0, 0x0F, 0x85}, {0x48, 0x8B, 0x5C}, 6},
        {0x108, {0x8B, 0xCB, 0xE8, 0x7B, 0x8D, 0x1B, 0x01, 0xEB, 0x31, 0x48, 0x8B, 0xCB, 0xE8}, {0xEB, 0x27, 0x33}, 5},
        {0x4A3, {0x49, 0x83, 0xC1, 0x20, 0x89, 0x44, 0x24, 0x28, 0x89, 0x4C, 0x24, 0x20, 0xE8}, {0xEB, 0x08, 0x4C}, 5},
    }},
    0,
    Binding::formatShopBuyConfirmation,
};

constexpr NamedNativeCall kNamedGetCurrentShop{
    "UpdateMenu", 0x6E,
    {0x10, 0x44, 0x24, 0x38, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::getCurrentShop; },
    0, {}, 0,
    {{
        {0x2D, {0x8B, 0xC8, 0xC5, 0xF8, 0x28, 0x74, 0x24, 0x20, 0x48, 0x83, 0xC4, 0x38, 0xE9}, {0xCC, 0xCC, 0x48}, 5},
        {0x1D8, {0xE8, 0x37, 0x0B, 0x00, 0x00, 0x48, 0x8B, 0x8B, 0x78, 0x01, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0xBB}, 5},
        {0x2E, {0x8B, 0xD9, 0xE8, 0xEA, 0x5F, 0xA6, 0xFF, 0x33, 0xED, 0x84, 0xC0, 0x0F, 0x85}, {0x48, 0x8B, 0x5C}, 6},
        {0xC2, {0xC6, 0x83, 0xA0, 0x07, 0x00, 0x00, 0x02, 0xEB, 0x7A, 0x48, 0x8B, 0xCB, 0xE8}, {0xEB, 0x6D, 0x83}, 5},
        {0xBD, {0x44, 0xF4, 0x48, 0x8D, 0x8F, 0x98, 0x00, 0x00, 0x00, 0x41, 0x8B, 0xD7, 0xE8}, {0x40, 0x84, 0xF6}, 5},
        {0xF4, {0x24, 0x30, 0xE8, 0xA9, 0xE6, 0xFF, 0xFF, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xE8}, {0x80, 0x7C, 0x24}, 5},
    }},
    0,
    Binding::getCurrentShop,
};

constexpr NamedNativeCall kNamedShowShopProductDetails{
    "UpdateMenu", 0x6E,
    {0x10, 0x44, 0x24, 0x38, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::showShopProductDetails; },
    0, {}, 0,
    {{
        {0x2D, {0x8B, 0xC8, 0xC5, 0xF8, 0x28, 0x74, 0x24, 0x20, 0x48, 0x83, 0xC4, 0x38, 0xE9}, {0xCC, 0xCC, 0x48}, 5},
        {0x1D8, {0xE8, 0x37, 0x0B, 0x00, 0x00, 0x48, 0x8B, 0x8B, 0x78, 0x01, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0xBB}, 5},
        {0x2E, {0x8B, 0xD9, 0xE8, 0xEA, 0x5F, 0xA6, 0xFF, 0x33, 0xED, 0x84, 0xC0, 0x0F, 0x85}, {0x48, 0x8B, 0x5C}, 6},
        {0x1F1, {0xFF, 0x48, 0x8B, 0xCB, 0xE8, 0xEC, 0x2D, 0x1B, 0x01, 0x48, 0x8B, 0xCB, 0xE8}, {0x48, 0x8B, 0xCB}, 5},
        {0x136, {0x8D, 0x8F, 0x60, 0x06, 0x00, 0x00, 0x4C, 0x8B, 0xC3, 0x41, 0x8A, 0xD2, 0xE8}, {0x41, 0xF6, 0xDC}, 5},
    }},
    0,
    Binding::showShopProductDetails,
};

constexpr NamedNativeCall kNamedRefreshSlateBillboard{
    "SetImagePath", 0x117,
    {0x48, 0x8B, 0xD0, 0x44, 0x8A, 0xCB, 0x44, 0x8A, 0xC6, 0x49, 0x8B, 0xCE, 0xE8}, {0x48, 0x8B, 0x4D},
    [] { return Binding::refreshSlateBillboard; },
    0, {}, 0,
    {{
        {0x197, {0x0F, 0x00, 0x48, 0x8B, 0xD7, 0x48, 0x8D, 0x4D, 0xE7, 0x48, 0x8B, 0xD8, 0xE8}, {0x48, 0x8D, 0x8F}, 5},
        {0x5D, {0x4B, 0x18, 0x48, 0x89, 0x03, 0xE8, 0x07, 0xC4, 0x4E, 0xFF, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x43}, 7},
        {0x1D9, {0xBE, 0xFC, 0x01, 0x00, 0x00, 0x00, 0x0F, 0x84, 0xD8, 0xEB, 0x7F, 0x01, 0xE8}, {0x4C, 0x8D, 0x9C}, 5},
    }},
    0,
    Binding::refreshSlateBillboard,
};

constexpr NamedNativeCall kNamedAddCanvasChild{
    "AddChild", 0x0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0xB8}, {},
    [] { return Binding::addCanvasChild; },
    0, {}, 0,
    {{
    }},
    0,
    Binding::addCanvasChild,
};

constexpr NamedNativeCall kNamedEquipmentMeasureCategory{
    "OnEquipCategoryMeasureItem", 0x0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0xB8, 0x30}, {},
    [] { return kEquipment.measureCategory; },
    0, {}, 0,
    {{
    }},
};

constexpr NamedNativeCall kNamedGetShopProduct{
    "OnLeftMenuSelectedIndexChanged", 0xBF,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::getShopProduct; },
    0, {}, 0,
    {{
        {0xAC, {0x83, 0x3D, 0x05, 0xCE, 0x49, 0x08, 0xFF, 0x75, 0x1C, 0x49, 0x8B, 0xCD, 0xE8}, {0x48, 0x8D, 0x0D}, 5},
        {0x6F2, {0x56, 0x1C, 0x5B, 0xFE, 0x48, 0x85, 0xC0, 0x74, 0x0A, 0x48, 0x8B, 0xC8, 0xE8}, {0xEB, 0x03, 0x48}, 5},
        {0x5E, {0x89, 0x7B, 0x28, 0x89, 0x73, 0x2C, 0x89, 0x7B, 0x30, 0x89, 0x73, 0x34, 0xE8}, {0x48, 0x8D, 0x8B}, 5},
        {0x12, {0x00, 0xE8, 0x6C, 0x47, 0x9F, 0xFE, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0xD9, 0xE8}, {0x33, 0xD2, 0x48}, 5},
        {0xD2, {0x00, 0x00, 0x48, 0x8B, 0xCB, 0xE8, 0x96, 0xFB, 0x00, 0x00, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x03}, 7},
    }},
    0x108,
    Binding::getShopProduct,
};

constexpr NamedNativeCall kNamedSetShopPurchaseQuantity{
    "OnLeftMenuSelectedIndexChanged", 0xBF,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::setShopPurchaseQuantity; },
    0, {}, 0,
    {{
        {0xAC, {0x83, 0x3D, 0x05, 0xCE, 0x49, 0x08, 0xFF, 0x75, 0x1C, 0x49, 0x8B, 0xCD, 0xE8}, {0x48, 0x8D, 0x0D}, 5},
        {0x6F2, {0x56, 0x1C, 0x5B, 0xFE, 0x48, 0x85, 0xC0, 0x74, 0x0A, 0x48, 0x8B, 0xC8, 0xE8}, {0xEB, 0x03, 0x48}, 5},
        {0x5E, {0x89, 0x7B, 0x28, 0x89, 0x73, 0x2C, 0x89, 0x7B, 0x30, 0x89, 0x73, 0x34, 0xE8}, {0x48, 0x8D, 0x8B}, 5},
        {0x12, {0x00, 0xE8, 0x6C, 0x47, 0x9F, 0xFE, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0xD9, 0xE8}, {0x33, 0xD2, 0x48}, 5},
        {0xD2, {0x00, 0x00, 0x48, 0x8B, 0xCB, 0xE8, 0x96, 0xFB, 0x00, 0x00, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x03}, 7},
    }},
    0x110,
    Binding::setShopPurchaseQuantity,
};

constexpr NamedNativeCall kNamedShopCheckAffordability{
    "OnLeftMenuSelectedIndexChanged", 0xBF,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::shopCheckAffordability; },
    0, {}, 0,
    {{
        {0xAC, {0x83, 0x3D, 0x05, 0xCE, 0x49, 0x08, 0xFF, 0x75, 0x1C, 0x49, 0x8B, 0xCD, 0xE8}, {0x48, 0x8D, 0x0D}, 5},
        {0x6F2, {0x56, 0x1C, 0x5B, 0xFE, 0x48, 0x85, 0xC0, 0x74, 0x0A, 0x48, 0x8B, 0xC8, 0xE8}, {0xEB, 0x03, 0x48}, 5},
        {0x5E, {0x89, 0x7B, 0x28, 0x89, 0x73, 0x2C, 0x89, 0x7B, 0x30, 0x89, 0x73, 0x34, 0xE8}, {0x48, 0x8D, 0x8B}, 5},
        {0x12, {0x00, 0xE8, 0x6C, 0x47, 0x9F, 0xFE, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0xD9, 0xE8}, {0x33, 0xD2, 0x48}, 5},
        {0xD2, {0x00, 0x00, 0x48, 0x8B, 0xCB, 0xE8, 0x96, 0xFB, 0x00, 0x00, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x03}, 7},
    }},
    0x118,
    Binding::shopCheckAffordability,
};

constexpr NamedNativeCall kNamedCommitShopPurchase{
    "OnLeftMenuSelectedIndexChanged", 0xBF,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::commitShopPurchase; },
    0, {}, 0,
    {{
        {0xAC, {0x83, 0x3D, 0x05, 0xCE, 0x49, 0x08, 0xFF, 0x75, 0x1C, 0x49, 0x8B, 0xCD, 0xE8}, {0x48, 0x8D, 0x0D}, 5},
        {0x6F2, {0x56, 0x1C, 0x5B, 0xFE, 0x48, 0x85, 0xC0, 0x74, 0x0A, 0x48, 0x8B, 0xC8, 0xE8}, {0xEB, 0x03, 0x48}, 5},
        {0x5E, {0x89, 0x7B, 0x28, 0x89, 0x73, 0x2C, 0x89, 0x7B, 0x30, 0x89, 0x73, 0x34, 0xE8}, {0x48, 0x8D, 0x8B}, 5},
        {0x12, {0x00, 0xE8, 0x6C, 0x47, 0x9F, 0xFE, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0xD9, 0xE8}, {0x33, 0xD2, 0x48}, 5},
        {0xD2, {0x00, 0x00, 0x48, 0x8B, 0xCB, 0xE8, 0x96, 0xFB, 0x00, 0x00, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x03}, 7},
    }},
    0x120,
    Binding::commitShopPurchase,
};

constexpr NamedNativeCall kNamedAddGil{
    "OnLeftMenuSelectedIndexChanged", 0xBF,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::addGil; },
    0, {}, 0,
    {{
        {0xAC, {0x83, 0x3D, 0x05, 0xCE, 0x49, 0x08, 0xFF, 0x75, 0x1C, 0x49, 0x8B, 0xCD, 0xE8}, {0x48, 0x8D, 0x0D}, 5, 0},
        {0x6F2, {0x56, 0x1C, 0x5B, 0xFE, 0x48, 0x85, 0xC0, 0x74, 0x0A, 0x48, 0x8B, 0xC8, 0xE8}, {0xEB, 0x03, 0x48}, 5, 0},
        {0x5E, {0x89, 0x7B, 0x28, 0x89, 0x73, 0x2C, 0x89, 0x7B, 0x30, 0x89, 0x73, 0x34, 0xE8}, {0x48, 0x8D, 0x8B}, 5, 0},
        {0x12, {0x00, 0xE8, 0x6C, 0x47, 0x9F, 0xFE, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0xD9, 0xE8}, {0x33, 0xD2, 0x48}, 5, 0},
        {0xD2, {0x00, 0x00, 0x48, 0x8B, 0xCB, 0xE8, 0x96, 0xFB, 0x00, 0x00, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x03}, 7, 289},
        {0x1A5, {0x44, 0x24, 0x58, 0xC5, 0xF8, 0x11, 0x4C, 0x24, 0x40, 0xC5, 0xF8, 0x77, 0xE8}, {0x48, 0x8B, 0x0D}, 5, 0},
        {0x116, {0x6C, 0x3D, 0xFD, 0x48, 0x8B, 0x13, 0x44, 0x8B, 0xC0, 0x49, 0x8B, 0xCF, 0xE8}, {0x41, 0x8B, 0xDC}, 5, 0},
        {0x94, {0x44, 0x24, 0x78, 0x48, 0x85, 0xC0, 0x75, 0x0B, 0xF7, 0xDB, 0x8B, 0xCB, 0xE8}, {0xEB, 0x0C, 0x8B}, 5, 0},
    }},
    0,
    Binding::addGil,
};

constexpr NamedNativeCall kNamedCommitChest{
    "CreateSyncAction", 0x169,
    {0x7C, 0x24, 0x28, 0x48, 0x89, 0x44, 0x24, 0x20, 0x48, 0x8B, 0x49, 0x48, 0xE8}, {0x48, 0x8B, 0x9C},
    [] { return Binding::commitChest; },
    0, {}, 0,
    {{
        {0x104, {0x48, 0x85, 0xC0, 0x0F, 0x84, 0xF9, 0x01, 0x00, 0x00, 0x48, 0x8B, 0xC8, 0xE8}, {0x4C, 0x8B, 0xF0}, 5, 0},
        {0x37, {0x0D, 0xF2, 0x4B, 0xC3, 0xFF, 0x66, 0x44, 0x89, 0x79, 0x08, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x41}, 7, 993},
        {0xF, {0x00, 0x00, 0xE8, 0xB4, 0x72, 0x1D, 0xFF, 0x48, 0x2B, 0xE0, 0x48, 0x8D, 0x05}, {0x48, 0x8B, 0xD9}, 7, 97},
        {0x6E, {0x24, 0x30, 0x33, 0xD2, 0xE8, 0x01, 0xF7, 0xC5, 0xFD, 0x48, 0x8B, 0xCB, 0xE8}, {0x48, 0x8B, 0xCB}, 5, 0},
        {0x8C, {0x05, 0x48, 0x8B, 0x57, 0x78, 0x48, 0x8B, 0x89, 0x98, 0x02, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedCommitQuest{
    "OnQuestButtonClicked", 0x1E,
    {0x20, 0x0F, 0x95, 0xC0, 0x48, 0x01, 0x42, 0x20, 0x48, 0x83, 0xC4, 0x28, 0xE9}, {0xCC, 0x48, 0x89},
    [] { return Binding::commitQuest; },
    0, {}, 0,
    {{
        {0x241, {0x74, 0x1E, 0x48, 0x8B, 0xC8, 0xE8, 0x1B, 0xB2, 0x4B, 0xFD, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x06}, 7, 73},
        {0x1A, {0x48, 0x2B, 0xE0, 0x48, 0x8D, 0x51, 0x18, 0x4C, 0x8D, 0x44, 0x24, 0x38, 0xE8}, {0x48, 0x83, 0xC4}, 5, 0},
        {0x22, {0x75, 0x28, 0x48, 0x8B, 0x4B, 0x10, 0x41, 0xB0, 0x01, 0x41, 0x8A, 0xD0, 0xE8}, {0x48, 0x8D, 0x4B}, 5, 0},
        {0x28, {0x05, 0x48, 0x8B, 0x89, 0xE8, 0x04, 0x00, 0x00, 0x48, 0x83, 0xC4, 0x28, 0xE9}, {0xCC, 0xCC, 0xCC}, 5, 0},
        {0x112, {0x48, 0x8B, 0x55, 0xC7, 0xE8, 0xF1, 0x6F, 0x00, 0x00, 0x48, 0x8B, 0xCE, 0xE8}, {0x45, 0x84, 0xE4}, 5, 0},
        {0xE5, {0xE8, 0xC2, 0xBD, 0xFB, 0xFC, 0x48, 0x8B, 0x55, 0x67, 0x49, 0x8B, 0xCE, 0xE8}, {0x48, 0x8B, 0x1E}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedGetShopProductIcon{
    "OnLeftMenuSelectedIndexChanged", 0xBF,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::getShopProductIcon; },
    0, {}, 0,
    {{
        {0xAC, {0x83, 0x3D, 0x05, 0xCE, 0x49, 0x08, 0xFF, 0x75, 0x1C, 0x49, 0x8B, 0xCD, 0xE8}, {0x48, 0x8D, 0x0D}, 5, 0},
        {0x6F2, {0x56, 0x1C, 0x5B, 0xFE, 0x48, 0x85, 0xC0, 0x74, 0x0A, 0x48, 0x8B, 0xC8, 0xE8}, {0xEB, 0x03, 0x48}, 5, 0},
        {0x5E, {0x89, 0x7B, 0x28, 0x89, 0x73, 0x2C, 0x89, 0x7B, 0x30, 0x89, 0x73, 0x34, 0xE8}, {0x48, 0x8D, 0x8B}, 5, 0},
        {0x12, {0x00, 0xE8, 0x6C, 0x47, 0x9F, 0xFE, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0xD9, 0xE8}, {0x33, 0xD2, 0x48}, 5, 0},
        {0xD2, {0x00, 0x00, 0x48, 0x8B, 0xCB, 0xE8, 0x96, 0xFB, 0x00, 0x00, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x03}, 7, 249},
        {0x53, {0x8B, 0xC7, 0x48, 0x8B, 0xD3, 0x48, 0x8B, 0xCE, 0x3C, 0x05, 0x75, 0x07, 0xE8}, {0xEB, 0x05, 0xE8}, 5, 0},
        {0x2E6, {0x84, 0xC0, 0x74, 0x18, 0x48, 0x8B, 0x55, 0x6F, 0x4C, 0x8D, 0x45, 0xD7, 0xE8}, {0x0F, 0xB6, 0xD0}, 5, 0},
    }},
    0,
    Binding::getShopProductIcon,
};

constexpr NamedNativeCall kNamedClassifyFieldOutfitChange{
    "FindNearestNavMeshPoint", 0x0,
    {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89}, {},
    [] { return Binding::classifyFieldOutfitChange; },
    0, {}, 0,
    {{
        {0x327, {0x10, 0x45, 0xF7, 0x88, 0x44, 0x24, 0x20, 0xC5, 0xFB, 0x11, 0x45, 0x27, 0xE8}, {0x4C, 0x8D, 0x9C}, 5, 0},
        {0x130, {0x8D, 0x4D, 0xEF, 0xC5, 0xC9, 0xEF, 0xF6, 0xC5, 0xFA, 0x7F, 0x75, 0xDF, 0xE8}, {0x48, 0x8B, 0x4D}, 5, 0},
        {0x1B6, {0xCA, 0x92, 0x01, 0xE9, 0x1A, 0xFF, 0xFF, 0xFF, 0x83, 0xE9, 0x01, 0x0F, 0x85}, {0xE8, 0x03, 0xCA}, 6, 0},
        {0x91, {0xFE, 0xE8, 0x91, 0xCF, 0x82, 0x01, 0x90, 0xE9, 0x8C, 0x5B, 0x41, 0xFE, 0xE8}, {0x90, 0xE9, 0x81}, 5, 0},
        {0x6D, {0x05, 0x70, 0xD5, 0xB2, 0xFC, 0x48, 0x89, 0x44, 0x24, 0x50, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x44}, 7, 0},
        {0x22, {0x8B, 0xD1, 0x48, 0x8B, 0xCB, 0xE8, 0x92, 0x1A, 0xD4, 0xFF, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x03}, 7, 2809},
        {0xAE, {0x3B, 0xEE, 0x74, 0x2D, 0x33, 0xFF, 0x48, 0x8B, 0xD3, 0x48, 0x8B, 0xCD, 0xE8}, {0x80, 0x7D, 0x00}, 5, 0},
        {0x92D, {0x00, 0x00, 0x48, 0x8B, 0x08, 0x48, 0x89, 0x4E, 0x34, 0x48, 0x8B, 0xCE, 0xE8}, {0x0F, 0xB6, 0xC8}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedEquipmentKeyDown{
    "OnCategoryListSetupItem", 0x0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::equipmentKeyDown; },
    0, {}, 0,
    {{
        {0x28D, {0x74, 0x16, 0x48, 0x8B, 0xC8, 0xE8, 0x53, 0x7C, 0x23, 0xFD, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x5F}, 7, 1521},
        {0x9C5, {0x74, 0x2B, 0x48, 0x8B, 0xC8, 0xE8, 0xEB, 0x7B, 0x0D, 0xFC, 0x48, 0x8D, 0x05}, {0x48, 0x8B, 0xD6}, 7, 2161},
        {0xF, {0x00, 0x00, 0xE8, 0xC0, 0x57, 0x72, 0xFF, 0x48, 0x2B, 0xE0, 0x48, 0x8D, 0x05}, {0x48, 0x8B, 0xD9}, 7, 273},
        {0x3C7, {0x03, 0x00, 0x00, 0x44, 0x8B, 0xC3, 0x49, 0x8B, 0xD6, 0x48, 0x8B, 0xCE, 0xE8}, {0x49, 0x8B, 0xD6}, 5, 0},
        {0x132, {0x48, 0x8D, 0x05, 0x0B, 0xD9, 0x47, 0x08, 0x48, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x33, 0xED, 0x39}, 5, 0},
        {0xD96, {0x69, 0xCE, 0x98, 0x08, 0x00, 0x00, 0x4C, 0x03, 0xC9, 0x48, 0x8B, 0xCF, 0xE8}, {0xFF, 0xC3, 0x3B}, 5, 0},
        {0x10F, {0x28, 0x8B, 0x84, 0x24, 0xE0, 0x00, 0x00, 0x00, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0xFF, 0xC3, 0x48}, 5, 0},
        {0x5F9, {0x48, 0x8D, 0x05, 0x2E, 0x3B, 0x9E, 0x04, 0x48, 0x89, 0x03, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x4B}, 7, 2281},
    }},
    0, Binding::equipmentKeyDown,
};

constexpr NamedNativeCall kNamedShowOutfitMessage{
    "OnEquipCategoryMenuSetupItem", 0x0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C}, {},
    [] { return Binding::showOutfitMessage; },
    0, {}, 0,
    {{
        {0x173, {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0x1CA, {0x89, 0x44, 0x24, 0x78, 0x48, 0x85, 0xC0, 0x74, 0x13, 0x48, 0x8B, 0xC8, 0xE8}, {0x84, 0xC0, 0x74}, 5, 0},
        {0x12, {0x00, 0xE8, 0xF8, 0xD6, 0xB4, 0x00, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0xD9, 0xE8}, {0x48, 0x8B, 0x53}, 5, 0},
        {0x19, {0x8B, 0x05, 0x44, 0x93, 0xAD, 0x07, 0x33, 0xC9, 0x48, 0x85, 0xC0, 0x0F, 0x84}, {0x48, 0x81, 0xC4}, 6, 0},
        {0x4E, {0x05, 0x27, 0x27, 0x12, 0xFE, 0x48, 0x89, 0x44, 0x24, 0x50, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x44}, 7, 0},
        {0x19, {0x48, 0x83, 0x39, 0x00, 0x74, 0x0B, 0x48, 0x8B, 0xD1, 0x48, 0x8B, 0x09, 0xE8}, {0x48, 0x83, 0xC4}, 5, 0},
        {0x2D, {0x00, 0x00, 0x48, 0x8B, 0xF9, 0xE8, 0x37, 0x48, 0x48, 0xFF, 0x48, 0x8D, 0x05}, {0x48, 0x8D, 0x9F}, 7, 1649},
        {0x608B, {0x48, 0x8D, 0x85, 0xD8, 0x05, 0x00, 0x00, 0x48, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x4C, 0x8B, 0xAD}, 5, 0},
        {0x236, {0x55, 0xD0, 0xE8, 0xE5, 0x8B, 0x69, 0xFE, 0x45, 0x33, 0xF6, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x06}, 7, 345},
        {0x33, {0xE8, 0x40, 0x87, 0x71, 0xFE, 0x48, 0x8B, 0xC8, 0x48, 0x8D, 0x57, 0x50, 0xE8}, {0x33, 0xDB, 0x38}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedSwitchPickerMember{
    "OnCategoryListSetupItem", 0x0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::switchPickerMember; },
    0, {}, 0,
    {{
        {0x28D, {0x74, 0x16, 0x48, 0x8B, 0xC8, 0xE8, 0x53, 0x7C, 0x23, 0xFD, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x5F}, 7, 1521},
        {0x9C5, {0x74, 0x2B, 0x48, 0x8B, 0xC8, 0xE8, 0xEB, 0x7B, 0x0D, 0xFC, 0x48, 0x8D, 0x05}, {0x48, 0x8B, 0xD6}, 7, 2161},
        {0xF, {0x00, 0x00, 0xE8, 0xC0, 0x57, 0x72, 0xFF, 0x48, 0x2B, 0xE0, 0x48, 0x8D, 0x05}, {0x48, 0x8B, 0xD9}, 7, 273},
        {0x3C7, {0x03, 0x00, 0x00, 0x44, 0x8B, 0xC3, 0x49, 0x8B, 0xD6, 0x48, 0x8B, 0xCE, 0xE8}, {0x49, 0x8B, 0xD6}, 5, 0},
        {0x132, {0x48, 0x8D, 0x05, 0x0B, 0xD9, 0x47, 0x08, 0x48, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x33, 0xED, 0x39}, 5, 0},
        {0xD96, {0x69, 0xCE, 0x98, 0x08, 0x00, 0x00, 0x4C, 0x03, 0xC9, 0x48, 0x8B, 0xCF, 0xE8}, {0xFF, 0xC3, 0x3B}, 5, 0},
        {0x10F, {0x28, 0x8B, 0x84, 0x24, 0xE0, 0x00, 0x00, 0x00, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0xFF, 0xC3, 0x48}, 5, 0},
        {0x5F9, {0x48, 0x8D, 0x05, 0x2E, 0x3B, 0x9E, 0x04, 0x48, 0x89, 0x03, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x4B}, 7, 2281},
        {0x355F, {0x80, 0x07, 0xE8, 0x4A, 0x17, 0x98, 0xFF, 0x8B, 0xD3, 0x48, 0x8B, 0xCE, 0xE8}, {0xE9, 0xEA, 0xFD}, 5, 0},
    }},
    0, Binding::switchPickerMember,
};

constexpr NamedNativeCall kNamedSwitchToNextPickerMember{
    "OnCategoryListSetupItem", 0x0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::switchToNextPickerMember; },
    0, {}, 0,
    {{
        {0x28D, {0x74, 0x16, 0x48, 0x8B, 0xC8, 0xE8, 0x53, 0x7C, 0x23, 0xFD, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x5F}, 7, 1521},
        {0x9C5, {0x74, 0x2B, 0x48, 0x8B, 0xC8, 0xE8, 0xEB, 0x7B, 0x0D, 0xFC, 0x48, 0x8D, 0x05}, {0x48, 0x8B, 0xD6}, 7, 2161},
        {0xF, {0x00, 0x00, 0xE8, 0xC0, 0x57, 0x72, 0xFF, 0x48, 0x2B, 0xE0, 0x48, 0x8D, 0x05}, {0x48, 0x8B, 0xD9}, 7, 273},
        {0x3C7, {0x03, 0x00, 0x00, 0x44, 0x8B, 0xC3, 0x49, 0x8B, 0xD6, 0x48, 0x8B, 0xCE, 0xE8}, {0x49, 0x8B, 0xD6}, 5, 0},
        {0x132, {0x48, 0x8D, 0x05, 0x0B, 0xD9, 0x47, 0x08, 0x48, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x33, 0xED, 0x39}, 5, 0},
        {0xD96, {0x69, 0xCE, 0x98, 0x08, 0x00, 0x00, 0x4C, 0x03, 0xC9, 0x48, 0x8B, 0xCF, 0xE8}, {0xFF, 0xC3, 0x3B}, 5, 0},
        {0x10F, {0x28, 0x8B, 0x84, 0x24, 0xE0, 0x00, 0x00, 0x00, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0xFF, 0xC3, 0x48}, 5, 0},
        {0x5F9, {0x48, 0x8D, 0x05, 0x2E, 0x3B, 0x9E, 0x04, 0x48, 0x89, 0x03, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x4B}, 7, 2281},
        {0x350C, {0x80, 0x07, 0xE8, 0x9D, 0x17, 0x98, 0xFF, 0x8B, 0xD3, 0x48, 0x8B, 0xCE, 0xE8}, {0xE9, 0x98, 0xFD}, 5, 0},
    }},
    0, Binding::switchToNextPickerMember,
};

constexpr NamedNativeCall kNamedSwitchToPreviousPickerMember{
    "OnCategoryListSetupItem", 0x0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::switchToPreviousPickerMember; },
    0, {}, 0,
    {{
        {0x28D, {0x74, 0x16, 0x48, 0x8B, 0xC8, 0xE8, 0x53, 0x7C, 0x23, 0xFD, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x5F}, 7, 1521},
        {0x9C5, {0x74, 0x2B, 0x48, 0x8B, 0xC8, 0xE8, 0xEB, 0x7B, 0x0D, 0xFC, 0x48, 0x8D, 0x05}, {0x48, 0x8B, 0xD6}, 7, 2161},
        {0xF, {0x00, 0x00, 0xE8, 0xC0, 0x57, 0x72, 0xFF, 0x48, 0x2B, 0xE0, 0x48, 0x8D, 0x05}, {0x48, 0x8B, 0xD9}, 7, 273},
        {0x3C7, {0x03, 0x00, 0x00, 0x44, 0x8B, 0xC3, 0x49, 0x8B, 0xD6, 0x48, 0x8B, 0xCE, 0xE8}, {0x49, 0x8B, 0xD6}, 5, 0},
        {0x132, {0x48, 0x8D, 0x05, 0x0B, 0xD9, 0x47, 0x08, 0x48, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x33, 0xED, 0x39}, 5, 0},
        {0xD96, {0x69, 0xCE, 0x98, 0x08, 0x00, 0x00, 0x4C, 0x03, 0xC9, 0x48, 0x8B, 0xCF, 0xE8}, {0xFF, 0xC3, 0x3B}, 5, 0},
        {0x10F, {0x28, 0x8B, 0x84, 0x24, 0xE0, 0x00, 0x00, 0x00, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0xFF, 0xC3, 0x48}, 5, 0},
        {0x5F9, {0x48, 0x8D, 0x05, 0x2E, 0x3B, 0x9E, 0x04, 0x48, 0x89, 0x03, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x4B}, 7, 2281},
        {0x32A9, {0x80, 0x07, 0xE8, 0x00, 0x1A, 0x98, 0xFF, 0x8B, 0xD3, 0x48, 0x8B, 0xCE, 0xE8}, {0x4C, 0x8B, 0x85}, 5, 0},
    }},
    0, Binding::switchToPreviousPickerMember,
};

constexpr NamedNativeCall kNamedTickFieldOutfitJob{
    "FindNearestNavMeshPoint", 0x0,
    {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89}, {},
    [] { return Binding::tickFieldOutfitJob; },
    0, {}, 0,
    {{
        {0x327, {0x10, 0x45, 0xF7, 0x88, 0x44, 0x24, 0x20, 0xC5, 0xFB, 0x11, 0x45, 0x27, 0xE8}, {0x4C, 0x8D, 0x9C}, 5, 0},
        {0x130, {0x8D, 0x4D, 0xEF, 0xC5, 0xC9, 0xEF, 0xF6, 0xC5, 0xFA, 0x7F, 0x75, 0xDF, 0xE8}, {0x48, 0x8B, 0x4D}, 5, 0},
        {0x1B6, {0xCA, 0x92, 0x01, 0xE9, 0x1A, 0xFF, 0xFF, 0xFF, 0x83, 0xE9, 0x01, 0x0F, 0x85}, {0xE8, 0x03, 0xCA}, 6, 0},
        {0x91, {0xFE, 0xE8, 0x91, 0xCF, 0x82, 0x01, 0x90, 0xE9, 0x8C, 0x5B, 0x41, 0xFE, 0xE8}, {0x90, 0xE9, 0x81}, 5, 0},
        {0x6D, {0x05, 0x70, 0xD5, 0xB2, 0xFC, 0x48, 0x89, 0x44, 0x24, 0x50, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x44}, 7, 0},
        {0x22, {0x8B, 0xD1, 0x48, 0x8B, 0xCB, 0xE8, 0x92, 0x1A, 0xD4, 0xFF, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x03}, 7, 2809},
        {0xAE, {0x3B, 0xEE, 0x74, 0x2D, 0x33, 0xFF, 0x48, 0x8B, 0xD3, 0x48, 0x8B, 0xCD, 0xE8}, {0x80, 0x7D, 0x00}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedPreviewConstruct{
    "OnListCompareItem", 0x173,
    {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::previewConstruct; },
    0, {}, 0,
    {{
        {0x6E, {0x84, 0xC6, 0x0A, 0x00, 0x00, 0x48, 0x8D, 0x8D, 0xD0, 0x00, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x8D}, 5},
    }},
};

constexpr NamedNativeCall kNamedPreviewCopy{
    "OnMateriaEditListSetupItem", 0x20E,
    {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86},
    [] { return Binding::previewCopy; },
    0, {}, 0,
    {{
        {0x8F, {0x8D, 0x60, 0x0B, 0x00, 0x00, 0x4C, 0x89, 0xA5, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}, 5},
    }},
};

constexpr NamedNativeCall kNamedPreviewDestroy{
    "OnListCompareItem", 0x173,
    {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::previewDestroy; },
    0, {}, 0,
    {{
        {0xB1C, {0xE8, 0xB3, 0x67, 0x0C, 0xFD, 0x48, 0x8D, 0x8D, 0xC0, 0x23, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x8D}, 5},
    }},
};

constexpr NamedNativeCall kNamedPreviewExportStats{
    "OnArmorMateriaSelectedIndexChanged", 0x137,
    {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C},
    [] { return Binding::previewExportStats; },
    0, {}, 0,
    {{
        {0x3A6, {0x24, 0x28, 0x8B, 0x86, 0xB0, 0x07, 0x00, 0x00, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x06}, 5},
        {0xAA, {0x00, 0x89, 0x74, 0x24, 0x28, 0x89, 0x44, 0x24, 0x20, 0xC5, 0xF8, 0x77, 0xE8}, {0xEB, 0x39, 0x3C}, 5},
        {0x246, {0x07, 0xFE, 0x48, 0x8D, 0x95, 0x58, 0x0B, 0x00, 0x00, 0x49, 0x8B, 0xCE, 0xE8}, {0x48, 0x8D, 0x4C}, 5},
    }},
};

constexpr NamedNativeCall kNamedPlayWidgetAnimation104{
    "PlayAnimationByName", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41}, {},
    [] { return Binding::playWidgetAnimation; },
    0, {}, 0,
    {{
        {0x197, {0x55, 0x50, 0xC5, 0xFA, 0x11, 0x44, 0x24, 0x28, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x9C}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedConstructName104{
    "OnTipListSetupItem", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::constructName; },
    0, {}, 0,
    {{
        {0x1D1, {0x15, 0xF6, 0x1F, 0xDE, 0x01, 0x48, 0x8D, 0x0D, 0x87, 0xC7, 0x52, 0x05, 0xE8}, {0x48, 0x8D, 0x0D}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedNameToString104{
    "Conv_NameToString", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0xB8, 0x30, 0x00, 0x00, 0x00, 0xE8, 0x44}, {},
    [] { return Binding::nameToString; },
    0, {}, 0,
    {{
        {0x60, {0x43, 0x20, 0x48, 0x8B, 0x44, 0x24, 0x48, 0x48, 0x89, 0x44, 0x24, 0x58, 0xE8}, {0x48, 0x8D, 0x54}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedDestroyString104{
    "ActivateReverbEffect", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::destroyString; },
    0, {}, 0,
    {{
        {0x24D, {0x48, 0x8B, 0xCF, 0xE8, 0x1B, 0xB7, 0x1F, 0xFD, 0x48, 0x8D, 0x4D, 0xF7, 0xE8}, {0x48, 0x85, 0xDB}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedEquipmentFindWidget104{
    "OnActionTypeListSetupItem", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::equipmentFindWidget; },
    0, {}, 0,
    {{
        {0xD5, {0x00, 0x00, 0x48, 0x8D, 0x15, 0x86, 0xB2, 0x9D, 0x07, 0x48, 0x8B, 0xCF, 0xE8}, {0x48, 0x8B, 0xF8}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedConstructMateriaRecord104{
    "GetMateriaParam", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x4C, 0x89, 0x44, 0x24, 0x18, 0x55, 0x56, 0x57}, {},
    [] { return Binding::constructMateriaRecord; },
    0, {}, 0,
    {{
        {0x278, {0x85, 0xFF, 0x74, 0x4B, 0x48, 0x8B, 0xCF, 0xEB, 0xE1, 0x41, 0x8B, 0xCF, 0xE8}, {0x41, 0x8B, 0xD7}, 5, 0},
        {0x16, {0x0B, 0xFE, 0x48, 0x2B, 0xE0, 0x8B, 0xD9, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xE8}, {0x48, 0x8D, 0x54}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedRefreshCostumeIcon104{
    "OnAutoSettingSetupItem", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C}, {},
    [] { return Binding::refreshCostumeIcon; },
    0, {}, 0,
    {{
        {0x173, {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0x23A, {0x00, 0x75, 0x09, 0x33, 0xD2, 0xE8, 0x2C, 0x50, 0x03, 0x00, 0xEB, 0x05, 0xE8}, {0x48, 0x8B, 0x9B}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedSelectListItem104{
    "OnCradDeckListPressedItem", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0xB8, 0x30}, {},
    [] { return Binding::selectListItem; },
    0, {}, 0,
    {{
        {0x137, {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0xD2, {0xC6, 0x44, 0x24, 0x20, 0x00, 0x48, 0x8B, 0x89, 0xF0, 0x03, 0x00, 0x00, 0xE8}, {0xEB, 0x49, 0x48}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedLoadMateriaRecord104{
    "GetMateriaParam", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x4C, 0x89, 0x44, 0x24, 0x18, 0x55, 0x56, 0x57}, {},
    [] { return Binding::loadMateriaRecord; },
    0, {}, 0,
    {{
        {0x278, {0x85, 0xFF, 0x74, 0x4B, 0x48, 0x8B, 0xCF, 0xEB, 0xE1, 0x41, 0x8B, 0xCF, 0xE8}, {0x41, 0x8B, 0xD7}, 5, 0},
        {0x22, {0xE8, 0x25, 0x26, 0x43, 0xFD, 0x48, 0x8D, 0x54, 0x24, 0x20, 0x8B, 0xCB, 0xE8}, {0x48, 0x8D, 0x4C}, 5, 0},
        {0x67, {0x74, 0x57, 0x48, 0x8B, 0x90, 0xDC, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xCB, 0xE8}, {0x8B, 0x97, 0xE4}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedPreviewDestroyRequest104{
    "OnMateriaEditListSetupItem", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48}, {},
    [] { return Binding::previewDestroyRequest; },
    0, {}, 0,
    {{
        {0x20E, {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86}, 5, 0},
        {0x7B, {0x03, 0x00, 0x41, 0x8A, 0xD6, 0x48, 0x8D, 0x8D, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}, 5, 0},
        {0x3CB, {0x87, 0xA4, 0x20, 0x00, 0x00, 0x41, 0x89, 0x87, 0xAC, 0x20, 0x00, 0x00, 0xE8}, {0x48, 0x85, 0xDB}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedTickMenuPreview104{
    "UpdateMenu", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0xB8, 0x20, 0x00, 0x00, 0x00, 0xE8, 0xE8}, {},
    [] { return Binding::tickMenuPreview; },
    0, {}, 0,
    {{
        {0x6E, {0x10, 0x44, 0x24, 0x38, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0x2D, {0x8B, 0xC8, 0xC5, 0xF8, 0x28, 0x74, 0x24, 0x20, 0x48, 0x83, 0xC4, 0x38, 0xE9}, {0xCC, 0xCC, 0x48}, 5, 0},
        {0x4D, {0xE8, 0x2A, 0x7A, 0xA6, 0x00, 0x48, 0x8B, 0x8B, 0xE0, 0x00, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x8B}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedAllocateArmorStat104{
    "IsAIActionStatusRecast", 0,
    {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89}, {},
    [] { return Binding::allocateArmorStat; },
    0, {}, 0,
    {{
        {0xD2, {0xE8, 0xC9, 0x66, 0xE7, 0x00, 0x48, 0x8D, 0x55, 0xF0, 0x49, 0x8B, 0xCE, 0xE8}, {0x48, 0x8B, 0x4D}, 5, 0},
        {0x8E, {0x45, 0x00, 0x84, 0xC0, 0x74, 0x44, 0x49, 0x8B, 0xD6, 0x48, 0x8B, 0xCF, 0xE8}, {0x8A, 0xD8, 0x48}, 5, 0},
        {0xCE, {0x8B, 0x54, 0x24, 0x60, 0x4C, 0x8D, 0x44, 0x24, 0x20, 0x48, 0x8B, 0xCF, 0xE8}, {0x48, 0x8B, 0x56}, 5, 0},
        {0x58, {0x89, 0x44, 0x24, 0x20, 0x48, 0x8D, 0x54, 0x24, 0x58, 0x48, 0x8B, 0xCB, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0x2B, {0xEA, 0x49, 0x8B, 0xF8, 0x48, 0x8D, 0x54, 0x24, 0x30, 0x48, 0x8B, 0xF1, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedCalculateCharacterStats104{
    "OnArmorMateriaPressedItem", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0xB8, 0x30}, {},
    [] { return Binding::calculateCharacterStats; },
    0, {}, 0,
    {{
        {0x137, {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0x258, {0x90, 0x04, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x08, 0x40, 0x8A, 0xD7, 0xE8}, {0x48, 0x8B, 0xCB}, 5, 0},
        {0x2C, {0x14, 0xFF, 0x48, 0x85, 0xC0, 0x74, 0x0A, 0x33, 0xD2, 0x48, 0x8B, 0xC8, 0xE8}, {0x8A, 0xD3, 0x48}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedGetMenuWorld104{
    "OnBeginOverlap", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41}, {},
    [] { return Binding::getMenuWorld; },
    0, {}, 0,
    {{
        {0x345, {0x8B, 0x45, 0x8B, 0x44, 0x88, 0x64, 0x24, 0x28, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x9C}, 5, 0},
        {0x2CF, {0x24, 0x50, 0xC5, 0x7B, 0x11, 0x4C, 0x24, 0x50, 0x89, 0x74, 0x24, 0x58, 0xE8}, {0x4D, 0x85, 0xF6}, 5, 0},
        {0x3DF, {0x50, 0x48, 0x8D, 0x8D, 0xC0, 0x00, 0x00, 0x00, 0x48, 0x89, 0x45, 0x40, 0xE8}, {0x8B, 0x08, 0x89}, 5, 0},
        {0x27, {0x5A, 0xFB, 0xFF, 0x4C, 0x8B, 0xC3, 0x48, 0x8B, 0xD7, 0x48, 0x8B, 0xC8, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0x55, {0xE0, 0x4D, 0x85, 0xFF, 0x75, 0x1E, 0x84, 0xC0, 0x74, 0x09, 0x8A, 0xC8, 0xE8}, {0xEB, 0x05, 0xE8}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedReadSave104{
    "OnSaveDataClicked", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0xB8, 0x20, 0x00, 0x00, 0x00, 0xE8, 0x78}, {},
    [] { return Binding::readSave; },
    0, {}, 0,
    {{
        {0xCD, {0x8B, 0x81, 0x00, 0x01, 0x00, 0x00, 0x89, 0x98, 0x44, 0x03, 0x00, 0x00, 0xE8}, {0xC7, 0x87, 0x00}, 5, 0},
        {0x63, {0x24, 0x20, 0x44, 0x8A, 0xCB, 0x48, 0x8B, 0x89, 0x00, 0x01, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x4C}, 5, 0},
        {0x94, {0x80, 0xBE, 0x90, 0x01, 0x00, 0x00, 0x00, 0x75, 0x0F, 0x49, 0x8B, 0xCE, 0xE8}, {0x41, 0x89, 0x86}, 5, 0},
        {0x50, {0x4C, 0x8D, 0x43, 0x08, 0x49, 0x8B, 0xCA, 0x48, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x0F}, 5, 0},
        {0x229, {0xCF, 0x48, 0xC7, 0x87, 0xB0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x03}, 5, 0},
        {0x16, {0x2D, 0x01, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0xD9, 0x48, 0x83, 0xC1, 0x08, 0xE8}, {0xF0, 0xFF, 0x8B}, 5, 0},
        {0x893, {0x84, 0x08, 0x91, 0x01, 0x00, 0x00, 0x02, 0xEB, 0x37, 0x49, 0x8B, 0xCE, 0xE8}, {0x49, 0x8B, 0x46}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedWriteSave104{
    "OnSaveDataClicked", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0xB8, 0x20, 0x00, 0x00, 0x00, 0xE8, 0x78}, {},
    [] { return Binding::writeSave; },
    0, {}, 0,
    {{
        {0xCD, {0x8B, 0x81, 0x00, 0x01, 0x00, 0x00, 0x89, 0x98, 0x44, 0x03, 0x00, 0x00, 0xE8}, {0xC7, 0x87, 0x00}, 5, 0},
        {0x63, {0x24, 0x20, 0x44, 0x8A, 0xCB, 0x48, 0x8B, 0x89, 0x00, 0x01, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x4C}, 5, 0},
        {0x94, {0x80, 0xBE, 0x90, 0x01, 0x00, 0x00, 0x00, 0x75, 0x0F, 0x49, 0x8B, 0xCE, 0xE8}, {0x41, 0x89, 0x86}, 5, 0},
        {0x50, {0x4C, 0x8D, 0x43, 0x08, 0x49, 0x8B, 0xCA, 0x48, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x0F}, 5, 0},
        {0x229, {0xCF, 0x48, 0xC7, 0x87, 0xB0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xE8}, {0x48, 0x8B, 0x03}, 5, 0},
        {0x16, {0x2D, 0x01, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0xD9, 0x48, 0x83, 0xC1, 0x08, 0xE8}, {0xF0, 0xFF, 0x8B}, 5, 0},
        {0x8BA, {0xBC, 0x08, 0x91, 0x01, 0x00, 0x00, 0x02, 0x74, 0x13, 0x49, 0x8B, 0xCE, 0xE8}, {0x49, 0x8B, 0xCE}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedAccumulateMateriaEffects104{
    "BPSetPlayerExperience", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::accumulateMateriaEffects; },
    0, {}, 0,
    {{
        {0x165, {0xF0, 0x8A, 0x4D, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0x23, {0xC0, 0x74, 0x0E, 0x44, 0x8B, 0xC2, 0x48, 0x8B, 0xC8, 0x41, 0x8A, 0xD1, 0xE8}, {0x48, 0x83, 0xC4}, 5, 0},
        {0x1CE, {0x7C, 0x01, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x30, 0xE8}, {0x41, 0x8B, 0x86}, 5, 0},
        {0x11FD, {0xCC, 0xE8, 0x7D, 0xFE, 0x8C, 0x00, 0x48, 0x8B, 0xD3, 0x49, 0x8B, 0xCE, 0xE8}, {0x03, 0xFE, 0xEB}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedAccumulateMateriaSecondaryStats104{
    "BPSetPlayerExperience", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::accumulateMateriaSecondaryStats; },
    0, {}, 0,
    {{
        {0x165, {0xF0, 0x8A, 0x4D, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0x23, {0xC0, 0x74, 0x0E, 0x44, 0x8B, 0xC2, 0x48, 0x8B, 0xC8, 0x41, 0x8A, 0xD1, 0xE8}, {0x48, 0x83, 0xC4}, 5, 0},
        {0x1CE, {0x7C, 0x01, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x30, 0xE8}, {0x41, 0x8B, 0x86}, 5, 0},
        {0x11F2, {0xD8, 0xE8, 0xF0, 0xFC, 0x8C, 0x00, 0x48, 0x8B, 0xD3, 0x49, 0x8B, 0xCC, 0xE8}, {0x48, 0x8B, 0xD3}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedAccumulateMateriaStats104{
    "BPSetPlayerExperience", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::accumulateMateriaStats; },
    0, {}, 0,
    {{
        {0x165, {0xF0, 0x8A, 0x4D, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0x23, {0xC0, 0x74, 0x0E, 0x44, 0x8B, 0xC2, 0x48, 0x8B, 0xC8, 0x41, 0x8A, 0xD1, 0xE8}, {0x48, 0x83, 0xC4}, 5, 0},
        {0x1CE, {0x7C, 0x01, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x30, 0xE8}, {0x41, 0x8B, 0x86}, 5, 0},
        {0x11E7, {0x09, 0x00, 0x00, 0x48, 0x8B, 0xD0, 0x49, 0x8B, 0xCE, 0x48, 0x8B, 0xD8, 0xE8}, {0x48, 0x8B, 0xD3}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedInsertArmorStat104{
    "BPSetPlayerExperience", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::insertArmorStat; },
    0, {}, 0,
    {{
        {0x165, {0xF0, 0x8A, 0x4D, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0x23, {0xC0, 0x74, 0x0E, 0x44, 0x8B, 0xC2, 0x48, 0x8B, 0xC8, 0x41, 0x8A, 0xD1, 0xE8}, {0x48, 0x83, 0xC4}, 5, 0},
        {0x1CE, {0x7C, 0x01, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x30, 0xE8}, {0x41, 0x8B, 0x86}, 5, 0},
        {0x11F2, {0xD8, 0xE8, 0xF0, 0xFC, 0x8C, 0x00, 0x48, 0x8B, 0xD3, 0x49, 0x8B, 0xCC, 0xE8}, {0x48, 0x8B, 0xD3}, 5, 0},
        {0x166, {0x48, 0x89, 0x74, 0x24, 0x28, 0x48, 0x8B, 0xCB, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x63, 0x4D}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedMergeArmorStats104{
    "BPSetPlayerExperience", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::mergeArmorStats; },
    0, {}, 0,
    {{
        {0x165, {0xF0, 0x8A, 0x4D, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0x23, {0xC0, 0x74, 0x0E, 0x44, 0x8B, 0xC2, 0x48, 0x8B, 0xC8, 0x41, 0x8A, 0xD1, 0xE8}, {0x48, 0x83, 0xC4}, 5, 0},
        {0x1CE, {0x7C, 0x01, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0x48, 0x8D, 0x54, 0x24, 0x30, 0xE8}, {0x41, 0x8B, 0x86}, 5, 0},
        {0x1281, {0x8B, 0xD7, 0x48, 0x8D, 0x9E, 0x40, 0x20, 0x00, 0x00, 0x48, 0x8B, 0xCB, 0xE8}, {0x49, 0x8B, 0xD4}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedMergeDerivedStats104{
    "OnArmorMateriaPressedItem", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0xB8, 0x30}, {},
    [] { return Binding::mergeDerivedStats; },
    0, {}, 0,
    {{
        {0x137, {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0x258, {0x90, 0x04, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x08, 0x40, 0x8A, 0xD7, 0xE8}, {0x48, 0x8B, 0xCB}, 5, 0},
        {0x2C, {0x14, 0xFF, 0x48, 0x85, 0xC0, 0x74, 0x0A, 0x33, 0xD2, 0x48, 0x8B, 0xC8, 0xE8}, {0x8A, 0xD3, 0x48}, 5, 0},
        {0x40F, {0x83, 0xF8, 0x04, 0x00, 0x00, 0x48, 0x8D, 0x8B, 0x90, 0x04, 0x00, 0x00, 0xE8}, {0x4C, 0x8D, 0x83}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedClassifyFieldOutfitChange104{
    "OnScrollBoxMemberSetupItem", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::classifyFieldOutfitChange; },
    0, {}, 0,
    {{
        {0x22F, {0xE8, 0x66, 0x74, 0x97, 0xFC, 0x48, 0x85, 0xC0, 0x74, 0x1C, 0x48, 0x8D, 0x0D}, {0xC7, 0x40, 0x08}, 7, 1513},
        {0x702, {0x4C, 0x8B, 0xB8, 0x88, 0x02, 0x00, 0x00, 0x4D, 0x85, 0xFF, 0x74, 0x50, 0xE8}, {0x49, 0x8B, 0x4F}, 5, 0},
        {0x19, {0x8B, 0x05, 0x04, 0x7A, 0x9C, 0x07, 0x33, 0xC9, 0x48, 0x85, 0xC0, 0x0F, 0x84}, {0x48, 0x81, 0xC4}, 6, 0},
        {0x4E, {0x05, 0x59, 0x5D, 0x4B, 0xFE, 0x48, 0x89, 0x44, 0x24, 0x50, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x44}, 7, 0},
        {0x15, {0xFE, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0x09, 0x48, 0x85, 0xC9, 0x74, 0x05, 0xE8}, {0x48, 0x83, 0xC4}, 5, 0},
        {0x2D, {0x48, 0x8B, 0xCF, 0xE8, 0x39, 0x93, 0x1E, 0x01, 0x33, 0xF6, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x07}, 7, 3449},
        {0xE7, {0xFF, 0xFF, 0xE8, 0xC6, 0x75, 0x01, 0x00, 0xE8, 0x05, 0x4D, 0x67, 0xFE, 0xE8}, {0xE8, 0xF3, 0xA2}, 5, 0},
        {0x2C, {0x10, 0xE4, 0xB3, 0xFC, 0x48, 0x85, 0xC0, 0x74, 0x0B, 0x48, 0x8B, 0xC8, 0xE8}, {0x48, 0x8B, 0xD8}, 5, 0},
        {0xD1, {0xF0, 0x48, 0x85, 0xC0, 0x74, 0x46, 0x48, 0x8D, 0x4E, 0x20, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x06}, 7, 1137},
        {0xAE, {0x3B, 0xEE, 0x74, 0x2D, 0x33, 0xFF, 0x48, 0x8B, 0xD3, 0x48, 0x8B, 0xCD, 0xE8}, {0x80, 0x7D, 0x00}, 5, 0},
        {0x90C, {0xFF, 0xFF, 0x48, 0x8B, 0x08, 0x48, 0x89, 0x4E, 0x34, 0x48, 0x8B, 0xCE, 0xE8}, {0x0F, 0xB6, 0xC8}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedTickFieldOutfitJob104{
    "OnScrollBoxMemberSetupItem", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41}, {},
    [] { return Binding::tickFieldOutfitJob; },
    0, {}, 0,
    {{
        {0x22F, {0xE8, 0x66, 0x74, 0x97, 0xFC, 0x48, 0x85, 0xC0, 0x74, 0x1C, 0x48, 0x8D, 0x0D}, {0xC7, 0x40, 0x08}, 7, 1513},
        {0x702, {0x4C, 0x8B, 0xB8, 0x88, 0x02, 0x00, 0x00, 0x4D, 0x85, 0xFF, 0x74, 0x50, 0xE8}, {0x49, 0x8B, 0x4F}, 5, 0},
        {0x19, {0x8B, 0x05, 0x04, 0x7A, 0x9C, 0x07, 0x33, 0xC9, 0x48, 0x85, 0xC0, 0x0F, 0x84}, {0x48, 0x81, 0xC4}, 6, 0},
        {0x4E, {0x05, 0x59, 0x5D, 0x4B, 0xFE, 0x48, 0x89, 0x44, 0x24, 0x50, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x44}, 7, 0},
        {0x15, {0xFE, 0x48, 0x2B, 0xE0, 0x48, 0x8B, 0x09, 0x48, 0x85, 0xC9, 0x74, 0x05, 0xE8}, {0x48, 0x83, 0xC4}, 5, 0},
        {0x2D, {0x48, 0x8B, 0xCF, 0xE8, 0x39, 0x93, 0x1E, 0x01, 0x33, 0xF6, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x07}, 7, 3449},
        {0xE7, {0xFF, 0xFF, 0xE8, 0xC6, 0x75, 0x01, 0x00, 0xE8, 0x05, 0x4D, 0x67, 0xFE, 0xE8}, {0xE8, 0xF3, 0xA2}, 5, 0},
        {0x2C, {0x10, 0xE4, 0xB3, 0xFC, 0x48, 0x85, 0xC0, 0x74, 0x0B, 0x48, 0x8B, 0xC8, 0xE8}, {0x48, 0x8B, 0xD8}, 5, 0},
        {0xD1, {0xF0, 0x48, 0x85, 0xC0, 0x74, 0x46, 0x48, 0x8D, 0x4E, 0x20, 0x48, 0x8D, 0x05}, {0x48, 0x89, 0x06}, 7, 1137},
        {0xAE, {0x3B, 0xEE, 0x74, 0x2D, 0x33, 0xFF, 0x48, 0x8B, 0xD3, 0x48, 0x8B, 0xCD, 0xE8}, {0x80, 0x7D, 0x00}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedPreviewCopy104{
    "OnMateriaEditListSetupItem", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48}, {},
    [] { return Binding::previewCopy; },
    0, {}, 0,
    {{
        {0x20E, {0x07, 0x00, 0x00, 0x8A, 0x96, 0x91, 0x05, 0x00, 0x00, 0x8A, 0x0C, 0x08, 0xE8}, {0x4C, 0x63, 0x86}, 5, 0},
        {0x7B, {0x03, 0x00, 0x41, 0x8A, 0xD6, 0x48, 0x8D, 0x8D, 0x60, 0x0B, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x4C}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedPreviewDestroy104{
    "OnListCompareItem", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C}, {},
    [] { return Binding::previewDestroy; },
    0, {}, 0,
    {{
        {0x173, {0x48, 0x8B, 0x55, 0x28, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0xB1C, {0xE8, 0xCF, 0xB4, 0xE3, 0xFC, 0x48, 0x8D, 0x8D, 0xC0, 0x23, 0x00, 0x00, 0xE8}, {0x48, 0x8D, 0x8D}, 5, 0},
    }},
};

constexpr NamedNativeCall kNamedPreviewExportStats104{
    "OnArmorMateriaSelectedIndexChanged", 0,
    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0xB8, 0x30}, {},
    [] { return Binding::previewExportStats; },
    0, {}, 0,
    {{
        {0x137, {0x8B, 0x54, 0x24, 0x20, 0x40, 0x0F, 0x95, 0xC7, 0x48, 0x01, 0x7B, 0x20, 0xE8}, {0x48, 0x8B, 0x5C}, 5, 0},
        {0x3A6, {0x24, 0x28, 0x8B, 0x86, 0xB0, 0x07, 0x00, 0x00, 0x89, 0x44, 0x24, 0x20, 0xE8}, {0x48, 0x8B, 0x06}, 5, 0},
        {0xAA, {0x00, 0x89, 0x74, 0x24, 0x28, 0x89, 0x44, 0x24, 0x20, 0xC5, 0xF8, 0x77, 0xE8}, {0xEB, 0x39, 0x3C}, 5, 0},
        {0x246, {0x63, 0x00, 0x48, 0x8D, 0x95, 0x58, 0x0B, 0x00, 0x00, 0x49, 0x8B, 0xCE, 0xE8}, {0x48, 0x8D, 0x4C}, 5, 0},
    }},
};

struct VersionedNamedCall {
    const NamedNativeCall* common;
    const NamedNativeCall* rebirth104;
};

constexpr VersionedNamedCall kNamedOverrides104[] = {
    {&kNamedLookupAccessoryEffects, &kNamedLookupAccessoryEffects104},
    {&kNamedPlayWidgetAnimation, &kNamedPlayWidgetAnimation104},
    {&kNamedConstructName, &kNamedConstructName104},
    {&kNamedNameToString, &kNamedNameToString104},
    {&kNamedDestroyString, &kNamedDestroyString104},
    {&kNamedEquipmentFindWidget, &kNamedEquipmentFindWidget104},
    {&kNamedConstructMateriaRecord, &kNamedConstructMateriaRecord104},
    {&kNamedRefreshCostumeIcon, &kNamedRefreshCostumeIcon104},
    {&kNamedSelectListItem, &kNamedSelectListItem104},
    {&kNamedLoadMateriaRecord, &kNamedLoadMateriaRecord104},
    {&kNamedPreviewDestroyRequest, &kNamedPreviewDestroyRequest104},
    {&kNamedTickMenuPreview, &kNamedTickMenuPreview104},
    {&kNamedAllocateArmorStat, &kNamedAllocateArmorStat104},
    {&kNamedCalculateCharacterStats, &kNamedCalculateCharacterStats104},
    {&kNamedGetMenuWorld, &kNamedGetMenuWorld104},
    {&kNamedReadSave, &kNamedReadSave104},
    {&kNamedWriteSave, &kNamedWriteSave104},
    {&kNamedAccumulateMateriaEffects, &kNamedAccumulateMateriaEffects104},
    {&kNamedAccumulateMateriaSecondaryStats, &kNamedAccumulateMateriaSecondaryStats104},
    {&kNamedAccumulateMateriaStats, &kNamedAccumulateMateriaStats104},
    {&kNamedInsertArmorStat, &kNamedInsertArmorStat104},
    {&kNamedMergeArmorStats, &kNamedMergeArmorStats104},
    {&kNamedMergeDerivedStats, &kNamedMergeDerivedStats104},
    {&kNamedClassifyFieldOutfitChange, &kNamedClassifyFieldOutfitChange104},
    {&kNamedTickFieldOutfitJob, &kNamedTickFieldOutfitJob104},
    {&kNamedPreviewCopy, &kNamedPreviewCopy104},
    {&kNamedPreviewDestroy, &kNamedPreviewDestroy104},
    {&kNamedPreviewExportStats, &kNamedPreviewExportStats104},
};

void* ResolveNamedCallAddress(const NamedNativeCall& common) {
    const auto* selected = &common;
    if (legacyRuntime) {
        for (const auto& entry : kNamedOverrides104) {
            if (entry.common == &common) {
                selected = entry.rebirth104;
                break;
            }
        }
    }
    const auto& binding = *selected;
    constexpr std::size_t branchSize = 5;
    const auto& prefix = binding.argumentBytes;
    const auto& suffix = binding.returnBytes;
    const auto branchOffset = legacyRuntime && binding.branchOffset104
        ? binding.branchOffset104 : binding.branchOffset;
    const auto next = branchOffset + branchSize;
    const bool tailJump = prefix.back() == 0xE9;
    const auto target = FindRegisteredNative(binding.name, branchOffset ? next + (tailJump ? 0 : suffix.size()) : prefix.size(),
        [&](std::uintptr_t wrapper, const ImageSection& code, const ImageSection& readOnly) -> std::uintptr_t {
            auto resolved = wrapper;
            std::int32_t displacement;
            if (!branchOffset) {
                if (std::memcmp(reinterpret_cast<const void*>(wrapper), prefix.data(), prefix.size())) return 0;
            } else {
                const auto* branch = reinterpret_cast<const std::byte*>(wrapper + branchOffset);
                if (std::memcmp(branch - (prefix.size() - 1), prefix.data(), prefix.size()) ||
                    (!tailJump && std::memcmp(branch + branchSize, suffix.data(), suffix.size()))) {
                    return 0;
                }
                std::memcpy(&displacement, branch + 1, sizeof(displacement));
                resolved = wrapper + next + displacement;
                const auto& callee = binding.calleeBytes;
                if (!code.Contains(resolved, binding.calleeOffset + callee.size()) ||
                    (callee.front() && std::memcmp(reinterpret_cast<const void*>(resolved + binding.calleeOffset),
                                                   callee.data(), callee.size()))) {
                    return 0;
                }
            }
            for (const auto& hop : binding.hops) {
                if (!hop.offset) break;
                const auto end = hop.offset + hop.instructionSize;
                const bool hopIsTailJump = hop.prefix.back() == 0xE9;
                if (!code.Contains(resolved, end + (hopIsTailJump ? 0 : hop.suffix.size()))) return 0;
                const auto* call = reinterpret_cast<const std::byte*>(resolved + end - branchSize);
                if (std::memcmp(call - (hop.prefix.size() - 1), hop.prefix.data(), hop.prefix.size()) ||
                    (!hopIsTailJump && std::memcmp(call + branchSize, hop.suffix.data(), hop.suffix.size()))) {
                    return 0;
                }
                std::memcpy(&displacement, call + 1, sizeof(displacement));
                resolved += end + displacement;
                if (hop.tableOffsetPlusOne) {
                    const auto slot = resolved + hop.tableOffsetPlusOne - 1;
                    if (!readOnly.Contains(slot, sizeof(resolved))) return 0;
                    std::memcpy(&resolved, reinterpret_cast<const void*>(slot), sizeof(resolved));
                    if (!code.Contains(resolved, 1)) return 0;
                }

            }
            if (binding.pointerTableOffset) {
                const auto slot = resolved + binding.pointerTableOffset;
                if (!readOnly.Contains(slot, sizeof(resolved))) return 0;
                std::memcpy(&resolved, reinterpret_cast<const void*>(slot), sizeof(resolved));
            }
            return code.Contains(resolved, 1) ? resolved : 0;
        });
    const auto verified104 = legacyRuntime && binding.expectedTarget104 != Binding::none
        ? At<std::uintptr_t>(binding.expectedTarget104) : 0;
    const auto accepted = verified104 && target != verified104 ? 0 : target;
    return accepted ? reinterpret_cast<void*>(accepted)
                    : verified104 ? reinterpret_cast<void*>(verified104) : At<void*>(binding.fallback());
}

template<class Function, const NamedNativeCall& binding>
Function ResolveNamedCall() {
    static const auto target = reinterpret_cast<Function>(ResolveNamedCallAddress(binding));
    return target;
}

auto ResolveGetMenuWorld() {
    return ResolveNamedCall<void*(*)(std::uint8_t), kNamedGetMenuWorld>();
}

auto ResolveReadSave() {
    return ResolveNamedCall<void(*)(void*), kNamedReadSave>();
}

auto ResolveWriteSave() {
    return ResolveNamedCall<void(*)(void*), kNamedWriteSave>();
}

auto ResolveEquipmentFindWidget() {
    return ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedEquipmentFindWidget>();
}

auto ResolveResolveWeakObject() {
    return ResolveNamedCall<void*(*)(void*), kNamedResolveWeakObject>();
}

auto ResolveSetWeakObject() {
    return ResolveNamedCall<void(*)(void*, void*), kNamedSetWeakObject>();
}

auto ResolveSpawnPartyActor() {
    return ResolveNamedCall<void*(*)(void*, void*, const void*, const void*, const void*), kNamedSpawnPartyActor>();
}

// Capture original targets while their registered wrappers still contain stock calls.
void ResolveVerifiedCalls104BeforePatching() {
    ResolveNamedCall<void(*)(void*, std::uint8_t), kNamedPreviewBaseline>();
    ResolveNamedCall<void(*)(void*), kNamedPreviewConstruct>();
    ResolveNamedCall<void(*)(void*), kNamedPreviewRecalculate>();
    ResolveNamedCall<void(*)(void*, std::uint64_t, float, int, int, float), kNamedPlayWidgetAnimation>();
    ResolveNamedCall<void(*)(std::uint64_t*, const char*, int), kNamedConstructName>();
    ResolveNamedCall<GameArray<wchar_t>*(*)(const std::uint64_t*, GameArray<wchar_t>*), kNamedNameToString>();
    ResolveNamedCall<void(*)(GameArray<wchar_t>*), kNamedDestroyString>();
    ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedEquipmentFindWidget>();
    ResolveNamedCall<void*(*)(void*), kNamedConstructMateriaRecord>();
    ResolveNamedCall<void(*)(void*), kNamedRefreshCostumeIcon>();
    ResolveNamedCall<void(*)(void*, int, int, std::uint8_t, bool, bool, void*), kNamedSelectListItem>();
    ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedLoadMateriaRecord>();
    ResolveNamedCall<void(*)(void*), kNamedPreviewDestroyRequest>();
    ResolveNamedCall<void(*)(void*), kNamedTickMenuPreview>();
    ResolveNamedCall<void*(*)(void*, StatEntrySlot*), kNamedAllocateArmorStat>();
    ResolveNamedCall<void(*)(void*, std::uint8_t), kNamedCalculateCharacterStats>();
    ResolveNamedCall<void*(*)(std::uint8_t), kNamedGetMenuWorld>();
    ResolveNamedCall<void(*)(void*), kNamedReadSave>();
    ResolveNamedCall<void(*)(void*), kNamedWriteSave>();
    ResolveNamedCall<void(*)(void*, void*), kNamedAccumulateMateriaEffects>();
    ResolveNamedCall<void(*)(void*, void*), kNamedAccumulateMateriaSecondaryStats>();
    ResolveNamedCall<void(*)(void*, void*), kNamedAccumulateMateriaStats>();
    ResolveNamedCall<void*(*)(void*, int*, int, std::byte*, int, void*), kNamedInsertArmorStat>();
    ResolveNamedCall<void(*)(void*, void*), kNamedMergeArmorStats>();
    ResolveNamedCall<void*(*)(void*, void*, const void*), kNamedMergeDerivedStats>();
    ResolveNamedCall<std::uint8_t(*)(void*), kNamedClassifyFieldOutfitChange>();
    ResolveNamedCall<void(*)(void*, void*), kNamedTickFieldOutfitJob>();
    ResolveNamedCall<void(*)(void*, std::uint8_t), kNamedPreviewCopy>();
    ResolveNamedCall<void(*)(void*), kNamedPreviewDestroy>();
    ResolveNamedCall<void(*)(void*, void*), kNamedPreviewExportStats>();
}

void ResolveEquipmentCallbacksBeforePatching() {
    ResolveNamedCall<void(*)(void*, void*, int), kNamedSetupCategory>();
    ResolveNamedCall<void(*)(void*, int), kNamedSelectCategory>();
    ResolveNamedCall<void(*)(void*, int), kNamedPressCategory>();
    ResolveNamedCall<void(*)(void*, void*, int), kNamedSetupPicker>();
    ResolveNamedCall<void(*)(void*, int), kNamedSelectPicker>();
    ResolveNamedCall<void(*)(void*, int), kNamedPressPicker>();
    ResolveNamedCall<void(*)(void*, void*, int), kNamedSetupStatusRow>();
    ResolveNamedCall<void(*)(void*, void*, int), kNamedSetupExpandedStatusRow>();
    ResolveNamedCall<void(*)(void*), kNamedOpenNewGameOptions>();
}

void ResolveChangingRoomCallbacksBeforePatching() {
    ResolveNamedCall<void(*)(void*, int), kNamedBuildChangingRoom>();
    ResolveNamedCall<void(*)(void*, void*, int), kNamedSetupChangingRoomRow>();
    ResolveNamedCall<void(*)(void*, int), kNamedHighlightChangingRoomRow>();
    ResolveNamedCall<void(*)(void*, int), kNamedPressChangingRoomOutfit>();
}

std::wstring ResolveGameText(const wchar_t* text, void* widget) {
    if (text[0] != L'$') {
        return text;
    }
    const bool legacy = legacyRuntime;
    auto* manager = legacy ? Field<void*>(At<void*(*)()>(Binding::localizationManagerStorage)(), 8) : *At<void**>(Binding::localizationManager);
    if (!manager) {
        return {};
    }
    const int length = lstrlenW(text) + 1;
    const GameArray<wchar_t> key{text, length, length};
    auto* slate = widget ? Field<void*>(widget, 0x220) : nullptr;
    const auto contextName = slate ? Field<std::uint64_t>(slate, 0x568) : std::uint64_t{};
    GameArray<wchar_t> context{};
    ResolveNamedCall<GameArray<wchar_t>*(*)(const std::uint64_t*, GameArray<wchar_t>*), kNamedNameToString>()(&contextName, &context);
    const auto lookup = reinterpret_cast<const GameArray<wchar_t>*(*)(void*, const GameArray<wchar_t>*,
        const GameArray<wchar_t>*)>(Field<void**>(manager, 0)[0x50 / 8]);
    const auto* localized = lookup(manager, &key, &context);
    std::wstring result;
    if (localized && localized->data && localized->data[0] != L'$' &&
        localized->count > 1 && localized->count < 4096) {
        result.assign(localized->data, localized->count - 1);
    }
    ResolveNamedCall<void(*)(GameArray<wchar_t>*), kNamedDestroyString>()(&context);
    return result;
}

void SetText(void* label, const GameArray<wchar_t>& text) {
    if (label) {
        ResolveNamedCall<void(*)(void*, const GameArray<wchar_t>*), kNamedSetLabelText>()(label, &text);
    }
}

void SetEquipmentManualText(void* widget, GameArray<wchar_t>* source) {
    const auto setText = ResolveNamedCall<void(*)(void*, GameArray<wchar_t>*), kNamedSetEquipmentManualLabel>();
    constexpr wchar_t key[] = L"$menu_Manual_END2_Base_MateriaAndEquip_Text_04";
    if (source->count == static_cast<int>(std::size(key)) && source->data &&
        std::wmemcmp(source->data, key, std::size(key)) == 0) {
        auto text = ResolveGameText(key, widget);
        if (!text.empty()) {
            text += L"\n\n<color=yellow>FITS</color> lets you change outfits. Choose FITS below "
                    L"Accessories and highlight an outfit to see its effects.";
            const int count = static_cast<int>(text.size() + 1);
            const GameArray<wchar_t> replacement{text.data(), count, count};
            ResolveNamedCall<void(*)(GameArray<wchar_t>*, const GameArray<wchar_t>*), kNamedAssignGameString>()(source, &replacement);
        }
    }
    setText(widget, source);
}

void SetVisibility(void* widget, std::uint8_t visibility) {
    if (widget) {
        // The UWidget wrapper forwards one byte through a virtual call.
        // Other classes register SetVisibility with different call sequences.
        constexpr std::uint8_t arguments[] = {
            0x48, 0x39, 0x7b, 0x20, 0x48, 0x8b, 0xce, 0x8a, 0x54, 0x24, 0x30,
            0x40, 0x0f, 0x95, 0xc7, 0x48, 0x01, 0x7b, 0x20, 0x48, 0x8b, 0x06, 0xff, 0x90,
        };
        constexpr std::size_t argumentOffset = 0x5f;
        constexpr auto slotOffset = argumentOffset + sizeof(arguments);
        static const auto slot = FindRegisteredNative("SetVisibility", slotOffset + sizeof(std::uint32_t),
            [&](std::uintptr_t wrapper, const ImageSection&, const ImageSection&) -> std::uintptr_t {
            const auto* instructions = reinterpret_cast<const std::uint8_t*>(wrapper);
            if (std::memcmp(instructions + argumentOffset, arguments, sizeof(arguments))) return 0;
            std::uint32_t displacement;
            std::memcpy(&displacement, instructions + slotOffset, sizeof(displacement));
            return displacement == 0x280 || displacement == 0x288 ? displacement : 0;
        });
        if (!slot && legacyRuntime) return;
        void** vtable = Field<void**>(widget, 0);
        reinterpret_cast<void(*)(void*, std::uint8_t)>(vtable[(slot ? slot : 0x288) / sizeof(void*)])(
            widget, visibility);
    }
}

constexpr std::uint8_t kCollapsed = 1;
constexpr std::uint8_t kHitTestInvisible = 3;
constexpr std::uint8_t kChildrenHitTestVisible = 4;

void SetCostumeIcon(void* icon) {
    if (icon) {
        // The cooked Icon_Item widget stores U_Icon_Costume here.
        constexpr int costumeIcon = 4;
        SetVisibility(icon, kHitTestInvisible);
        ResolveNamedCall<void(*)(void*), kNamedRefreshCostumeIcon>()(icon);
        if (auto* itemList = Field<void*>(icon, 0x420)) {
            SetVisibility(itemList, kHitTestInvisible);
            ResolveNamedCall<void(*)(void*, int), kNamedSelectIcon>()(itemList, costumeIcon);
        }
    }
}

enum class OutfitRequirement { Default, KeyItem, StoryFlag, Loveless, Flashback };

constexpr char kCloudFlashback[] = "PC0000_04_Cloud_ZackCostume";
constexpr char kCloudFlashbackDirty[] = "PC0000_12_Cloud_ZackCostumeDirty";
constexpr wchar_t kFirstClass[] = L"SOLDIER: First Class";
constexpr wchar_t kCloudFlashbackDescription[] =
    L"The uniform Cloud remembers wearing on the road to Nibelheim, five years ago. His orders were to inspect the reactor alongside Sephiroth.";

struct CostumeLabel {
    const char* spec;
    GameArray<wchar_t> text;
    std::uint8_t player;
    bool isDefault;
    const char* portrait;
    const wchar_t* description;
    bool useModelFallback;
    OutfitRequirement unlock = OutfitRequirement::Default;
    const char* unlockId = nullptr;
    int beachwearGroup = 0;
};

constexpr CostumeLabel kExSoldier{"PC0000_00_Cloud_Standard", GameText(L"$costume_change_0000_00"),
    0, true, "Cloud_01", L"$costume_change_0000_00_help", false};

constexpr CostumeLabel kCostumeLabels[] = {
    kExSoldier,
    {kCloudFlashback, GameText(kFirstClass), 0, true, "", kCloudFlashbackDescription, false, OutfitRequirement::Flashback},
    {kCloudFlashbackDirty, kExSoldier.text, 0, true, kExSoldier.portrait, kExSoldier.description, false, OutfitRequirement::Flashback},
    {"PC0000_09_Cloud_CostaClothing", GameText(L"Ocean Chocobo"), 0, false, "Cloud_02", L"$keyitem_CostaClothes_card_help", false, OutfitRequirement::KeyItem, "key_CostaClothes_card", 1},
    {"PC0000_10_Cloud_CostaClothing2", GameText(L"Wild Surf"), 0, false, "Cloud_03", L"$keyitem_CostaClothes_shooting_help", false, OutfitRequirement::KeyItem, "key_CostaClothes_shooting", 2},
    {"PC0000_08_Cloud_SoldierNoHelmet", GameText(L"$costume_change_0000_08"), 0, false, "Cloud_05", L"$costume_change_0000_08_help", false, OutfitRequirement::StoryFlag, "stfStory2250_CORLM_Ch07_Parent"},
    {"PC0000_07_Cloud_Soldier", GameText(L"$costume_change_0000_08"), 0, false, "Cloud_05", L"$costume_change_0000_08_help", true, OutfitRequirement::StoryFlag, "stfStory2250_CORLM_Ch07_Parent"},
    {"PC0001_00_Barret_Standard", GameText(L"$costume_change_0001_00"), 1, true, "Barret_01", L"$costume_change_0001_00_help", false},
    {"PC0001_03_Barret_Sailor", GameText(L"$costume_change_0001_03"), 1, false, "Barret_02", L"$costume_change_0001_03_help", false, OutfitRequirement::StoryFlag, "stfStory2100_Ch06_Parent_End"},
    {"PC0002_00_Tifa_Standard", GameText(L"$costume_change_0002_00"), 2, true, "Tifa_01", L"$costume_change_0002_00_help", false},
    {"PC0002_08_Tifa_CostaClothing", GameText(L"Majestic Glamour"), 2, false, "Tifa_02", L"$keyitem_CostaClothes_bike_help", false, OutfitRequirement::KeyItem, "key_CostaClothes_bike", 1},
    {"PC0002_09_Tifa_CostaClothing2", GameText(L"Shining Spirit"), 2, false, "Tifa_03", L"$keyitem_CostaClothes_photo_help", false, OutfitRequirement::KeyItem, "key_CostaClothes_photo", 2},
    {"PC0002_06_Tifa_SoldierNoHelmet", GameText(L"$costume_change_0002_06"), 2, false, "Tifa_04", L"$costume_change_0002_06_help", false, OutfitRequirement::StoryFlag, "stfStory2250_CORLM_Ch07_Parent"},
    {"PC0002_05_Tifa_Soldier", GameText(L"$costume_change_0002_06"), 2, false, "Tifa_04", L"$costume_change_0002_06_help", true, OutfitRequirement::StoryFlag, "stfStory2250_CORLM_Ch07_Parent"},
    {"PC0003_00_Aerith_Standard", GameText(L"$costume_change_0003_00"), 3, true, "Aerirth_01", L"$costume_change_0003_00_help", false},
    {"PC0003_07_Aerith_CostaClothing", GameText(L"Floral Delight"), 3, false, "Aerirth_02", L"$keyitem_CostaClothes_dribble_help", false, OutfitRequirement::KeyItem, "key_CostaClothes_dribble", 1},
    {"PC0003_08_Aerith_CostaClothing2", GameText(L"Pink Mermaid"), 3, false, "Aerirth_03", L"$keyitem_CostaClothes_detective_help", false, OutfitRequirement::KeyItem, "key_CostaClothes_detective", 2},
    {"PC0003_06_Aerith_SoldierNoHelmet", GameText(L"$costume_change_0003_06"), 3, false, "Aerirth_04", L"$costume_change_0003_06_help", false, OutfitRequirement::StoryFlag, "stfStory2250_CORLM_Ch07_Parent"},
    {"PC0003_05_Aerith_Soldier", GameText(L"$costume_change_0003_06"), 3, false, "Aerirth_04", L"$costume_change_0003_06_help", true, OutfitRequirement::StoryFlag, "stfStory2250_CORLM_Ch07_Parent"},
    {"PC0004_00_RedXIII_Standard", GameText(L"$costume_change_0004_00"), 4, true, "RedXIII_01", L"$costume_change_0004_00_help", false},
    {"PC0005_00_Yuffie_Standard", GameText(L"$costume_change_0005_00"), 5, true, "Yuffie_01", L"$costume_change_0005_00_help", false},
    {"PC0005_01_Yuffie_Moogle", GameText(L"$costume_change_0005_01"), 5, false, "Yuffie_02", L"$costume_change_0005_01_help", false, OutfitRequirement::StoryFlag, "stfStory2250_CORLM_Ch07_Parent"},
    {"PC0005_03_Yuffie_CostaClothing", GameText(L"Summer Orange"), 5, false, "Yuffie_03", L"$costume_change_0005_03_help", false, OutfitRequirement::StoryFlag, "stfStory2100_Ch06_Parent_End"},
    {"PC0007_00_CaitSith_Standard", GameText(L"$costume_change_0006_00"), 6, true, "CaitSith_01", L"$costume_change_0006_00_help", false},
    {"PC0009_00_Zack_Standard", GameText(kFirstClass), player_roster::zack, true, "ZACK_FIRST_CLASS",
        L"The black uniform of a SOLDIER First Class. Zack was just a boy when he left Gongaga for Midgar, determined to earn one of his own.", false},
    {"PC0010_00_Sephiroth_Standard", GameText(L"Shinra's Hero"), player_roster::sephiroth, true, "SHINRAS_HERO",
        L"Silver pauldrons and a long black coat. During the war with Wutai, the mere sight of that silhouette could turn the tide of battle.", false},
    {"PC0000_11_Cloud_Loveless", GameText(L"Alphreid"), 0, false, "LOVELESS_CLOUD", L"Cloud's costume for the wandering hero of LOVELESS.", true, OutfitRequirement::Loveless},
    {"PC0001_04_Barret_Loveless", GameText(L"Dragon King Varvados"), 1, false, "LOVELESS_BARRET", L"Barret's armored costume for the Dragon King in the Gold Saucer production of LOVELESS.", true, OutfitRequirement::Loveless},
    {"PC0002_10_Tifa_Loveless", GameText(L"Loveless Songstress"), 2, false, "LOVELESS_TIFA", L"Tifa's stage costume for Rosa in the Gold Saucer production of LOVELESS.", true, OutfitRequirement::Loveless},
    {"PC0003_09_Aerith_Loveless", GameText(L"Loveless Songstress"), 3, false, "LOVELESS_AERITH", L"Aerith's stage costume for Rosa in the Gold Saucer production of LOVELESS.", true, OutfitRequirement::Loveless},
    {"PC0004_02_RedXIII_Loveless", GameText(L"$keyitem_LovelessClothes_RedXIII"), 4, false, "RedXIII_02", L"$keyitem_LovelessClothes_RedXIII_help", true, OutfitRequirement::Loveless},
    {"PC0005_08_Yuffie_Loveless", GameText(L"Loveless Songstress"), 5, false, "LOVELESS_YUFFIE", L"Yuffie's stage costume for Rosa in the Gold Saucer production of LOVELESS.", true, OutfitRequirement::Loveless},
    {"PC0007_01_CaitSith_Loveless", GameText(L"$keyitem_LovelessClothes_CaitSith"), 6, false, "CaitSith_02", L"$keyitem_LovelessClothes_CaitSith_help", true, OutfitRequirement::Loveless},
    {"PC0005_04_Yuffie_WelcomeDance", GameText(L"$keyitem_WelcomeDance_Yuffie"), 5, false, "Yuffie_04", L"$keyitem_WelcomeDance_Yuffie_help", true, OutfitRequirement::KeyItem, "key_WelcomeDance_Yuffie"},
};

std::uint64_t CostumeSpec(const char* spec) {
    std::uint64_t name{};
    ResolveNamedCall<void(*)(std::uint64_t*, const char*, int), kNamedConstructName>()(&name, spec, 1);
    return name;
}

constexpr std::uint8_t kNoPlayer = 0xFF;

std::uint8_t SelectedPlayer(void* window) {
    const int member = Field<int>(window, 0x7A0);
    const auto* members = Field<const std::uint8_t*>(window, 0x5A0);
    if (!members || member < 0 || member >= Field<int>(window, 0x5A8)) {
        return kNoPlayer;
    }
    return members[member];
}

const CostumeLabel* DefaultCostume(std::uint8_t player) {
    for (const auto& costume : kCostumeLabels) {
        if (costume.player == player && costume.isDefault) return &costume;
    }
    return nullptr;
}

std::uint64_t EquippedSpec(std::uint8_t player) {
    // Use the standard actor for guests without relying on native costume slots.
    if (player_roster::IsGuest(player)) {
        const auto* standard = DefaultCostume(player);
        return standard ? CostumeSpec(standard->spec) : 0;
    }
    std::uint64_t name{};
    ResolveNamedCall<void(*)(std::uint64_t*, void*, std::uint8_t), kNamedGetEquippedCostumeSpec>()(&name, nullptr, player);
    return name;
}

constexpr int kPlayerCount = player_roster::outfitCount;
constexpr int kWeaponPlayerCount = player_roster::weaponAppearanceCount;

using OutfitChoice = outfit_appearance::Choice;

std::uint64_t pendingOutfitWindow{};
OutfitChoice pendingOutfits[kPlayerCount]{};
OutfitChoice customOutfits[kPlayerCount]{};
std::array<outfit_appearance::RestoredFit, kPlayerCount> restoredFits{};
outfit_appearance::Wardrobe<kPlayerCount> wardrobe;
std::array<bool, kPlayerCount> validateLoadedLook{};
constexpr wchar_t kOutfitAppearance[] = L"Outfit Appearance";
constexpr wchar_t kMatchOutfit[] = L"Match Equipped Outfit";

const OutfitChoice& VisibleOutfit(std::uint8_t player, bool menu = false) {
    return wardrobe.Visible(player, customOutfits[player], menu);
}

bool CanWearLook(std::uint8_t player, const OutfitChoice& choice, bool appearance = true);

void ResolveRestoredFit(std::uint8_t player) {
    if (player >= kPlayerCount || !restoredFits[player].pending.Selected()) return;
    const bool applied = restoredFits[player].Resolve(customOutfits[player],
        [player](const OutfitChoice& choice) { return CanWearLook(player, choice, false); });
    Log((std::string(applied ? "Restored saved FIT for player " : "Saved FIT locked for player ") +
         std::to_string(player) + "\r\n").c_str());
}

std::uint64_t fitMateriaGeneration{};
std::array<bool, kPlayerCount> fieldOutfitRebuildPending{};
std::array<bool, kPlayerCount> boothOutfitRebuildPending{};

bool IsMainMenuFitChangeLocked();

bool UsesModelOverride(const OutfitChoice& choice) {
    return choice.custom != 0 || choice.variant < 0;
}

const CostumeLabel* FindCostume(std::uint64_t spec) {
    for (const auto& costume : kCostumeLabels) {
        if (CostumeSpec(costume.spec) == spec) {
            return &costume;
        }
    }
    return nullptr;
}

const CostumeLabel* BeachwearCostume(std::uint8_t player, int group) {
    if (group == 1 || group == 2) {
        for (const auto& costume : kCostumeLabels) {
            if (costume.player == player && costume.beachwearGroup == group) {
                return &costume;
            }
        }
    }
    return nullptr;
}

std::vector<dresscode_catalog::Outfit> importedOutfits;
std::vector<outfit_effects::Effects> importedEffects;
std::vector<dresscode_catalog::Outfit> portraitOnlyOutfits;
std::vector<outfit_effects::Effects> portraitOnlyEffects;
std::vector<std::string> outfitPurchaseKeys;
struct RegisteredWeaponSkin : outfit_effects::WeaponSkin {
    std::string saveKey;
    const stock_weapons::Weapon* vanilla{};
    std::string sourcePlugin;
    std::string unlockKey;
    std::optional<std::size_t> equipment;
    std::uint64_t loadedMesh{};
    bool loadFailed{};
};
std::vector<RegisteredWeaponSkin> weaponSkins;
fits_shop::WeaponSkins equippedWeaponSkins;
fits_shop::WeaponEquipment equippedWeaponItems;
std::array<std::string, std::size(kCostumeLabels)> vanillaPortraitPaths;

outfit_cache::Duplicates packWarnings;

struct NativePakPath {
    const wchar_t* data;
    int length;
    int capacity;
};

struct NativeOutfitMount {
    custom_model_import::ImportedContainer pack;
    std::vector<outfit_effects::Effects> previewEffects;
    std::vector<outfit_effects::WeaponSkin> weaponSkins;
    std::string plugin;
    bool vanillaCatalog = false;
    bool mounted = false;
};

bool IsVanillaDresscodeCatalog(const std::wstring& plugin) {
    return _wcsicmp(plugin.c_str(), L"Dresscode") == 0;
}

std::mutex nativeOutfitMountMutex;
std::unordered_map<std::wstring, NativeOutfitMount> nativeOutfitMounts;
HINSTANCE retrofitsModule = nullptr;

struct LooseStockAppearance {
    std::wstring plugin;
    std::filesystem::path profile;
    std::vector<dresscode_catalog::Outfit> outfits;
    std::vector<dresscode_catalog::Weapon> weapons;
};
std::vector<LooseStockAppearance> looseStockAppearances;

std::wstring StockDigestName(const mod_containers::Sha256Digest& digest) {
    constexpr wchar_t hex[] = L"0123456789abcdef";
    std::wstring name;
    name.reserve(digest.size() * 2);
    for (const auto byte : digest) {
        name += hex[byte >> 4];
        name += hex[byte & 15];
    }
    return name;
}

std::string_view ResourceBytes(HRSRC resource) {
    if (!resource) return {};
    const auto data = LoadResource(retrofitsModule, resource);
    const auto* bytes = static_cast<const char*>(LockResource(data));
    return bytes ? std::string_view(bytes, SizeofResource(retrofitsModule, resource)) : std::string_view{};
}

std::string_view StockResource(unsigned id) {
    return ResourceBytes(FindResourceW(retrofitsModule, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10)));
}

unsigned FindLooseStockRecipe(const std::filesystem::path& toc, const std::filesystem::path& cache,
                              const mod_containers::Sha256Digest& digest, startup::FreshHash& fresh) {
    constexpr unsigned recipes[] = {398, 444, 568, 588, 605, 738, 747, 889, 921, 1041, 1148, 1275, 1651, 2062};
    if (StockResource(recipes[0]).empty()) return 0;
    for (const unsigned id : recipes) {
        const auto recipe = StockResource(id);
        if (recipe.size() < 72 || std::memcmp(recipe.data(), "RFSTOCK1", 8) ||
            std::memcmp(recipe.data() + 8, digest.data(), digest.size())) continue;
        const auto data = startup::DataHash(cache, std::filesystem::path(toc).replace_extension(L".ucas"), &fresh);
        if (std::memcmp(recipe.data() + 40, data.data(), data.size()) == 0) return id;
    }
    return 0;
}

std::wstring LocalStockPlugin(const std::filesystem::path& folder) {
    std::wstring plugin;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        if (!entry.is_regular_file() || entry.path().extension() != L".rfplugin") continue;
        if (!plugin.empty()) throw std::runtime_error("Expected one .rfplugin in the local stock recipe");
        plugin = entry.path().stem().wstring();
    }
    if (plugin.empty()) throw std::runtime_error("Missing .rfplugin in the local stock recipe");
    return plugin;
}

std::vector<mod_containers::StockOutfit> ReadAutomaticStockOutfits(const std::filesystem::path& slot,
                                                                 const std::wstring& plugin) {
    namespace fs = std::filesystem;
    const auto registration = slot / L"appearances.tsv";
    if (!fs::is_regular_file(registration) || fs::file_size(registration) > 64 * 1024) return {};
    std::ifstream input(registration, std::ios::binary);
    std::vector<mod_containers::StockOutfit> outfits;
    const auto prefix = "/Game/RetroFITS/" + fs::path(plugin).u8string() + "/";
    for (std::string line; std::getline(input, line);) {
        if (line.size() <= 4 || line[0] < '0' || line[0] >= '0' + kPlayerCount ||
            line[1] != '\t' || (line[2] != 'W' && line[2] != 'O') ||
            line[3] != '\t' || line.compare(4, prefix.size(), prefix) != 0) return {};
        const auto player = static_cast<std::uint8_t>(line[0] - '0');
        const bool weapon = line[2] == 'W';
        auto mesh = line.substr(4);
        if (std::any_of(outfits.begin(), outfits.end(), [&](const auto& outfit) {
                return outfit.mesh == mesh || (!weapon && !outfit.weapon && outfit.player == player);
            })) return {};
        outfits.push_back({player, std::move(mesh), weapon});
    }
    return input.eof() ? outfits : std::vector<mod_containers::StockOutfit>{};
}

std::filesystem::path PrepareLooseStockOutfits(const std::filesystem::path& toc,
    const std::filesystem::path& mods, const std::wstring& plugin,
    std::vector<dresscode_catalog::Outfit>& outfits, std::vector<dresscode_catalog::Weapon>& weapons,
    bool& recognized, outfit_cache::Trace& trace, const wchar_t* originalName = nullptr) {
    namespace fs = std::filesystem;
    auto data = toc;
    data.replace_extension(L".ucas");
    const auto revision = StockDigestName(startup::DataHash(fits_cache::ArchiveRoot(mods), data)).substr(0, 24);
    // Older caches didn't retain weapon registrations in mixed packs.
    const auto slot = fits_cache::ArchiveRoot(mods) / (plugin + L"-3-" + revision);
    outfit_cache::Entry entry(slot / (plugin + L".utoc"), trace);
    std::vector<mod_containers::StockOutfit> registrations;
    if (entry.Lookup()) {
        try {
            registrations = ReadAutomaticStockOutfits(slot, plugin);
            if (registrations.empty()) entry.Invalid("invalid appearance registrations");
        } catch (const fs::filesystem_error& failure) {
            entry.Invalid(failure.what());
        }
    }
    if (registrations.empty()) {
        const auto output = entry.Stage() / L"output";
        registrations = custom_model_import::PrepareAutomaticStockFitRebirth105(toc, output, plugin, recognized);
        if (!registrations.empty()) {
            entry.RenameStagedArchive(toc);
            std::ofstream report(output / L"appearances.tsv", std::ios::binary);
            for (const auto& registration : registrations) {
                report << unsigned(registration.player) << (registration.weapon ? "\tW\t" : "\tO\t")
                       << registration.mesh << '\n';
            }
            report.close();
            if (!report) throw std::runtime_error("Could not write the automatic stock outfit registrations");
            trace.conversion = "converted";
            entry.Publish(output);
        }
    }
    if (registrations.empty()) {
        trace.conversion = "native";
        return {};
    }
    recognized = true;
    auto label = originalName ? fs::path(originalName).stem().u8string() : toc.stem().u8string();
    if (label.size() > 2 && label.compare(label.size() - 2, 2, "_P") == 0) label.resize(label.size() - 2);
    std::replace(label.begin(), label.end(), '_', ' ');
    for (auto& registration : registrations) {
        if (registration.weapon) {
            weapons.push_back({registration.player, label, std::move(registration.mesh), {}});
            continue;
        }
        dresscode_catalog::Outfit outfit{};
        outfit.player = registration.player;
        outfit.name = label;
        outfit.meshPath = std::move(registration.mesh);
        outfits.push_back(std::move(outfit));
    }
    outfit_cache::Observe(toc, entry.toc, mesh_compatibility::Target::Rebirth105,
                          trace.published, L"appearances.tsv");
    return slot / (plugin + L".pak");
}

// The framework owns the mount. Keep the proposed path alive and defer
// appearance registration until the native loader accepts it.
struct PendingArchive {
    std::wstring replacement;
    outfit_cache::Trace trace{Log};
    std::function<void()> accepted;
};

int PrepareLooseFiles(const RF_Request& request, PendingArchive& pending, bool warmup) {
    namespace fs = std::filesystem;
    const auto pak = request.source;
    const bool useIoStore = request.ioStore != 0;
    const auto originalName = request.originalName;
    const bool managed = request.origin == RF_MANAGED_ARCHIVE;
    constexpr int duplicate = RF_SKIP;

    std::wstring plugin;
    fs::path author;
    std::wstring preparedPak;
    std::vector<dresscode_catalog::Outfit> automaticOutfits;
    std::vector<dresscode_catalog::Weapon> automaticWeapons;
    bool weaponReplacement = false;
    bool localStockReplacement = false;
    bool automaticStockReplacement = false;
    outfit_cache::Trace trace(Log);
    startup::PackTime packTime(trace.source);
    try {
        std::wstring name(pak);
        std::replace(name.begin(), name.end(), L'\\', L'/');
        auto folded = name;
        CharLowerBuffW(folded.data(), static_cast<DWORD>(folded.size()));
        // Managed requests can point directly into an active mod library.
        constexpr std::wstring_view marker = L"/end/content/paks/~mods/";
        const auto markerAt = folded.find(marker);
        if (managed ? fs::path(name).is_absolute() : markerAt != std::wstring::npos) {
            const auto relative = managed ? fs::path(name).filename() :
                fs::path(name.substr(markerAt + marker.size())).lexically_normal();
            wchar_t executable[MAX_PATH]{};
            const auto length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
            if (length && length < MAX_PATH && !relative.empty() && !relative.has_root_path() &&
                *relative.begin() != L"..") {
                const auto end = fs::path(executable).parent_path().parent_path().parent_path();
                auto toc = managed ? fs::path(pak) : end / L"Content/Paks/~mods" / relative;
                toc.replace_extension(L".utoc");
                const auto data = fs::path(toc).replace_extension(L".ucas");
                if (fs::is_regular_file(toc) && fs::is_regular_file(data)) {
                    trace = outfit_cache::Trace(Log, {}, toc);
                    trace.Record("checking loose archive");
                    packWarnings.Container(toc, Log);
                    const auto mods = end / L"Mods";
                    const auto outfitRecipes = mods / L".stockfits";
                    const auto weaponRecipes = mods / L".stockweapons";
                    const auto sourceToc = mod_containers::Sha256(toc);
                    const auto digest = StockDigestName(sourceToc);
                    fs::path diskRecipe;
                    startup::FreshHash fresh;
                    if (fs::is_directory(outfitRecipes) || fs::is_directory(weaponRecipes)) {
                        const auto outfit = outfitRecipes / digest;
                        const auto weapon = weaponRecipes / digest;
                        if (fs::is_regular_file(weapon / L"stockfit.rfmap") &&
                            fs::is_regular_file(weapon / L"retroFITS.json")) {
                            weaponReplacement = true;
                            diskRecipe = weapon / L"stockfit.rfmap";
                            author = weapon / L"retroFITS.json";
                            plugin = L"RetroFITS_Weapon_" + digest.substr(0, 16);
                        } else if (fs::is_directory(outfit)) {
                            localStockReplacement = true;
                            diskRecipe = outfit / L"stockfit.rfmap";
                            author = outfit / L"retroFITS.json";
                            if (!fs::is_regular_file(author)) {
                                throw std::runtime_error("Missing retroFITS.json in the local stock recipe");
                            }
                            std::array<char, 72> header{};
                            std::ifstream input(diskRecipe, std::ios::binary);
                            const auto sourceData = startup::DataHash(fits_cache::ArchiveRoot(mods), data, &fresh);
                            if (!input.read(header.data(), header.size()) ||
                                std::memcmp(header.data(), "RFSTOCK1", 8) ||
                                std::memcmp(header.data() + 8, sourceToc.data(), sourceToc.size()) ||
                                std::memcmp(header.data() + 40, sourceData.data(), sourceData.size())) {
                                throw std::runtime_error("Loose outfit archive does not match its local stock recipe");
                            }
                            plugin = LocalStockPlugin(outfit);
                        }
                    }
                    const auto id = diskRecipe.empty() ? FindLooseStockRecipe(toc, fits_cache::ArchiveRoot(mods), sourceToc, fresh) : 0;
                    if (id) plugin = L"RetroFITS_" + std::to_wstring(id);
                    if (!plugin.empty()) {
                        if (std::any_of(looseStockAppearances.begin(), looseStockAppearances.end(),
                                        [&](const auto& appearance) { return appearance.plugin == plugin; })) return duplicate;
                        trace = outfit_cache::Trace(Log, plugin, toc);
                        trace.required = true;
                        const auto cache = fits_cache::ArchiveRoot(mods);
                        const auto recipeData = id ? StockResource(id) : std::string_view{};
                        const auto profileData = id ? StockResource(id + 10000) : std::string_view{};
                        std::wstring resourceKey;
                        if (localStockReplacement) {
                            resourceKey = L"local-" + StockDigestName(mod_containers::Sha256(diskRecipe)).substr(0, 24);
                        } else if (weaponReplacement) {
                            resourceKey = std::to_wstring(std::hash<std::wstring>{}(
                                StockDigestName(mod_containers::Sha256(diskRecipe)) + L"-" +
                                std::to_wstring(fs::file_size(data)) + L"-" +
                                std::to_wstring(fs::last_write_time(data).time_since_epoch().count())));
                        } else {
                            resourceKey = std::to_wstring(std::hash<std::string_view>{}(recipeData)) +
                                L"-" + std::to_wstring(std::hash<std::string_view>{}(profileData));
                        }
                        const auto sourceKey = id ? std::to_wstring(id) : plugin;
                        const auto slot = cache / (L"loose-" + sourceKey + L"-" + resourceKey);
                        auto prepared = outfit_cache::PrepareStockPack(
                            {toc, diskRecipe, slot / (plugin + L".utoc"), recipeData, profileData},
                            plugin, trace, fresh, &author).tocPath;
                        prepared.replace_extension(L".pak");
                        preparedPak = prepared.generic_wstring();
                    } else if (useIoStore) {
                        plugin = L"RetroFITS_Loose_" + digest.substr(0, 24);
                        if (std::any_of(looseStockAppearances.begin(), looseStockAppearances.end(),
                                        [&](const auto& appearance) { return appearance.plugin == plugin; })) return duplicate;
                        trace = outfit_cache::Trace(Log, plugin, toc);
                        const auto prepared = PrepareLooseStockOutfits(toc, mods, plugin, automaticOutfits,
                                                                      automaticWeapons, automaticStockReplacement, trace, originalName);
                        preparedPak = prepared.generic_wstring();
                        // A managed model pack can need the compatibility pass
                        // even when it contains no stock appearance registrations.
                        if (managed && !automaticStockReplacement && preparedPak.empty()) {
                            auto imported = outfit_cache::PrepareInstalledPack(fits_cache::ArchiveRoot(mods), toc, plugin, trace);
                            if (imported.tocPath != toc) {
                                pending.replacement = imported.tocPath.replace_extension(L".pak").generic_wstring();
                                pending.trace = trace;
                                return RF_REPLACE;
                            }
                        }
                    }
                }
            }
        }
    } catch (const std::exception& failure) {
        if (warmup) throw;
        if (trace.source.empty()) trace = outfit_cache::Trace(Log, {}, fs::path(pak));
        trace.Record(std::string("loose preparation failed: ") + failure.what());
        if (managed || trace.required || localStockReplacement || automaticStockReplacement || weaponReplacement)
            return RF_ERROR;
    }
    pending.trace = trace;
    if (preparedPak.empty())
        return trace.required || localStockReplacement || automaticStockReplacement || weaponReplacement
            ? RF_SKIP : RF_OBSERVE;
    pending.replacement = std::move(preparedPak);
    pending.accepted = [plugin = std::move(plugin), author = std::move(author),
                        outfits = std::move(automaticOutfits), weapons = std::move(automaticWeapons)]() mutable {
        looseStockAppearances.push_back({std::move(plugin), std::move(author), std::move(outfits), std::move(weapons)});
    };
    return RF_REPLACE;
}

outfit_cache::warmup::Permit canPrepareArchive{};

void WarmOutfitCache() noexcept {
    static std::once_flag once;
    std::call_once(once, [] {
        // A failed scan should fall back once, not retry on every mount.
        try {
            namespace fs = std::filesystem;
            namespace warmup = outfit_cache::warmup;
            if (!canPrepareArchive) return;
            DWORD_PTR processMask{}, systemMask{};
            MEMORYSTATUSEX memory{};
            memory.dwLength = sizeof(memory);
            if (!GetProcessAffinityMask(GetCurrentProcess(), &processMask, &systemMask) ||
                !GlobalMemoryStatusEx(&memory)) return;
            const auto processors = warmup::Processors(processMask);
            if (warmup::Width(processors, memory.ullAvailPhys) < 2) return;
            wchar_t executable[MAX_PATH]{};
            const auto length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
            if (!length || length >= MAX_PATH) return;
            const auto bin = fs::path(executable).parent_path();
            const auto start = GetTickCount64();
            const auto end = bin.parent_path().parent_path();
            const auto packs = warmup::Candidates(end, !legacyRuntime, canPrepareArchive);
            const auto width = warmup::Width(processors, memory.ullAvailPhys, packs.size());
            if (width < 2) return;
            const auto cache = fits_cache::ArchiveRoot(end / L"Mods");
            const auto hint = cache / L".discovery" / (legacyRuntime ? L"parallel104" : L"parallel105");
            const auto inventory = warmup::Inventory(packs);
            if (!inventory.empty() && inventory == startup::records::ReadRecord(hint, inventory.size())) return;

            const auto target = legacyRuntime ? mesh_compatibility::Target::Rebirth104 :
                                                mesh_compatibility::Target::Rebirth105;
            const auto failed = warmup::Run(packs, width, [&](const warmup::Pack& pack) {
                if (pack.plugin.empty()) {
                    const auto name = pack.pak.filename();
                    const RF_Request request{sizeof(RF_Request), RF_LOOSE_ARCHIVE, 0, 1,
                                             pack.pak.c_str(), name.c_str(), 0};
                    PendingArchive pending;
                    // Never invoke the acceptance callback during cache preparation.
                    PrepareLooseFiles(request, pending, true);
                } else {
                    const auto toc = fs::path(pack.pak).replace_extension(L".utoc");
                    outfit_cache::Trace trace(Log, pack.plugin, toc);
                    outfit_cache::PrepareInstalledPack(cache, toc, pack.plugin, trace, target);
                }
            });
            if (!inventory.empty() && !failed) startup::records::Publish(hint, inventory);
            Log(("Parallel outfit cache pass packs=" + std::to_string(packs.size()) +
                 " workers=" + std::to_string(width) + " retries=" + std::to_string(failed) +
                 " elapsed_ms=" + std::to_string(GetTickCount64() - start) + "\r\n").c_str());
        } catch (...) { Log("Parallel cache pass unavailable. Continuing ordinary archive preparation.\r\n"); }
    });
}

int PrepareLooseArchive(const RF_Request& request, PendingArchive& pending) {
    WarmOutfitCache();
    return PrepareLooseFiles(request, pending, false);
}

std::wstring NativeOutfitKey(const std::filesystem::path& path) {
    auto key = path.lexically_normal().generic_wstring();
    CharLowerBuffW(key.data(), static_cast<DWORD>(key.size()));
    return key;
}

void ApplyOutfitFamilyEffects(const std::vector<dresscode_catalog::Outfit>& outfits,
                              std::vector<outfit_effects::Effects>& effects) {
    for (std::size_t i = 0; i < effects.size(); ++i) {
        auto& variant = effects[i];
        if (variant.family.empty()) {
            continue;
        }
        std::size_t base = 0;
        while (base < i && (!variant.SameFamily(effects[base]) ||
                           outfits[base].player != outfits[i].player)) {
            ++base;
        }
        const auto& family = effects[base];
        variant.familyBase = base;
        variant.familyStartingRank = family.rarity.value_or(1);
        if (!variant.rarity && family.rarity) {
            variant.rarity = family.rarity;
        }
        for (std::size_t stat = 0; stat < variant.modifiers.size(); ++stat) {
            if (!variant.statOverrides[stat]) {
                variant.modifiers[stat] = family.modifiers[stat];
            }
        }
        if (base != i && !variant.materiaOverridden) {
            variant.materia = family.materia;
        }
        if (base != i) variant.progression = family.progression;
    }
}

template<mesh_compatibility::Target target>
int PreparePluginArchive(const NativePakPath* filename, PendingArchive& pending) {
    WarmOutfitCache();
    namespace fs = std::filesystem;

    std::wstring key;
    std::wstring preparedPath;
    bool explicitFitProfile = false;
    outfit_cache::Trace trace(Log);
    startup::PackTime packTime(trace.source);
    try {
        auto filenamePath = std::wstring(filename->data, static_cast<std::size_t>(filename->length - 1));
        std::replace(filenamePath.begin(), filenamePath.end(), L'\\', L'/');
        auto folded = filenamePath;
        CharLowerBuffW(folded.data(), static_cast<DWORD>(folded.size()));
        constexpr std::wstring_view marker = L"/end/mods/";
        const auto markerAt = folded.find(marker);
        if (markerAt != std::wstring::npos) {
            const auto relative = fs::path(filenamePath.substr(markerAt + marker.size())).lexically_normal();
            auto component = relative.begin();
            if (component != relative.end() && !relative.has_root_path() && *component != L"..") {
                const auto pluginDirectory = *component++;
                if (component != relative.end() && _wcsicmp(component->c_str(), L"Content") == 0 &&
                    _wcsicmp(relative.extension().c_str(), L".pak") == 0) {
                    wchar_t executable[MAX_PATH]{};
                    const auto length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
                    if (length && length < MAX_PATH) {
                        const auto end = fs::path(executable).parent_path().parent_path().parent_path();
                        const auto folder = end / L"Mods" / pluginDirectory;
                        auto toc = end / L"Mods" / relative;
                        toc.replace_extension(L".utoc");
                        if (fs::is_regular_file(toc) && !fs::is_regular_file(folder / L"stockfit.rfmap")) {
                            // Match a standard plugin descriptor in the same folder.
                            std::wstring plugin;
                            for (const auto& file : fs::directory_iterator(folder)) {
                                if (file.is_regular_file() &&
                                    _wcsicmp(file.path().extension().c_str(), L".uplugin") == 0) {
                                    if (!plugin.empty()) {
                                        plugin.clear();
                                        break;
                                    }
                                    plugin = file.path().stem().wstring();
                                }
                            }
                            if (!plugin.empty()) {
                                if constexpr (target == mesh_compatibility::Target::Rebirth104) {
                                    explicitFitProfile = fs::is_regular_file(folder / L"retroFITS.json");
                                }
                                trace = outfit_cache::Trace(Log, plugin, toc);
                                packWarnings.Plugin(folder / (plugin + L".uplugin"), Log);
                                packWarnings.Container(toc, Log);
                                key = NativeOutfitKey(toc);
                                const std::lock_guard lock(nativeOutfitMountMutex);
                                auto it = nativeOutfitMounts.find(key);
                                if (it == nativeOutfitMounts.end()) {
                                    auto imported = outfit_cache::PrepareInstalledPack(
                                        fits_cache::ArchiveRoot(end / L"Mods"), toc, plugin, trace, target);
                                    std::vector<outfit_effects::Effects> effects;
                                    if constexpr (target == mesh_compatibility::Target::Rebirth104) {
                                        effects = outfit_effects::Load(folder / L"retroFITS.json",
                                            end / L"Mods" / L".retroprofiles" / (plugin + L".json"),
                                            imported.outfits, Log, folder / (plugin + L".uplugin"));
                                        ApplyOutfitFamilyEffects(imported.outfits, effects);
                                    }
                                    std::vector<outfit_effects::WeaponSkin> skins;
                                    bool discoverSkins = true;
                                    if constexpr (target == mesh_compatibility::Target::Rebirth105) {
                                        discoverSkins = imported.tocPath != toc && imported.outfits.empty();
                                    }
                                    if (discoverSkins) {
                                        skins = outfit_effects::ResolveWeaponSkins(imported.weapons,
                                            outfit_effects::LoadWeaponSkins(folder / L"retroFITS.json", Log),
                                            end / L"Mods" / L".retroprofiles" / (plugin + L".json"), Log);
                                    }
                                    it = nativeOutfitMounts.emplace(key,
                                        NativeOutfitMount{std::move(imported), std::move(effects),
                                                          std::move(skins), fs::path(plugin).u8string(),
                                                          IsVanillaDresscodeCatalog(plugin)}).first;
                                } else {
                                    trace.cache = "memory";
                                    trace.required = it->second.pack.tocPath != toc;
                                    trace.conversion = trace.required ? "cached" : "native";
                                }
                                const auto& imported = it->second.pack;
                                if (imported.tocPath != toc &&
                                    (!imported.outfits.empty() || !it->second.weaponSkins.empty())) {
                                    auto pak = imported.tocPath;
                                    pak.replace_extension(L".pak");
                                    preparedPath = pak.generic_wstring();
                                }
                            }
                        }
                    }
                }
            }
        }
    } catch (const std::exception& failure) {
        const bool skip = trace.SkipOnFailure(explicitFitProfile);
        trace.Record(std::string(skip ? "mount=skipped " : "preparation failed, native pass-through: ") +
                     failure.what());
        if (skip) return RF_SKIP;
    }
    pending.trace = trace;
    if (preparedPath.empty() && trace.required) return RF_SKIP;
    if (!hosted && preparedPath.empty() && target != mesh_compatibility::Target::Rebirth104) return RF_OBSERVE;
    pending.replacement = std::move(preparedPath);
    pending.accepted = [key] {
        const std::lock_guard lock(nativeOutfitMountMutex);
        const auto entry = nativeOutfitMounts.find(key);
        if (entry != nativeOutfitMounts.end()) entry->second.mounted = true;
    };
    return pending.replacement.empty() ? RF_OBSERVE : RF_REPLACE;
}

// Standalone invokes the game's loader directly using the very same
// preparation and post-acceptance bookkeeping as a hosted archive request.
bool MountLooseStockOutfit(void* platform, const wchar_t* pak, unsigned priority,
                           const wchar_t* mountPoint, bool useIoStore) {
    const auto mount = custom_model_import::MountPakRebirth105;
    if (!pak) return mount(platform,pak,priority,mountPoint,useIoStore);
    PendingArchive pending;
    const RF_Request request{sizeof(RF_Request),RF_LOOSE_ARCHIVE,priority,unsigned(useIoStore),pak,nullptr,0};
    const int action = PrepareLooseArchive(request,pending);
    if (action == RF_SKIP || action == RF_ERROR) return true;
    startup::Timer mountTime(startup::Phase::Mount);
    const bool ok = mount(platform,action==RF_REPLACE ? pending.replacement.c_str() : pak,priority,mountPoint,useIoStore);
    if (ok && pending.accepted) pending.accepted();
    if (!pending.trace.source.empty()) pending.trace.Record(ok ? "mount=accepted" : "mount=rejected");
    return ok || action==RF_REPLACE;
}

template<mesh_compatibility::Target target>
void* MountDiscoveredOutfit(void* platform, const NativePakPath* filename, unsigned priority) {
    using NativeMount = void*(*)(void*, const NativePakPath*, unsigned);
    const auto mount = (*reinterpret_cast<const NativeMount* const*>(platform))[9];
    if (!filename || !filename->data || filename->length<=1) return mount(platform,filename,priority);
    PendingArchive pending;
    const int action = PreparePluginArchive<target>(filename,pending);
    if (action == RF_SKIP || action == RF_ERROR) return nullptr;
    const auto size = static_cast<int>(pending.replacement.size()+1);
    const NativePakPath replacement{pending.replacement.c_str(),size,size};
    startup::Timer mountTime(startup::Phase::Mount);
    void* result = mount(platform,action==RF_REPLACE ? &replacement : filename,priority);
    if (result && pending.accepted) pending.accepted();
    if (!pending.trace.source.empty()) pending.trace.Record(result ? "mount=accepted" : "mount=rejected");
    return result;
}

#include "FrameworkArchives.inl"

std::string OutfitSaveKey(const dresscode_catalog::Outfit& outfit) {
    auto identity = std::to_string(outfit.player) + '\n' + outfit.actorPath + '\n' + outfit.meshPath;
    for (auto& ch : identity) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return fits_shop::OutfitKey(identity);
}

void RegisterOutfits(std::vector<dresscode_catalog::Outfit>& outfits,
                     std::vector<outfit_effects::Effects>& effects,
                     const std::wstring& profile = {}) {
    // Late registration can relocate cached effect pointers even on a duplicate.
    ++fitMateriaGeneration;
    importedOutfits.reserve(importedOutfits.size() + outfits.size());
    importedEffects.reserve(importedEffects.size() + effects.size());
    outfitPurchaseKeys.reserve(outfitPurchaseKeys.size() + outfits.size());
    for (std::size_t i = 0; i < outfits.size(); ++i) {
        auto& outfit = outfits[i];
        outfit.portraitProfile = profile;
        if (outfit.player >= kPlayerCount) {
            const auto existing = std::find_if(portraitOnlyOutfits.begin(), portraitOnlyOutfits.end(),
                [&](const auto& other) {
                    return other.portraitProfile == profile && other.player == outfit.player &&
                           other.name == outfit.name && other.meshPath == outfit.meshPath;
                });
            if (existing == portraitOnlyOutfits.end()) {
                portraitOnlyOutfits.push_back(std::move(outfit));
                portraitOnlyEffects.push_back(std::move(effects[i]));
            }
            continue;
        }
        auto key = OutfitSaveKey(outfit);
        if (std::find(outfitPurchaseKeys.begin(), outfitPurchaseKeys.end(), key) != outfitPurchaseKeys.end()) {
            Log(("Skipping duplicate FIT in " + std::filesystem::path(profile).u8string() +
                 ": " + outfit.meshPath + "\r\n").c_str());
            continue;
        }
        outfitPurchaseKeys.push_back(std::move(key));
        importedOutfits.push_back(std::move(outfit));
        importedEffects.push_back(std::move(effects[i]));
    }
}

void RegisterWeaponSkins(const std::vector<outfit_effects::WeaponSkin>& skins, std::string plugin) {
    for (auto& ch : plugin) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    for (const auto& skin : skins) {
        const auto key = fits_shop::OutfitKey("weapon:" + plugin + ':' + std::to_string(skin.player) + ':' + skin.id);
        if (std::none_of(weaponSkins.begin(), weaponSkins.end(), [&](const auto& other) {
            return other.saveKey == key;
        })) {
            RegisteredWeaponSkin weapon{skin, key};
            weapon.sourcePlugin = plugin;
            if (!weapon.familyExplicit && weapon.familySource.empty()) weapon.familySource = plugin;
            const auto& profile = skin.profile;
            if (!profile.requiredItem.empty() || !profile.requiredStoryFlag.empty()) {
                weapon.unlockKey = fits_shop::OutfitKey("weapon-unlock:" + key + ':' +
                    profile.requiredItem + ':' + profile.requiredStoryFlag);
            }
            weaponSkins.push_back(std::move(weapon));
        }
    }
}

void RegisterMountedOutfits104() {
    std::lock_guard lock(nativeOutfitMountMutex);
    for (const auto& [path, mount] : nativeOutfitMounts) {
        if (!mount.mounted || mount.vanillaCatalog) continue;
        RegisterWeaponSkins(mount.weaponSkins, mount.plugin);
        std::vector<std::size_t> catalogIndices(mount.pack.outfits.size());
        for (std::size_t i = 0; i < mount.pack.outfits.size(); ++i) {
            const auto& outfit = mount.pack.outfits[i];
            if (outfit.player < kPlayerCount) {
                const auto key = OutfitSaveKey(outfit);
                const auto existing = std::find(outfitPurchaseKeys.begin(), outfitPurchaseKeys.end(), key);
                if (existing != outfitPurchaseKeys.end()) {
                    catalogIndices[i] = static_cast<std::size_t>(existing - outfitPurchaseKeys.begin());
                    continue;
                }
                catalogIndices[i] = importedOutfits.size();
            }
            std::vector outfits{outfit};
            std::vector effects{mount.previewEffects[i]};
            if (const auto family = effects.front().familyBase; family && outfit.player < kPlayerCount) {
                effects.front().familyBase = catalogIndices.at(*family);
            }
            RegisterOutfits(outfits, effects, std::filesystem::u8path(mount.plugin).wstring());
        }
    }
}

std::filesystem::path generatedPortraitMods;
std::unordered_set<std::string> mountedPortraitRoots;
HANDLE generatedPortraitWorker = nullptr;
bool ignoreIncludedPortraits = false;
int ReadFitsFlags() noexcept;
bool KeepLovelessOverride();
bool UnlockModdedOutfits();
bool UnlockAppearances();

bool ForcePortraits() {
    const int flags = ReadFitsFlags();
    return flags >= 0 && (flags & FitsForcePortraits);
}
bool capturePortraitVariants = false;

namespace modular_outfit {
bool Available();
void ProcessEvent(void* object, void* function, void* params);
}

using NativePortraitStage = decltype(&native_portrait::StageShot);
using NativePortraitRender = decltype(&native_portrait::Render);
using NativePortraitProgress = decltype(&native_portrait::ReportProgress);
extern "C" unsigned retrofits_generate_portraits(const wchar_t* game, std::size_t gameLength,
                                                  const wchar_t* output, std::size_t outputLength,
                                                  NativePortraitStage stage, NativePortraitRender render,
                                                  unsigned residentLimit, NativePortraitProgress progress,
                                                  unsigned publishPng, const wchar_t* cache, std::size_t cacheLength);
void* LoadMenuObject(const wchar_t* name);

struct PortraitWorkerPaths {
    std::wstring game;
    std::wstring output;
    unsigned publishPng;
    std::wstring cache;
};

DWORD WINAPI GeneratePortraits(void* context) {
    auto* paths = static_cast<PortraitWorkerPaths*>(context);
    const auto result = retrofits_generate_portraits(paths->game.data(), paths->game.size(),
                                                     paths->output.data(), paths->output.size(),
                                                     native_portrait::StageShot, native_portrait::Render,
                                                     native_portrait::residentLimit, native_portrait::ReportProgress,
                                                     paths->publishPng, paths->cache.data(), paths->cache.size());
    delete paths;
    if (result != 0) Log("Portrait generation failed. See the portrait run log.\r\n");
    return result;
}

void StartPortraitWorker(const std::filesystem::path& end) {
    namespace fs = std::filesystem;
    const auto catalog = end / L"Mods" / L".retrofits-portrait-demo.json";
    if (!fs::is_regular_file(catalog)) return;
    wchar_t local[MAX_PATH]{};
    const auto length = GetEnvironmentVariableW(L"LOCALAPPDATA", local, ARRAYSIZE(local));
    if (!length || length >= ARRAYSIZE(local)) throw std::runtime_error("LOCALAPPDATA is unavailable");
    const auto home = fs::path(local) / L"retroFITS" / L"Portraits";
    const auto run = home / (std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
    fs::create_directories(run);
    if (!modular_outfit::Available()) {
        Log("Native portrait capture is unavailable on this build\r\n");
        return;
    }
    auto* paths = new PortraitWorkerPaths{end.parent_path().wstring(), run.wstring(), legacyRuntime ? 1u : 0u,
                                          fits_cache::PortraitRoot(end).wstring()};
    generatedPortraitWorker = CreateThread(nullptr, 0, GeneratePortraits, paths, 0, nullptr);
    if (!generatedPortraitWorker) {
        delete paths;
        throw std::runtime_error("Could not start the portrait capture thread");
    }
    Log("Started the native portrait capture thread\r\n");
}

void PumpNativePortrait() {
    if (!generatedPortraitWorker) return;
    native_portrait::Pump(modular_outfit::ProcessEvent, [](const char* mesh) {
        return custom_model_import::LoadMesh(mesh, legacyRuntime ? mesh_compatibility::Target::Rebirth104 :
                                                                 mesh_compatibility::Target::Rebirth105);
    }, LoadMenuObject, Log);
}

// Only mount roots requested by a live appearance. The profile can change
// during a capture batch, so the loader also checks at point of use.
bool EnsurePortraitMounted(const std::string& path) {
    namespace fs = std::filesystem;
    if (legacyRuntime || generatedPortraitMods.empty()) return false;
    const auto pluginName = startup::PortraitRoot(path);
    if (pluginName.empty()) return false;
    if (mountedPortraitRoots.count(pluginName)) return true;
    startup::Timer timer(startup::Phase::Portraits);
    const std::wstring plugin(pluginName.begin(), pluginName.end());
    const auto pack = fits_cache::PortraitRoot(generatedPortraitMods.parent_path()) / L"portraits" / plugin;
    std::error_code error;
    if (!fs::is_regular_file(pack / L"ready", error) ||
        !fs::is_regular_file(pack / (plugin + L".uplugin"), error)) return false;
    bool mounted = false;
    for (const auto& file : fs::recursive_directory_iterator(pack / L"Content" / L"Paks", error)) {
        if (file.path().extension() != L".utoc") continue;
        auto pak = file.path(), data = file.path();
        if (!fs::is_regular_file(pak.replace_extension(L".pak"), error) ||
            !fs::is_regular_file(data.replace_extension(L".ucas"), error)) continue;
        const custom_model_import::ImportedContainer portraitPack{file.path(), 0, {}};
        if (custom_model_import::MountRebirth105(portraitPack, plugin)) {
            mounted = true;
            startup::Count(startup::Event::Portrait);
        } else {
            Log("Could not mount a generated portrait pack\r\n");
        }
    }
    if (mounted) mountedPortraitRoots.insert(pluginName);
    return mounted;
}

// External publishers may add portraits while the game is running. Watch for
// publication instead of enumerating all old generations once per second.
class PortraitWatch {
    HANDLE change = INVALID_HANDLE_VALUE;
public:
    ~PortraitWatch() { if (change != INVALID_HANDLE_VALUE) FindCloseChangeNotification(change); }
    bool Changed(const std::filesystem::path& folder) {
        if (change == INVALID_HANDLE_VALUE) {
            change = FindFirstChangeNotificationW(folder.c_str(), TRUE,
                FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE);
            return change != INVALID_HANDLE_VALUE;
        }
        if (WaitForSingleObject(change, 0) == WAIT_TIMEOUT) return false;
        if (!FindNextChangeNotification(change)) {
            FindCloseChangeNotification(change);
            change = INVALID_HANDLE_VALUE;
        }
        return true;
    }
};

// Arm before reading sidecars. Opening the initial watch must not trigger a
// second profile pass. A directory created later still signals publication.
PortraitWatch portraitWatch, profileWatch;

void InheritOutfitPortraits() {
    for (std::size_t i = 0; i < importedOutfits.size(); ++i) {
        auto& outfit = importedOutfits[i];
        if (!outfit.portraitPath.empty() && !outfit.portraitInherited) continue;
        const auto base = outfit_effects::PortraitBase(i, importedOutfits, importedEffects);
        if (base != i) {
            const auto& source = importedOutfits[base].portraitPath;
            if (!source.empty() && outfit.portraitPath != source) {
                Log(("FITS portrait inherited by " + outfit.AppearanceAsset() + ": " + source + "\r\n").c_str());
            }
            outfit.portraitPath = source;
            outfit.portraitInherited = !outfit.portraitPath.empty();
        }
    }
}
std::filesystem::path NativePortraitPng(const std::string& asset) {
    constexpr std::string_view root = "/RetroFITSNative/";
    constexpr std::size_t hashLength = 40;
    if (generatedPortraitMods.empty() || asset.size() != root.size() + 2 * hashLength + 1 ||
        asset.compare(0, root.size(), root) != 0 || asset[root.size() + hashLength] != '.') return {};
    const auto hash = asset.substr(root.size(), hashLength);
    if (hash.find_first_not_of("0123456789abcdef") != hash.npos ||
        asset.compare(root.size() + hashLength + 1, hashLength, hash) != 0) return {};
    const auto png = fits_cache::PortraitRoot(generatedPortraitMods.parent_path()) / L"native-portraits" / (hash + ".png");
    std::error_code error;
    return std::filesystem::is_regular_file(png, error) ? png : std::filesystem::path{};
}

void PrepareStartupPortraits(std::vector<dresscode_catalog::Outfit>& outfits,
                             const std::vector<outfit_effects::Effects>& effects) {
    for (std::size_t i = 0; i < outfits.size(); ++i) {
        auto& outfit = outfits[i];
        if (ignoreIncludedPortraits) {
            outfit.portraitPath.clear();
            if (!legacyRuntime) outfit.shopPortraitPath.clear();
        }
        EnsurePortraitMounted(outfit.shopPortraitPath);
        const bool nativePng = outfit.portraitPath.rfind("/RetroFITSNative/", 0) == 0;
        const bool cooked = !startup::PortraitRoot(outfit.portraitPath).empty();
        if ((nativePng && (!legacyRuntime || NativePortraitPng(outfit.portraitPath).empty())) ||
            (cooked && (legacyRuntime || !EnsurePortraitMounted(outfit.portraitPath)))) {
            outfit.portraitPath.clear();
        }
        if (!outfit.portraitPath.empty() || !outfit_effects::CanUseGeneratedPortrait(i, outfits, effects, capturePortraitVariants)) {
            continue;
        }
        const auto& path = outfit.generatedPortraitPath;
        if (legacyRuntime ? !NativePortraitPng(path).empty() : EnsurePortraitMounted(path)) outfit.portraitPath = path;
    }
}

void QueueStartupPortraits(const std::filesystem::path& end, bool regenerate) {
    ApplyOutfitFamilyEffects(portraitOnlyOutfits, portraitOnlyEffects);
    PrepareStartupPortraits(importedOutfits, importedEffects);
    PrepareStartupPortraits(portraitOnlyOutfits, portraitOnlyEffects);
    const auto haveJobs = outfit_effects::ExportPortraitDemo(generatedPortraitMods, importedOutfits, importedEffects,
        portraitOnlyOutfits, portraitOnlyEffects, capturePortraitVariants, regenerate);
    InheritOutfitPortraits();
    if (haveJobs) StartPortraitWorker(end);
}

int OpenCacheFolder(int choice) noexcept {
    try {
        if (generatedPortraitMods.empty()) return 0;
        const auto& state = fits_cache::Current(generatedPortraitMods.parent_path());
        const auto folder = fits_cache::BrowseFolder(state.active, choice);
        return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", folder.c_str(),
                                                       nullptr, nullptr, SW_SHOWNORMAL)) > 32;
    } catch (...) { Log("Could not open cache folder.\r\n"); return 0; }
}

int CacheLocation(int action, const wchar_t* folder, wchar_t* display, unsigned capacity) noexcept {
    try {
        if (generatedPortraitMods.empty()) return -1;
        auto& state = fits_cache::Current(generatedPortraitMods.parent_path());
        if (action >= 0) state.Stage(action, folder ? folder : L"");
        const auto& path = state.action ? state.pending : state.active;
        if (display && capacity) wcsncpy_s(display, capacity, path.c_str(), _TRUNCATE);
        return state.action;
    } catch (...) { Log("Cache location unavailable.\r\n"); return -1; }
}

int ScreenshotAction(int action) noexcept {
    try {
        if (generatedPortraitMods.empty()) return 0;
        const auto end = generatedPortraitMods.parent_path();
        const auto cache = fits_cache::PortraitRoot(end);
        if (!action) return fits_cache::Plain(fits_cache::ClearMarker(cache), false);
        if (generatedPortraitWorker || (action != 1 && action != 2) || !fits_cache::RequestClear(cache)) return 0;
        if (action == 2) QueueStartupPortraits(end, true);
        return 1;
    } catch (...) { Log("Screenshot request failed.\r\n"); return 0; }
}

void InitializeLegacyNativePortraits() {
    namespace fs = std::filesystem;
    static bool initialized = false;
    if (initialized) return;
    initialized = true;
    wchar_t executable[MAX_PATH]{};
    const auto length = GetModuleFileNameW(nullptr, executable, ARRAYSIZE(executable));
    if (!length || length >= ARRAYSIZE(executable)) return;
    const auto end = fs::path(executable).parent_path().parent_path().parent_path();
    const auto root = end / L"Mods";
    RegisterMountedOutfits104();
    outfit_cache::Maintain(fits_cache::ArchiveRoot(root), mesh_compatibility::Target::Rebirth104, Log);
    Log(("Registered " + std::to_string(importedOutfits.size()) + " playable outfit entries\r\n").c_str());
    if (importedOutfits.empty() && portraitOnlyOutfits.empty()) {
        startup::Finish(Log);
        return;
    }
    generatedPortraitMods = root;
    try { fits_cache::ClearBeforeMount(fits_cache::PortraitRoot(end)); }
    catch (...) { Log("Could not finish screenshot cleanup. Will retry next launch.\r\n"); }
    ignoreIncludedPortraits = ForcePortraits() || fs::is_regular_file(root / L".retrofits-ignore-included-portraits");
    capturePortraitVariants = fs::is_regular_file(root / L".retrofits-capture-portrait-variants");
    const auto regenerate = fs::is_regular_file(root / L".retrofits-regenerate-portraits");
    QueueStartupPortraits(end, regenerate);
    startup::Finish(Log);
}

void RefreshGeneratedPortraits() {
    static ULONGLONG nextScan = 0;
    const auto now = GetTickCount64();
    if (generatedPortraitMods.empty()) return;
    const bool finishingBatch = generatedPortraitWorker != nullptr;
    // Mount after the worker has finished capturing and released its scene.
    if (finishingBatch) {
        if (WaitForSingleObject(generatedPortraitWorker, 0) != WAIT_OBJECT_0) return;
        if (!native_portrait::ReadyToFinishBatch()) return;
        CloseHandle(generatedPortraitWorker);
        generatedPortraitWorker = nullptr;
        native_portrait::FinishBatch(Log);
    } else if (legacyRuntime || now < nextScan) {
        return;
    }
    nextScan = now + 1000;
    if (!legacyRuntime) {
        const bool changed = portraitWatch.Changed(fits_cache::PortraitRoot(generatedPortraitMods.parent_path()) / L"portraits");
        if (!profileWatch.Changed(generatedPortraitMods / L".retroprofiles") && !changed && !finishingBatch) return;
    }
    std::map<std::wstring, std::vector<std::size_t>> profiles;
    for (std::size_t i = 0; i < importedOutfits.size(); ++i) {
        const auto& profile = importedOutfits[i].portraitProfile;
        if (!profile.empty()) profiles[profile].push_back(i);
    }
    for (const auto& [profile, indices] : profiles) {
        std::vector<dresscode_catalog::Outfit> subset;
        for (const auto i : indices) subset.push_back(importedOutfits[i]);
        for (const auto& outfit : portraitOnlyOutfits) {
            if (outfit.portraitProfile == profile) subset.push_back(outfit);
        }
        outfit_effects::Load({}, generatedPortraitMods / L".retroprofiles" / (profile + L".json"), subset, Log);
        for (std::size_t i = 0; i < indices.size(); ++i) {
            if (!outfit_effects::CanUseGeneratedPortrait(indices[i], importedOutfits,
                                                        importedEffects, capturePortraitVariants)) continue;
            const auto& path = subset[i].generatedPortraitPath;
            auto& outfit = importedOutfits[indices[i]];
            const auto published = legacyRuntime ? !NativePortraitPng(path).empty() : EnsurePortraitMounted(path);
            if (published && (outfit.portraitPath != path || outfit.portraitInherited) &&
                            (outfit.portraitPath.empty() || outfit.portraitInherited ||
                             outfit.portraitPath == outfit.generatedPortraitPath)) {
                outfit.portraitPath = path;
                outfit.generatedPortraitPath = path;
                outfit.portraitInherited = false;
                Log(("Live portrait registered: " + path + "\r\n").c_str());
            }
        }
    }
    InheritOutfitPortraits();
}

void ReadOutfitPacks() {
    namespace fs = std::filesystem;
    static bool read = false;
    if (read || !custom_model_import::PackageSystemReadyRebirth105()) {
        return;
    }
    read = true;
    wchar_t executable[MAX_PATH]{};
    const auto length = GetModuleFileNameW(nullptr, executable, ARRAYSIZE(executable));
    if (!length || length >= ARRAYSIZE(executable)) {
        return;
    }
    const auto end = fs::path(executable).parent_path().parent_path().parent_path();
    const auto root = end / L"Mods";
    const auto cacheRoot = fits_cache::ArchiveRoot(root);
    std::error_code error;
    generatedPortraitMods = root;
    try { fits_cache::ClearBeforeMount(fits_cache::PortraitRoot(end)); }
    catch (...) { Log("Could not finish screenshot cleanup. Will retry next launch.\r\n"); }
    ignoreIncludedPortraits = ForcePortraits() || fs::is_regular_file(root / L".retrofits-ignore-included-portraits", error);
    capturePortraitVariants = fs::is_regular_file(root / L".retrofits-capture-portrait-variants", error);
    const auto profiles = root / L".retroprofiles";
    portraitWatch.Changed(fits_cache::PortraitRoot(end) / L"portraits");
    profileWatch.Changed(profiles);
    const auto vanillaPortraits = profiles / L"VanillaPortraits.json";
    if (fs::is_regular_file(vanillaPortraits, error)) {
        std::vector<dresscode_catalog::Outfit> costumes;
        for (const auto& costume : kCostumeLabels) {
            dresscode_catalog::Outfit outfit{};
            outfit.player = costume.player;
            outfit.name = costume.spec;
            costumes.push_back(std::move(outfit));
        }
        outfit_effects::Load({}, vanillaPortraits, costumes, Log);
        for (std::size_t i = 0; i < vanillaPortraitPaths.size(); ++i) {
            vanillaPortraitPaths[i] = std::move(costumes[i].portraitPath);
            EnsurePortraitMounted(vanillaPortraitPaths[i]);
        }
    }
    std::vector<fs::path> replacements, manifests;
    for (const auto& entry : fs::directory_iterator(root / L"Replacements", error)) {
        if (entry.path().extension() == L".rfutoc") {
            replacements.push_back(entry.path());
        }
    }
    std::sort(replacements.begin(), replacements.end());
    for (const auto& toc : replacements) {
        outfit_cache::Trace trace(Log, {}, toc);
        startup::PackTime packTime(trace.source);
        try {
            packWarnings.Container(toc, Log);
            const auto imported = outfit_cache::PrepareInstalledPack(cacheRoot, toc, {}, trace);
            trace.Record("mount=prepared begin");
            startup::Timer mountTime(startup::Phase::Mount);
            trace.Record(custom_model_import::MountRebirth105(imported, {}) ? "mount=accepted" : "mount=rejected");
        } catch (const std::exception& failure) {
            trace.Record(std::string("mount=skipped ") + failure.what());
        }
    }
    for (const auto& entry : fs::directory_iterator(root, error)) {
        const auto name = entry.path().filename().wstring();
        if (!entry.is_directory(error) || name.empty() || name.front() == L'.' ||
            _wcsicmp(name.c_str(), L"Replacements") == 0) {
            continue;
        }
        for (const auto& file : fs::directory_iterator(entry.path(), error)) {
            const auto extension = file.path().extension();
            if (file.is_regular_file(error) &&
                (_wcsicmp(extension.c_str(), L".uplugin") == 0 ||
                 _wcsicmp(extension.c_str(), L".rfplugin") == 0)) {
                manifests.push_back(file.path());
            }
        }
    }
    std::sort(manifests.begin(), manifests.end());
    std::vector<std::wstring> mounted;
    for (const auto& loose : looseStockAppearances) {
        const auto& plugin = loose.plugin;
        auto outfits = loose.outfits;
        auto effects = outfit_effects::Load(loose.profile, profiles / (plugin + L".json"), outfits, Log);
        const auto skins = outfit_effects::ResolveWeaponSkins(loose.weapons, outfit_effects::LoadWeaponSkins(loose.profile, Log),
            profiles / (plugin + L".json"), Log);
        if (!outfits.empty() || !skins.empty()) {
            RegisterOutfits(outfits, effects, plugin);
            RegisterWeaponSkins(skins, fs::path(plugin).u8string());
            mounted.push_back(plugin);
            Log("Registered an appearance from an original ~mods archive\r\n");
        }
    }
    for (const auto& manifest : manifests) {
        const bool privatePlugin = _wcsicmp(manifest.extension().c_str(), L".rfplugin") == 0;
        const auto plugin = manifest.stem().wstring();
        packWarnings.Plugin(manifest, Log);
        // Dresscode ships its own catalog of vanilla looks. FITS already
        // exposes these through the native costume list.
        if (IsVanillaDresscodeCatalog(plugin)) continue;
        if (std::any_of(mounted.begin(), mounted.end(), [&](const auto& existing) {
                return _wcsicmp(existing.c_str(), plugin.c_str()) == 0;
            })) {
            continue;
        }
        std::vector<fs::path> packs;
        for (const auto& file : fs::recursive_directory_iterator(manifest.parent_path() / L"Content" / L"Paks", error)) {
            const auto extension = file.path().extension();
            if (extension == (privatePlugin ? L".rfutoc" : L".utoc")) {
                packs.push_back(file.path());
            }
        }
        const auto author = manifest.parent_path() / L"retroFITS.json";
        const auto skins = outfit_effects::LoadWeaponSkins(author, Log);
        const auto recipe = manifest.parent_path() / L"stockfit.rfmap";
        const bool stockFit = fs::is_regular_file(recipe, error);
        if (stockFit && !privatePlugin) {
            Log("Stock FIT conversion sources require private archive extensions\r\n");
            continue;
        }
        std::sort(packs.begin(), packs.end());
        if (stockFit && (packs.size() != 1 || !fs::is_regular_file(author, error))) {
            Log("A stock FIT needs one source container and an author sidecar\r\n");
            continue;
        }
        bool hasDresscodeOutfits = false;
        for (const auto& pack : packs) {
            outfit_cache::Trace trace(Log, plugin, pack);
            startup::PackTime packTime(trace.source);
            try {
                packWarnings.Container(pack, Log);
                custom_model_import::ImportedContainer imported{};
                if (stockFit) {
                    std::wstring key = plugin + L"-stock-1";
                    const auto data = fs::path(pack).replace_extension(L".rfucas");
                    for (const auto& file : {pack, data, recipe}) {
                        key += L"." + std::to_wstring(fs::file_size(file)) + L"." +
                               std::to_wstring(fs::last_write_time(file).time_since_epoch().count());
                    }
                    const auto cache = cacheRoot /
                        (L"stock-" + std::to_wstring(std::hash<std::wstring>{}(key)));
                    const auto tocName = pack.filename().replace_extension(L".utoc");
                    imported = outfit_cache::PrepareStockPack(
                        {pack, recipe, cache / tocName, {}, {}}, plugin, trace, startup::FreshHash{});
                }
                bool preparedByNativeScan = false;
                bool mountAccepted = false;
                if (!privatePlugin) {
                    const std::lock_guard lock(nativeOutfitMountMutex);
                    const auto cached = nativeOutfitMounts.find(NativeOutfitKey(pack));
                    if (cached != nativeOutfitMounts.end()) {
                        imported = cached->second.pack;
                        preparedByNativeScan = true;
                        mountAccepted = cached->second.mounted;
                    }
                }
                // An installed plugin can be disabled in the current loadout.
                // Only the host's completed mount makes its assets available.
                if (!CanRegisterPack(hosted, privatePlugin, mountAccepted)) {
                    trace.Record("registration=skipped no accepted host mount");
                    continue;
                }
                if (preparedByNativeScan) {
                    trace.cache = "memory";
                    trace.conversion = imported.tocPath == pack ? "native" : "cached";
                } else if (!stockFit) {
                    imported = outfit_cache::PrepareInstalledPack(cacheRoot, pack, plugin, trace);
                }
                if (!privatePlugin && !mountAccepted &&
                    (imported.convertedMeshes || imported.tocPath != pack)) {
                    trace.Record("mount=skipped legacy archive was not mounted");
                    continue;
                }
                hasDresscodeOutfits |= !imported.outfits.empty();
                if (imported.outfits.empty() && imported.weapons.empty() && packs.size() != 1) {
                    trace.Record("registration=skipped no appearances");
                    continue;
                }
                auto effects = outfit_effects::Load(
                    author, profiles / (plugin + L".json"), imported.outfits, Log, manifest);
                auto packSkins = outfit_effects::ResolveWeaponSkins(imported.weapons, skins,
                    profiles / (plugin + L".json"), Log);
                if (imported.outfits.empty() && packSkins.empty()) {
                    trace.Record("registration=skipped no resolved appearances");
                    continue;
                }
                // Leave native plugin assets unloaded until equip.
                const bool alreadyAvailable = mountAccepted ||
                    (!privatePlugin && !imported.convertedMeshes && imported.tocPath == pack);
                if (!alreadyAvailable) {
                    trace.Record("mount=prepared begin");
                    startup::Timer mountTime(startup::Phase::Mount);
                    if (!custom_model_import::MountRebirth105(imported, stockFit ? L"" : plugin)) {
                        trace.Record("mount=rejected");
                        continue;
                    }
                    trace.Record("mount=accepted");
                } else {
                    trace.Record(mountAccepted ? "mount=already accepted" : "mount=native registration");
                }
                RegisterOutfits(imported.outfits, effects, plugin);
                RegisterWeaponSkins(packSkins, fs::path(plugin).u8string());
                mounted.push_back(plugin);
                break;
            } catch (const std::exception& failure) {
                trace.Record(std::string("mount=skipped ") + failure.what());
            }
        }
        if (!hasDresscodeOutfits && packs.size() > 1 && fs::is_regular_file(author, error)) {
            Log("A sidecar-only outfit plugin must ship one IoStore pack under Content/Paks\r\n");
        }
    }
    ApplyOutfitFamilyEffects(importedOutfits, importedEffects);
    ++fitMateriaGeneration;
    outfit_cache::Maintain(cacheRoot, mesh_compatibility::Target::Rebirth105, Log);
    Log(("Registered " + std::to_string(importedOutfits.size()) + " playable outfit entries\r\n").c_str());
    const bool regenerate = fs::is_regular_file(root / L".retrofits-regenerate-portraits", error);
    QueueStartupPortraits(end, regenerate);
    startup::Finish(Log);
}

void PumpGameMessages() {
    ResolveNamedCall<void(*)(), kNamedFlushOutfitPackageLoads>()();
    try {
        ReadOutfitPacks();
        PumpNativePortrait();
        RefreshGeneratedPortraits();
    } catch (const std::exception& failure) {
        Log(failure.what());
        Log("\r\n");
    }
}

GameArray<wchar_t> OutfitText(const OutfitChoice& choice) {
    const int size = lstrlenW(choice.label) + 1;
    return {choice.label, size, size};
}

const OutfitChoice* PendingOutfit(void* window, std::uint8_t player) {
    if (player >= kPlayerCount || !pendingOutfitWindow ||
        ResolveResolveWeakObject()(&pendingOutfitWindow) != window) {
        return nullptr;
    }
    auto& pending = pendingOutfits[player];
    if (pending.spec && pending.spec == EquippedSpec(player)) {
        pending = {};
    }
    return pending.spec ? &pending : nullptr;
}

std::uint64_t SharedInfantrySpec(std::uint64_t spec);
std::uint64_t CloudFitSpec(std::uint64_t spec);

std::uint64_t OutfitDefinitionSpec(std::uint64_t spec) {
    return CloudFitSpec(SharedInfantrySpec(spec));
}

GameArray<wchar_t> EquippedOutfitText(const OutfitChoice& choice) {
    if (choice.custom && choice.custom <= importedEffects.size()) {
        const auto& family = importedEffects[choice.custom - 1].OutfitLabel(importedOutfits[choice.custom - 1]);
        if (!family.empty()) {
            const auto length = static_cast<int>(family.size() + 1);
            return {family.c_str(), length, length};
        }
    } else if (const auto* costume = FindCostume(OutfitDefinitionSpec(choice.spec))) {
        return costume->text;
    }
    return OutfitText(choice);
}

void SetOutfitName(void* window, void* label) {
    const auto player = SelectedPlayer(window);
    if (player >= kPlayerCount) {
        SetText(label, GameText(kLabel));
        return;
    }

    ResolveRestoredFit(player);
    if (UsesModelOverride(customOutfits[player])) {
        SetText(label, EquippedOutfitText(customOutfits[player]));
        return;
    }
    if (const auto* pending = PendingOutfit(window, player)) {
        SetText(label, EquippedOutfitText(*pending));
        return;
    }
    if (const auto* costume = FindCostume(OutfitDefinitionSpec(EquippedSpec(player)))) {
        SetText(label, costume->text);
        return;
    }

    const int variant = ResolveNamedCall<int(*)(std::uint8_t), kNamedGetCostumeVariant>()(player);
    SetText(label, variant == 0 ? GameText(kDefaultOutfit) : GameText(kLabel));
}

constexpr int kMaxOutfitChoices = 10;

struct OutfitDialog {
    std::uint64_t panel;
    std::uint64_t window;
    std::uint8_t player;
    std::vector<OutfitChoice> choices;
};

OutfitDialog outfitDialog{};

struct PreviewTransform {
    float position[3];
    float rotation[3];
};

enum class PreviewPhase { Idle, Preloading, Removing, Spawning };

constexpr std::uint8_t kMenuPreviewReady = 6;
constexpr std::size_t kMenuPreviewStage = 0x183;

struct PreviewReload {
    std::uint8_t player{};
    bool hasPlacement{};
    PreviewPhase phase;
    std::uint64_t alias;
    std::uint64_t weapon;
    std::uint64_t spec;
    std::uint64_t bodyClass;
    std::uint64_t controllerClass;
    void* world;
    void* manager;
    ULONGLONG deadline;
    PreviewTransform placement;
};

PreviewReload previewReload{};
const CostumeLabel* queuedPreviews[kPlayerCount]{};

void QueueMenuPreview(std::uint8_t player, std::uint64_t spec) {
    for (const auto& costume : kCostumeLabels) {
        if (costume.player == player && CostumeSpec(costume.spec) == spec) {
            queuedPreviews[player] = &costume;
            return;
        }
    }
}

void* FindPreviewActor(std::uint64_t alias, void* world) {
    const auto group = CostumeSpec("World");
    auto* actor = ResolveNamedCall<void*(*)(std::uint64_t, std::uint64_t, std::uint8_t), kNamedFindPreviewActor>()(group, alias, 0);
    const auto* level = actor ? Field<void*>(actor, 0x20) : nullptr;
    return level && Field<void*>(const_cast<void*>(level), 0x20) == world ? actor : nullptr;
}

bool PreviewAssetsReady(const PreviewReload& reload) {
    const auto findClass = ResolveNamedCall<void*(*)(std::uint64_t, std::uint64_t, std::uint8_t), kNamedFindPreviewClass>();
    return findClass(reload.spec, reload.bodyClass, 0) &&
           findClass(reload.spec, reload.controllerClass, 0);
}

bool ReadPreviewTransform(void* actor, PreviewTransform& transform) {
    using Read = void(*)(void*, void*, float*);
    constexpr std::uint8_t location[] = {0xC5,0xF8,0x10,0x88,0xD0,0x01,0x00,0x00};
    constexpr std::uint8_t rotation[] = {0xC5,0xF8,0x10,0x90,0xC0,0x01,0x00,0x00};
    const auto match = [](std::uintptr_t wrapper, std::size_t offset, const auto& bytes) {
        return std::memcmp(reinterpret_cast<const void*>(wrapper + offset), bytes, sizeof(bytes)) == 0
            ? wrapper : std::uintptr_t{};
    };
    static const auto readLocation = reinterpret_cast<Read>(FindRegisteredNative("K2_GetActorLocation", 0x33,
        [&](std::uintptr_t wrapper, const ImageSection&, const ImageSection&) { return match(wrapper, 0x2B, location); }));
    static const auto readRotation = reinterpret_cast<Read>(FindRegisteredNative("K2_GetActorRotation", 0x3B,
        [&](std::uintptr_t wrapper, const ImageSection&, const ImageSection&) { return match(wrapper, 0x33, rotation); }));
    if (!readLocation || !readRotation) return false;
    alignas(16) std::byte scriptFrame[128]{};
    readLocation(actor, scriptFrame, transform.position);
    readRotation(actor, scriptFrame, transform.rotation);
    return true;
}

void* FindTrackedMenuActor(std::uint8_t player, void* world);

void* FindReloadActor(const PreviewReload& reload) {
    if (auto* actor = FindPreviewActor(reload.alias, reload.world)) return actor;
    return FindTrackedMenuActor(reload.player, reload.world);
}

// All three story actors use the standard controller and share one FIT.
// None of Zack's CharaSpecs has the party's separate _NoBattle asset.
const char* ZackBodySpec(void* type) {
    if (!type) return nullptr;
    const auto body = Field<std::uint64_t>(type, 0x18);
    static const auto standard = CostumeSpec("PC0009_00_Zack_Standard_C");
    static const auto ribbon = CostumeSpec("PC0009_01_Zack_AerithRibbon_C");
    static const auto dirty = CostumeSpec("PC0009_02_Zack_Dirty_C");
    if (body == standard) return DefaultCostume(player_roster::zack)->spec;
    if (body == ribbon) return "PC0009_01_Zack_AerithRibbon";
    if (body == dirty) return "PC0009_02_Zack_Dirty";
    return nullptr;
}

bool RefreshLiveBody(void* actor, std::uint8_t player, bool menu);
void RefreshMoogle(bool menu, void* world = nullptr);

void BeginPreviewRemoval(PreviewReload& reload) {
    auto* actor = FindReloadActor(reload);
    if (!actor) {
        reload = {};
        return;
    }
    reload.hasPlacement = ReadPreviewTransform(actor, reload.placement);
    if (!reload.hasPlacement) {
        reload = {};
        return;
    }
    const auto remove = ResolveNamedCall<int(*)(std::uint64_t), kNamedRemoveMenuActor>();
    const bool hasWeapon = FindPreviewActor(reload.weapon, reload.world) != nullptr;
    remove(reload.alias);
    if (hasWeapon) {
        remove(reload.weapon);
    }
    reload.phase = PreviewPhase::Removing;
    reload.deadline = GetTickCount64() + 3000;
}

void AdvanceMenuPreview(void* manager) {
    auto& reload = previewReload;
    if (!manager || (reload.phase == PreviewPhase::Idle &&
                     Field<std::uint8_t>(manager, kMenuPreviewStage) != kMenuPreviewReady)) {
        return;
    }
    constexpr std::uint8_t menuWorldIndex = 1;
    auto* world = ResolveGetMenuWorld()(menuWorldIndex);
    auto& stage = *reinterpret_cast<std::uint8_t*>(static_cast<std::byte*>(manager) +
                                                    kMenuPreviewStage);
    if (!world || (reload.manager && (reload.manager != manager || reload.world != world))) {
        reload = {};
        std::memset(queuedPreviews, 0, sizeof(queuedPreviews));
        return;
    }

    constexpr std::uint8_t requestPreloads = 1;
    constexpr std::uint8_t waitForPreloads = 2;
    constexpr std::uint8_t spawnPartyActors = 3;
    if (reload.phase == PreviewPhase::Preloading) {
        if (stage == spawnPartyActors) {
            // The game has registered its asset requests and will release them with the scene.
            stage = kMenuPreviewReady;
            if (PreviewAssetsReady(reload)) {
                BeginPreviewRemoval(reload);
            } else {
                if (reload.player != player_roster::zack || !RefreshLiveBody(FindReloadActor(reload), reload.player, true))
                    Log("Outfit preview assets could not be resolved\r\n");
                reload = {};
            }
        } else if (stage != requestPreloads && stage != waitForPreloads) {
            reload = {};
        }
        return;
    }
    if (reload.phase == PreviewPhase::Removing) {
        if (stage == kMenuPreviewReady &&
            ((!FindReloadActor(reload) && !FindPreviewActor(reload.weapon, world)) ||
             GetTickCount64() >= reload.deadline)) {
            // The native spawn queue skips actors that already have a scene registration.
            stage = spawnPartyActors;
            reload.phase = PreviewPhase::Spawning;
        } else if (stage != kMenuPreviewReady) {
            reload = {};
        }
        return;
    }
    if (reload.phase == PreviewPhase::Spawning) {
        if (stage == kMenuPreviewReady) {
            auto* actor = FindReloadActor(reload);
            const auto* type = actor ? Field<void*>(actor, 0x10) : nullptr;
            if (actor && reload.hasPlacement && (type && Field<std::uint64_t>(const_cast<void*>(type), 0x18) == reload.bodyClass)) {
                alignas(16) std::byte hitResult[256]{};
                using Place = std::uint8_t(*)(void*, const float*, const float*,
                                              std::uint8_t, void*, std::uint8_t);
                const auto placed = ResolveNamedCall<std::uint8_t(*)(void*, const float*, const float*, std::uint8_t, void*, std::uint8_t), kNamedPlaceMenuActor>()(actor, reload.placement.position,
                                                       reload.placement.rotation, 0, hitResult, 1);
                if (placed) {
                    Log("Outfit model rebuilt in Materia & Equipment\r\n");
                }
            } else {
                Log("Outfit preview did not register its replacement actor\r\n");
            }
            reload = {};
        } else if (stage > kMenuPreviewReady) {
            reload = {};
        }
        return;
    }

    for (auto& selection : queuedPreviews) {
        if (!selection) {
            continue;
        }
        const auto& costume = *selection;
        selection = nullptr;
        const auto* standard = DefaultCostume(costume.player);
        if (!standard) {
            continue;
        }

        char name[100];
        const auto character = player_roster::characters[costume.player].menu;
        std::snprintf(name, sizeof(name), "%s_MainMenu", character);
        if (costume.player == player_roster::caitSith) {
            // Keep Cait and his Moogle in the native menu scene. Rebuilding
            // just Cait can leave him invisible after the first frame.
            auto* actor = FindTrackedMenuActor(costume.player, world);
            if (!actor) actor = FindPreviewActor(CostumeSpec(name), world);
            if (!actor) Log("Cait Sith menu preview: no actor in this scene\r\n");
            else if (RefreshLiveBody(actor, costume.player, true)) {
                RefreshMoogle(true, world);
                Log("Cait Sith menu preview: updated in place\r\n");
            } else Log("Cait Sith menu preview: unable to apply mesh, skipped rebuild\r\n");
            continue;
        }
        reload.alias = CostumeSpec(name);
        std::snprintf(name, sizeof(name), "%s_Weapon_MainMenu", character);
        reload.weapon = CostumeSpec(name);
        reload.world = world;
        reload.manager = manager;
        reload.player = costume.player;

        auto* actor = FindReloadActor(reload);
        if (!actor) {
            reload = {};
            continue;
        }
        const auto* body = costume.spec;
        if (costume.player == player_roster::zack) {
            body = ZackBodySpec(Field<void*>(actor, 0x10));
            if (!body) {
                reload = {};
                continue;
            }
        }
        std::snprintf(name, sizeof(name), costume.player == player_roster::zack ?
                      "CharaSpec_%s" : "CharaSpec_%s_NoBattle", body);
        reload.spec = CostumeSpec(name);
        std::snprintf(name, sizeof(name), "%s_C", body);
        reload.bodyClass = CostumeSpec(name);
        std::snprintf(name, sizeof(name), "%s_AIBP_C", standard->spec);
        reload.controllerClass = CostumeSpec(name);
        if (PreviewAssetsReady(reload)) {
            BeginPreviewRemoval(reload);
        } else {
            stage = requestPreloads;
            reload.phase = PreviewPhase::Preloading;
        }
        return;
    }
}

void KeepOutfitPanelVisible();
void TickChangingRoomInfo();
void RefreshFitMateria();
void RefreshOutfitOrbit();
void TickWeaponSkins();
namespace zack_menu { void RestoreOutsideZack(); }
void UpdateAlphreidWeaponAttachment();

void TickMenuPreview(void* manager) {
    try {
        if (legacyRuntime) InitializeLegacyNativePortraits();
        PumpNativePortrait();
        RefreshGeneratedPortraits();
    } catch (const std::exception& failure) {
        Log(failure.what());
        Log("\r\n");
    }
    zack_menu::RestoreOutsideZack();
    AdvanceMenuPreview(manager);
    ResolveNamedCall<void(*)(void*), kNamedTickMenuPreview>()(manager);
    TickWeaponSkins();
    UpdateAlphreidWeaponAttachment();
    KeepOutfitPanelVisible();
    TickChangingRoomInfo();
    RefreshOutfitOrbit();
    RefreshFitMateria();
}

void* LoadMenuObject(const wchar_t* name);

namespace modular_outfit {
const loveless::Outfit* Stock(const OutfitChoice& choice) {
    if (choice.custom || !choice.spec) return nullptr;
    static const auto specs = [] {
        std::array<std::uint64_t, std::size(loveless::outfits)> ids{};
        for (std::size_t i = 0; i < ids.size(); ++i) ids[i] = CostumeSpec(loveless::outfits[i].spec);
        return ids;
    }();
    for (std::size_t i = 0; i < specs.size(); ++i)
        if (choice.spec == specs[i]) return &loveless::outfits[i];
    return nullptr;
}

int Value(const outfit_effects::ModularOutfit& profile, const outfit_effects::ModularOption& option);
}

custom_model_import::Appearance LoadOutfitAppearance(const OutfitChoice& choice,
                                                    std::optional<bool> maskHidden = {}) {
    if (choice.custom && choice.custom <= importedOutfits.size()) {
        const auto& outfit = importedOutfits[choice.custom - 1];
        const auto target = legacyRuntime ? mesh_compatibility::Target::Rebirth104
                                                              : mesh_compatibility::Target::Rebirth105;
        const auto appearance = custom_model_import::LoadAppearance(outfit, target);
        if (!appearance.mesh) Log(("Could not load outfit: " + outfit.AppearanceAsset() + "\r\n").c_str());
        return appearance;
    }
    if (choice.spec) {
        const auto* costume = FindCostume(choice.spec);
        if (costume) {
            if (std::string_view(costume->spec) == "PC0000_07_Cloud_Soldier") {
                // Keep the stable FIT identity used by saves. The stock package
                // for Cloud's helmeted mesh uses the SoldierSenior directory.
                return {LoadMenuObject(L"/Game/Character/Player/PC0000_07_Cloud_SoldierSenior/Model/PC0000_07.PC0000_07"), nullptr};
            }
            const auto target = legacyRuntime ? mesh_compatibility::Target::Rebirth104
                                                                  : mesh_compatibility::Target::Rebirth105;
            dresscode_catalog::Outfit stock{};
            std::string spec = costume->spec;
            // The mask shares BodyB with the rest of Cloud's clothing. Use
            // the game's second actor without changing the equipped FIT.
            if (const auto* stockFit = modular_outfit::Stock(choice); stockFit && stockFit->player == 0) {
                if (maskHidden ? *maskHidden : modular_outfit::Value(stockFit->profile, loveless::cloudMask) != 0)
                    spec = loveless::maskless;
            }
            stock.actorPath = "/Game/BluePrint/Character/Player/" + spec + "." + spec;
            const auto model = spec.substr(0, 9);
            stock.meshPath = "/Game/Character/Player/" + spec + "/Model/" + model + "." + model;
            if (costume->player == 4 && costume->unlock == OutfitRequirement::Loveless) {
                stock.meshPath = "/Game/Character/Player/PC0004_08_RedXIII_Dirty/Model/PC0004_08.PC0004_08";
            }
            return custom_model_import::LoadAppearance(stock, target);
        }
    }
    return {};
}

std::uint8_t OutfitPlayerForClass(void* type, bool* stageActor = nullptr) {
    if (stageActor) *stageActor = false;
    if (!type) {
        return kPlayerCount;
    }
    if (ZackBodySpec(type)) return player_roster::zack;
    const auto body = Field<std::uint64_t>(type, 0x18);
    for (const auto& costume : kCostumeLabels) {
        char name[96];
        std::snprintf(name, sizeof(name), "%s_C", costume.spec);
        if (body == CostumeSpec(name)) {
            if (stageActor) *stageActor = costume.unlock == OutfitRequirement::Loveless;
            return costume.player;
        }
    }
    return kPlayerCount;
}

const OutfitChoice* ModelOverride(std::uint8_t player, bool menu) {
    if (player >= kPlayerCount) return nullptr;
    ResolveRestoredFit(player);
    // Wait for the new world's inventory and story flags before checking a
    // restored appearance. The save reader still sees the previous world.
    if (validateLoadedLook[player]) {
        validateLoadedLook[player] = false;
        if (!CanWearLook(player, wardrobe.looks[player])) {
            wardrobe.looks[player] = {};
            Log("Saved outfit appearance unavailable. Matching equipped outfit.\r\n");
        }
    }
    const auto& visible = VisibleOutfit(player, menu);
    return visible.Selected() ? &visible : nullptr;
}

thread_local void* currentFieldOutfitJob = nullptr;

namespace modular_outfit {
void FinalizeFieldWardrobe(std::uint8_t player);
}

void TickFieldOutfitJob(void* job, void* manager) {
    auto* previous = std::exchange(currentFieldOutfitJob, job);
    const auto player = Field<std::uint8_t>(job, 8);
    const auto context = Field<std::uint8_t>(job, 9);
    ResolveNamedCall<void(*)(void*, void*), kNamedTickFieldOutfitJob>()(job, manager);
    currentFieldOutfitJob = previous;
    if (player < kPlayerCount && context == 0) {
        modular_outfit::FinalizeFieldWardrobe(player);
    }
}

struct TrackedFitActor {
    std::uint64_t actor{};
    std::uint64_t mesh{};
    std::size_t custom{};
    std::uint64_t spec{};
    bool tiaraHidden{};
};

std::array<std::array<TrackedFitActor, 2>, kPlayerCount> fitActors;

void SetTrackedWeakObject(std::uint64_t& handle, void* object) {
    ResolveSetWeakObject()(&handle, object);
}

void* TrackedWeakObject(std::uint64_t& handle) {
    return ResolveResolveWeakObject()(&handle);
}

bool HasPendingFieldOutfitRebuild(void* job) {
    if (!job || Field<std::uint8_t>(job, 9) != 0) {
        return false;
    }
    const auto player = Field<std::uint8_t>(job, 8);
    if (player >= kPlayerCount || !fieldOutfitRebuildPending[player] ||
        !Field<std::uint64_t>(job, 0x2C)) {
        return false;
    }
    if (legacyRuntime) return TrackedWeakObject(fitActors[player][0].actor) != nullptr;
    const auto find = ResolveNamedCall<void*(*)(std::uint8_t, std::uint8_t), kNamedGetPartyActor>();
    auto* actor = find(0, player);
    return actor && OutfitPlayerForClass(Field<void*>(actor, 0x10)) == player;
}

std::uint8_t ClassifyFieldOutfitChange(void* job) {
    const auto classify = ResolveNamedCall<std::uint8_t(*)(void*), kNamedClassifyFieldOutfitChange>();
    const auto change = classify(job);
    if (change || !HasPendingFieldOutfitRebuild(job) ||
        !Field<std::uint8_t>(job, 0xA) || !Field<std::uint8_t>(job, 0xB)) {
        return change;
    }

    // The native classifier compares these two transient outfit spec bytes
    // in context zero. Let it initialize its normal replacement state.
    auto& previousSpec = static_cast<std::uint8_t*>(job)[0x78];
    const auto savedSpec = previousSpec;
    previousSpec = Field<std::uint8_t>(job, 0xA8) ^ 1;
    const auto rebuild = classify(job);
    previousSpec = savedSpec;
    Log("FITS classified pending outfit as a native field actor replacement\r\n");
    return rebuild;
}

std::uint8_t FieldOutfitRebuildComparison() {
    const auto current = ResolveNamedCall<std::uint8_t(*)(), kNamedGetFieldPlayer>()();
    auto* job = currentFieldOutfitJob;
    if (!HasPendingFieldOutfitRebuild(job)) {
        return current;
    }
    const auto player = Field<std::uint8_t>(job, 8);
    fieldOutfitRebuildPending[player] = false;
    if (current == player) {
        Log("FITS requested native field actor rebuild for unchanged vanilla outfit\r\n");
        // The caller compares this byte with the job's player before queuing
        // removal. Leave the actual player, outfit slot, and save state intact.
        return kPlayerCount;
    }
    return current;
}

void* FindTrackedMenuActor(std::uint8_t player, void* world) {
    auto* actor = TrackedWeakObject(fitActors[player][1].actor);
    auto* level = actor ? Field<void*>(actor, 0x20) : nullptr;
    return level && Field<void*>(level, 0x20) == world ? actor : nullptr;
}

namespace modular_outfit {
bool Available();
bool IsChoice(const OutfitChoice& choice);
bool CanDiscover(const OutfitChoice& choice);
void Discover(const OutfitChoice& choice, void* mesh);
std::uint8_t Player(const OutfitChoice& choice);
void ApplyToActor(void* actor, const OutfitChoice& choice, bool menu, bool spawned);
}

void SetOutfitMaterialPack(void* actor, const custom_model_import::Appearance& appearance) {
    if (appearance.materialPack) {
        const auto setter = MaterialPackSetter();
        if (setter) setter(actor, appearance.materialPack);
        else if (!legacyRuntime) At<ObjectSetter>(Binding::setMaterialPackFallback)(actor, appearance.materialPack);
    }
}

void ApplyOutfitMaterials(void* actor, std::uint8_t player, bool menu, const OutfitChoice& choice,
                          const custom_model_import::Appearance& appearance) {
    SetOutfitMaterialPack(actor, appearance);
    if (!modular_outfit::Available()) return;
    modular_outfit::Discover(choice, appearance.mesh);
    if (modular_outfit::IsChoice(choice)) {
        auto& tracked = fitActors[player][menu ? 1 : 0];
        SetTrackedWeakObject(tracked.mesh, appearance.mesh);
        tracked.custom = choice.custom;
        tracked.spec = choice.spec;
        modular_outfit::ApplyToActor(actor, choice, menu, true);
    }
}

void* DefaultBodyMesh(void* type) {
    auto* defaults = Field<void*>(type, 0x118);
    auto* base = defaults ? Field<void*>(defaults, 0x288) : nullptr;
    return base ? Field<void*>(base, legacyRuntime ? 0x518 : 0x508) : nullptr;
}

bool CompatibleBodyMesh(void* original, void* mesh) {
    return original && mesh && Field<void*>(original, 0x88) &&
           Field<void*>(mesh, 0x88) == Field<void*>(original, 0x88);
}

// Preserve the live actor's pose and animation Blueprint on mesh changes.
bool SetLiveBodyMesh(void* actor, void* mesh) {
    auto* component = Field<void*>(actor, 0x288);
    const auto offset = legacyRuntime ? 0x518 : 0x508;
    auto* current = component ? Field<void*>(component, offset) : nullptr;
    if (!current || !mesh) return false;
    if (current == mesh) return true;
    const auto slot = SkeletalMeshSetterSlot();
    if (!slot) return false;
    using Setter = void(*)(void*, void*, bool);
    Field<Setter>(Field<void*>(component, 0), slot)(component, mesh, false);
    return Field<void*>(component, offset) == mesh;
}

// Cait and his moogle are separate EndPlayerCharacter instances. Only
// Cait owns the wardrobe, equipment, modular settings, and save identity.
std::array<TrackedFitActor, 2> moogleActors{};

bool IsMoogleClass(void* type) {
    static const auto moogle = CostumeSpec("PC0008_00_Debumoogle_Standard_C");
    return type && Field<std::uint64_t>(type, 0x18) == moogle;
}

void RefreshMoogle(bool menu, void* world) {
    auto& tracked = moogleActors[menu ? 1 : 0];
    auto* actor = TrackedWeakObject(tracked.actor);
    auto* type = actor ? Field<void*>(actor, 0x10) : nullptr;
    if (!IsMoogleClass(type)) return;
    auto* level = Field<void*>(actor, 0x20);
    if (world && (!level || Field<void*>(level, 0x20) != world)) return;

    const auto* choice = ModelOverride(player_roster::caitSith, menu);
    const auto custom = choice ? choice->custom : 0;
    const auto* outfit = custom && custom <= importedOutfits.size() ? &importedOutfits[custom - 1] : nullptr;
    const bool paired = outfit && outfit->player == player_roster::caitSith && !outfit->moogleMeshPath.empty();
    if (!paired && !tracked.custom) return;

    auto* original = DefaultBodyMesh(type);
    auto* mesh = original;
    if (paired) {
        const auto target = legacyRuntime ? mesh_compatibility::Target::Rebirth104
                                          : mesh_compatibility::Target::Rebirth105;
        mesh = custom == tracked.custom ? TrackedWeakObject(tracked.mesh) : nullptr;
        if (!mesh) mesh = custom_model_import::LoadMesh(outfit->moogleMeshPath, target);
        if (!CompatibleBodyMesh(original, mesh)) {
            Log(("Missing or incompatible moogle mesh: " + outfit->moogleMeshPath + "\r\n").c_str());
            mesh = original;
        }
    }
    if (!SetLiveBodyMesh(actor, mesh)) {
        Log("Could not update Cait Sith's moogle mesh\r\n");
        return;
    }
    tracked.custom = mesh == original ? 0 : custom;
    SetTrackedWeakObject(tracked.mesh, tracked.custom ? mesh : nullptr);
}

// Keep the existing actor and pose for Cait's menu previews and for Zack
// in scenes without a costume rebuild job.
bool RefreshLiveBody(void* actor, std::uint8_t player, bool menu) {
    auto* type = actor ? Field<void*>(actor, 0x10) : nullptr;
    if (player >= kPlayerCount || OutfitPlayerForClass(type) != player) return false;
    auto* original = DefaultBodyMesh(type);
    const auto* custom = ModelOverride(player, menu);
    const auto appearance = custom ? LoadOutfitAppearance(*custom) : custom_model_import::Appearance{original};
    if (!CompatibleBodyMesh(original, appearance.mesh) || !SetLiveBodyMesh(actor, appearance.mesh)) return false;
    auto& tracked = fitActors[player][menu ? 1 : 0];
    tracked = {tracked.actor};
    if (custom) ApplyOutfitMaterials(actor, player, menu, *custom, appearance);
    return true;
}

int ChapterProgress();

void* SpawnPartyActor(void* world, void* type, const void* position, const void* rotation,
                      const void* parameters) {
    const auto spawn = ResolveSpawnPartyActor();
    const auto stock = [&]() { return spawn(world, type, position, rotation, parameters); };
    if (!world || !type) {
        return stock();
    }
    const auto worldName = Field<std::uint64_t>(world, 0x18);
    if (worldName != CostumeSpec("MenuRenderingWorld") && worldName != CostumeSpec("EndGame")) {
        return stock();
    }
    const bool menu = worldName == CostumeSpec("MenuRenderingWorld");
    if (IsMoogleClass(type)) {
        auto* actor = stock();
        if (actor) {
            auto& tracked = moogleActors[menu ? 1 : 0];
            tracked = {};
            SetTrackedWeakObject(tracked.actor, actor);
            RefreshMoogle(menu, world);
        }
        return actor;
    }
    bool stageActor{};
    const auto player = OutfitPlayerForClass(type, &stageActor);
    const bool keepOverride = stageActor && KeepLovelessOverride();
    if (stageActor && loveless::UseScriptedCostume(menu, stageActor, ChapterProgress(), keepOverride)) {
        Log(("LOVELESS using scripted costume for player " + std::to_string(player) + "\r\n").c_str());
        return stock();
    }
    const bool legacy = legacyRuntime;
    const auto recordActor = [&](void* actor) {
        if (player < kPlayerCount) {
            auto& tracked = fitActors[player][menu ? 1 : 0];
            tracked = {};
            SetTrackedWeakObject(tracked.actor, actor);
            if (menu && player == player_roster::caitSith)
                Log(actor ? "Cait Sith menu preview: native actor spawned\r\n"
                          : "Cait Sith menu preview: native spawn failed\r\n");
        }
        return actor;
    };
    if (!menu) {
        if (player < kPlayerCount) {
            fieldOutfitRebuildPending[player] = false;
        }
    }
    const auto* custom = ModelOverride(player, menu);
    if (!custom) {
        return recordActor(stock());
    }
    const auto appearance = LoadOutfitAppearance(*custom);
    // The costume actor controls glove visibility. Use the standard actor
    // for Pride of Seventh Heaven without changing the equipped costume slot.
    if (player == player_roster::tifa && appearance.mesh &&
        outfit_appearance::NeedsStandardGloves(*custom, CostumeSpec("PC0002_00_Tifa_Standard"),
            Field<std::uint64_t>(appearance.mesh, 0x18) == CostumeSpec("PC0002_00")) &&
        Field<std::uint64_t>(type, 0x18) != CostumeSpec("PC0002_00_Tifa_Standard_C") &&
        CompatibleBodyMesh(DefaultBodyMesh(type), appearance.mesh)) {
        const auto target = legacy ? mesh_compatibility::Target::Rebirth104
                                   : mesh_compatibility::Target::Rebirth105;
        auto* standard = custom_model_import::LoadNativeClass(
            L"/Game/BluePrint/Character/Player/PC0002_00_Tifa_Standard.PC0002_00_Tifa_Standard_C", target);
        if (standard && Field<std::uint64_t>(standard, 0x18) == CostumeSpec("PC0002_00_Tifa_Standard_C") &&
            CompatibleBodyMesh(DefaultBodyMesh(standard), appearance.mesh)) {
            type = standard;
        } else {
            Log("Tifa standard glove actor unavailable. Keeping the equipped costume actor.\r\n");
        }
    }
    auto* defaults = Field<void*>(type, 0x118);
    auto* component = defaults ? Field<void*>(defaults, 0x288) : nullptr;
    const auto meshOffset = legacy ? 0x518 : 0x508;
    auto* original = component ? Field<void*>(component, meshOffset) : nullptr;
    if (!CompatibleBodyMesh(original, appearance.mesh)) {
        Log("Dresscode outfit is incompatible with the current character skeleton\r\n");
        return recordActor(stock());
    }

    // Spawn and initialize the native actor with the replacement mesh. Restore
    // its template as soon as the engine has copied it into the new instance.
    auto& templateMesh = *reinterpret_cast<void**>(static_cast<std::byte*>(component) + meshOffset);
    templateMesh = appearance.mesh;
    auto* const actor = recordActor(stock());
    templateMesh = original;
    if (actor) ApplyOutfitMaterials(actor, player, menu, *custom, appearance);
    if (!actor) Log("Could not spawn replacement outfit actor\r\n");
    return actor;
}

bool StageChangingRoomOutfit(std::uint8_t player, const OutfitChoice* choice) {
    if (player >= kPlayerCount) {
        return false;
    }
    ResolveRestoredFit(player);
    auto& active = customOutfits[player];
    if (!choice) {
        active = {};
        return true;
    }
    if (!UsesModelOverride(*choice)) {
        return false;
    }
    if (active.custom == choice->custom && active.spec == choice->spec) {
        return true;
    }
    const auto appearance = LoadOutfitAppearance(*choice);
    if (!appearance.mesh) {
        if (const auto* costume = choice->variant < 0 ? FindCostume(choice->spec) : nullptr) {
            char trace[160];
            std::snprintf(trace, sizeof(trace), "FIT trace: could not load outfit mesh for %s\r\n", costume->spec);
            Log(trace);
        }
        return false;
    }
    if (legacyRuntime) {
        if (auto* actor = TrackedWeakObject(fitActors[player][0].actor)) {
            auto* component = Field<void*>(actor, 0x288);
            auto* mesh = component ? Field<void*>(component, 0x518) : nullptr;
            auto* skeleton = mesh ? Field<void*>(mesh, 0x88) : nullptr;
            if (!skeleton || skeleton != Field<void*>(appearance.mesh, 0x88)) return false;
        }
    }
    active = *choice;
    return true;
}

struct InfantryOutfit {
    std::uint8_t player;
    const char* bare;
    const char* helmet;
    const char* standard;
};

constexpr InfantryOutfit kInfantryOutfits[] = {
    {0, "PC0000_08_Cloud_SoldierNoHelmet", "PC0000_07_Cloud_Soldier", "PC0000_00_Cloud_Standard"},
    {2, "PC0002_06_Tifa_SoldierNoHelmet", "PC0002_05_Tifa_Soldier", "PC0002_00_Tifa_Standard"},
    {3, "PC0003_06_Aerith_SoldierNoHelmet", "PC0003_05_Aerith_Soldier", "PC0003_00_Aerith_Standard"},
};

const InfantryOutfit* FindInfantryOutfit(std::uint64_t spec) {
    if (!spec) return nullptr;
    for (const auto& infantry : kInfantryOutfits) {
        if (spec == CostumeSpec(infantry.bare) || spec == CostumeSpec(infantry.helmet)) {
            return &infantry;
        }
    }
    return nullptr;
}

std::uint64_t SharedInfantrySpec(std::uint64_t spec) {
    const auto* infantry = FindInfantryOutfit(spec);
    return infantry ? CostumeSpec(infantry->bare) : spec;
}

std::uintptr_t DirectCallTarget(std::uintptr_t site);
bool IsStoryFlagSet(const char* name);

int ChapterProgress() {
    // The registered Blueprint getter on both Steam builds calls a no-argument
    // database reader and stores its 32-bit result in the return parameter.
    static const auto read = reinterpret_cast<int(*)()>(FindRegisteredNative("GetChapterProgress", 0x2C,
        [](std::uintptr_t wrapper, const ImageSection& code, const ImageSection&) -> std::uintptr_t {
            constexpr std::uint8_t arguments[]{
                0x33, 0xC0, 0x49, 0x8B, 0xD8, 0x48, 0x39, 0x42, 0x20,
                0x0F, 0x95, 0xC0, 0x48, 0x01, 0x42, 0x20, 0xE8};
            constexpr std::uint8_t result[]{0x89, 0x03, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3};
            const auto* instructions = reinterpret_cast<const std::uint8_t*>(wrapper);
            if (std::memcmp(instructions + 0x0F, arguments, sizeof(arguments)) ||
                std::memcmp(instructions + 0x24, result, sizeof(result))) return 0;
            const auto target = DirectCallTarget(wrapper + 0x1F);
            return code.Contains(target, 1) ? target : 0;
        }));
    return read ? read() : 0;
}

bool InNibelheimFlashback() {
    // Chapt_0001 starts at 1000. The return to Kalm is 1510, still in Chapter 1.
    const auto progress = ChapterProgress();
    return progress > 0 ? progress >= 1000 && progress < 1500 : IsStoryFlagSet("stfCmn_Voice_Cloud_Past");
}

// The database can report Standard throughout the flashback. Change only the
// FITS definition, preserving the native model and variant for equip and preview.
std::uint64_t CloudFitSpec(std::uint64_t spec) {
    static const auto dirty = CostumeSpec(kCloudFlashbackDirty);
    static const auto standard = CostumeSpec(kExSoldier.spec);
    if (spec == dirty) return standard;
    if (spec == standard && InNibelheimFlashback()) return CostumeSpec(kCloudFlashback);
    return spec;
}

std::string InfantryHelmetSaveKey(const InfantryOutfit& infantry) {
    return fits_shop::OutfitKey(std::string("appearance:") + infantry.helmet);
}

std::uint64_t ModelOverrideBaseSpec(std::uint8_t player, const OutfitChoice& choice) {
    const auto equipped = EquippedSpec(player);
    const auto* infantry = FindInfantryOutfit(choice.custom ? equipped : choice.spec);
    if (infantry && infantry->player == player) {
        // Leave the infantry actor when equipping an imported FIT so the native
        // rebuild retires its baton. Helmet mesh fallbacks keep the infantry actor.
        return CostumeSpec(choice.custom ? infantry->standard : infantry->bare);
    }
    return equipped;
}

void RefreshEquippedOutfitRow(void* window, int index = -1);

bool fitsEquip104Installed{};

void RefreshOutfitModel(std::uint8_t player) {
    QueueMenuPreview(player, EquippedSpec(player));
    if (player == player_roster::caitSith) RefreshMoogle(false);
    if (player == player_roster::zack && RefreshLiveBody(TrackedWeakObject(fitActors[player][0].actor), player, false)) {
        fieldOutfitRebuildPending[player] = false;
        return;
    }
    fieldOutfitRebuildPending[player] = true;
    if (!player_roster::IsGuest(player)) {
        const auto variant = ResolveNamedCall<int(*)(std::uint8_t), kNamedGetCostumeVariant>()(player);
        ResolveNamedCall<void(*)(std::uint8_t, int), kNamedSetCostumeVariant>()(player, variant);
    }
    ResolveNamedCall<void(*)(std::uint8_t), kNamedRequestFieldUpdate>()(0);
}

void QueueOutfitChange(void* window, std::uint8_t player, const OutfitChoice& selected) {
    if (!window || player >= kPlayerCount) return;
    if (legacyRuntime && !fitsEquip104Installed) return;
    ResolveRestoredFit(player);
    auto& custom = customOutfits[player];
    if (IsMainMenuFitChangeLocked()) {
        return;
    }
    if (player_roster::IsGuest(player)) {
        if (selected.custom != custom.custom &&
            StageChangingRoomOutfit(player, selected.custom ? &selected : nullptr)) {
            RefreshOutfitModel(player);
        }
        return;
    }
    if (UsesModelOverride(selected)) {
        if ((selected.custom != custom.custom || selected.spec != custom.spec) &&
            StageChangingRoomOutfit(player, &selected)) {
            const auto equipped = EquippedSpec(player);
            const auto spec = ModelOverrideBaseSpec(player, selected);
            const auto variant = spec == equipped ? ResolveNamedCall<int(*)(std::uint8_t), kNamedGetCostumeVariant>()(player)
                : ResolveNamedCall<int(*)(std::uint8_t, std::uint64_t), kNamedFindCostumeVariant>()(player, spec);
            QueueMenuPreview(player, spec);
            if (player == player_roster::caitSith) RefreshMoogle(false);
            fieldOutfitRebuildPending[player] = spec == equipped;
            ResolveNamedCall<void(*)(std::uint8_t, int), kNamedSetCostumeVariant>()(player, variant);
            ResolveNamedCall<void(*)(std::uint8_t), kNamedRequestFieldUpdate>()(0);
            Log("Queued a custom outfit for the native character rebuild\r\n");
        }
        return;
    }
    const auto* pending = PendingOutfit(window, player);
    if (!UsesModelOverride(custom) && selected.spec == (pending ? pending->spec : EquippedSpec(player))) {
        return;
    }
    const auto previousVariant = ResolveNamedCall<int(*)(std::uint8_t), kNamedGetCostumeVariant>()(player);
    fieldOutfitRebuildPending[player] = UsesModelOverride(custom) && previousVariant == selected.variant;
    custom = {};
    if (!pendingOutfitWindow ||
        ResolveResolveWeakObject()(&pendingOutfitWindow) != window) {
        std::memset(pendingOutfits, 0, sizeof(pendingOutfits));
        ResolveSetWeakObject()(&pendingOutfitWindow, window);
    }
    ResolveNamedCall<void(*)(std::uint8_t, int), kNamedSetCostumeVariant>()(player, selected.variant);
    pendingOutfits[player] = selected;
    ResolveNamedCall<void(*)(std::uint8_t), kNamedRequestFieldUpdate>()(0);
    QueueMenuPreview(player, selected.spec);
    if (player == player_roster::caitSith) RefreshMoogle(false);
    Log("Outfit change queued through Rebirth's field update\r\n");
}

struct OutfitDetails {
    std::uint64_t panel;
    std::uint64_t window;
    std::uint8_t player;
    OutfitChoice choice;
};

OutfitDetails outfitDetails{};
void CloseOutfitList(void* window);
struct BoothDialog {
    std::uint64_t panel{};
    std::uint64_t menu{};
    int row{};
    std::vector<changing_room::Button> buttons;
    std::optional<changing_room::Command> pending;
};
BoothDialog boothDialog;

void CloseConfirmedMessage(void* panel) {
    if (boothDialog.panel && ResolveResolveWeakObject()(&boothDialog.panel) == panel) {
        const auto choice = Field<int>(panel, 0x3CC);
        // Native close still dispatches its own delegates. Open any follow-up
        // panel on the next menu tick, outside that input dispatch.
        boothDialog.panel = 0;
        if (choice >= 0 && static_cast<std::size_t>(choice) < boothDialog.buttons.size())
            boothDialog.pending = boothDialog.buttons[choice].command;
        boothDialog.buttons.clear();
        ResolveNamedCall<void(*)(void*), kNamedCloseMessagePanel>()(panel);
        return;
    }
    if (outfitDetails.panel && ResolveResolveWeakObject()(&outfitDetails.panel) == panel) {
        const auto choice = Field<int>(panel, 0x3CC);
        auto details = outfitDetails;
        outfitDetails = {};
        ResolveNamedCall<void(*)(void*), kNamedCloseMessagePanel>()(panel);
        if (choice == 0) {
            if (auto* window = ResolveResolveWeakObject()(&details.window)) {
                QueueOutfitChange(window, details.player, details.choice);
                RefreshEquippedOutfitRow(window);
            }
        }
        return;
    }
    const bool isOutfitDialog = outfitDialog.panel &&
        ResolveResolveWeakObject()(&outfitDialog.panel) == panel;
    const int choice = isOutfitDialog ? Field<int>(panel, 0x3CC) : -1;
    ResolveNamedCall<void(*)(void*), kNamedCloseMessagePanel>()(panel);
    if (!isOutfitDialog) {
        return;
    }

    const auto confirmed = outfitDialog;
    outfitDialog = {};
    if (choice < 0 || static_cast<std::size_t>(choice) >= confirmed.choices.size()) {
        return;
    }

    auto windowHandle = confirmed.window;
    QueueOutfitChange(ResolveResolveWeakObject()(&windowHandle),
                      confirmed.player, confirmed.choices[choice]);
}

struct Size {
    float width;
    float height;
};

void MeasureCategory(void* context, void* frame, Size* size) {
    ResolveNamedCall<void(*)(void*, void*, Size*), kNamedEquipmentMeasureCategory>()(context, frame, size);
    // Give the full-size row icons breathing room without scaling the widgets.
    size->height += 6.0f;
}

struct CanvasOffsets {
    float left;
    float top;
    float right;
    float bottom;
};

void* FindWidget(void* owner, const char* name) {
    const auto objectName = CostumeSpec(name);
    return ResolveEquipmentFindWidget()(
        owner, &objectName);
}

bool IsCanvasSlot(void* slot);

void ShiftCanvasWidget(void* widget, float verticalShift, float heightChange = 0.0f) {
    auto* slot = widget ? Field<void*>(widget, 0x28) : nullptr;
    if (!slot) return;
    if (!IsCanvasSlot(slot)) {
        auto* type = Field<void*>(slot, 0x10);
        const auto canvasType = CostumeSpec("CanvasPanelSlot");
        while (type && Field<std::uint64_t>(type, 0x18) != canvasType) {
            type = Field<void*>(type, 0x40);
        }
        if (!type) return;
    }
    auto offsets = Field<CanvasOffsets>(slot, 0x38);
    offsets.top += verticalShift;
    offsets.bottom += heightChange;
    ResolveNamedCall<void(*)(void*, const CanvasOffsets*), kNamedSetCanvasOffsets>()(slot, &offsets);
}

void SetRowTransform(void* widget, Size translation, float scale = 1.0f) {
    if (widget) {
        auto* transform = reinterpret_cast<Size*>(static_cast<std::byte*>(widget) + 0x90);
        transform[0] = translation;
        transform[1] = {scale, scale};
        ResolveNamedCall<void(*)(void*, Size), kNamedSetWidgetPivot>()(widget, {0.0f, 0.5f});
        ResolveNamedCall<void(*)(void*), kNamedInvalidateWidget>()(widget);
    }
}

std::vector<std::uint64_t> compactEquipmentStatuses;
std::uint64_t equipmentWindow{};
constexpr int kStatsPerColumn = 5;
constexpr float kStatRowHeight = 35.0f;
constexpr float kStatColumnWidth = 230.0f;
constexpr int kSpeedStat = 9;
constexpr std::size_t kSpeedValueOffset = 0x45C;
constexpr std::size_t kStatusStatOffsets[] = {
    0x448, 0x44C, 0x450, 0x454, 0x438, 0x43C, 0x440, 0x444, 0x458, kSpeedValueOffset,
};
const outfit_effects::Effects* highlightedEffects{};
std::array<int, std::size(outfit_effects::stats)> highlightedStatDeltas{};
bool showingFitComparison{};

bool IsEquipmentStatus(void* status) {
    if (!status) return false;
    const auto resolve = ResolveResolveWeakObject();
    if (FrameworkOwnsLayout()) {
        auto* window = resolve(&equipmentWindow);
        return window && Field<void*>(window, 0x4F0) == status;
    }
    return std::any_of(compactEquipmentStatuses.begin(), compactEquipmentStatuses.end(),
        [&](auto& handle) { return resolve(&handle) == status; });
}

bool IsCanvasSlot(void* slot) {
    const auto type = Binding::canvasSlotVtable;
    return slot && Field<void*>(slot, 0) == At<void*>(type);
}

int ProjectedStat(long long value, int percentage) {
    const auto scaled = std::llround(value * (100.0 + percentage) / 100.0);
    return static_cast<int>(std::clamp(scaled, 0LL, static_cast<long long>(INT_MAX)));
}

bool SetSpeedValuePanelPosition(void* value, float left) {
    auto* valueSlot = value ? Field<void*>(value, 0x28) : nullptr;
    auto* panel = valueSlot ? Field<void*>(valueSlot, 0x28) : nullptr;
    auto* panelSlot = panel ? Field<void*>(panel, 0x28) : nullptr;
    if (!IsCanvasSlot(panelSlot)) return false;
    auto bounds = Field<CanvasOffsets>(panelSlot, 0x38);
    if (bounds.left != left) {
        bounds.left = left;
        ResolveNamedCall<void(*)(void*, const CanvasOffsets*), kNamedSetCanvasOffsets>()(panelSlot, &bounds);
    }
    return true;
}

constexpr float kStockStatusValuePanelX = 284.0f;
constexpr float kCompactStatusValueShift = -128.0f;

void SetPickerText104(void* label, const GameArray<wchar_t>& text);

void SetCompactComparisonLabel(void* label, int index) {
    if (!label) {
        return;
    }
    // Use the same localized labels as the stock row. Reserve the rest of
    // the name column for the signed difference, even for wide glyphs.
    const bool legacy = legacyRuntime;
    const auto& stock = At<const GameArray<wchar_t>*>(Binding::statusLabelKeys)[index];
    if (!stock.data || stock.count <= 1 || stock.count > 128) {
        return;
    }
    const auto name = ResolveGameText(stock.data, label);
    if (name.empty()) return;
    constexpr int widthBudget = 45;
    constexpr int ellipsisWidth = 9;
    int width = 0;
    std::size_t length = 0;
    std::size_t ellipsisLength = 0;
    for (const auto ch : name) {
        const int glyphWidth = ch > 0x7F ? 9 : ch == L' ' || ch == L'i' || ch == L'l' ? 3 : 6;
        if (width + glyphWidth > widthBudget || (ch >= 0xD800 && ch <= 0xDFFF)) {
            break;
        }
        width += glyphWidth;
        ++length;
        if (width <= widthBudget - ellipsisWidth) {
            ellipsisLength = length;
        }
    }
    const auto text = length == name.size() ? name :
        name.substr(0, ellipsisLength) + L"..";
    const auto count = static_cast<int>(text.size() + 1);
    (legacy ? SetPickerText104 : SetText)(label, {text.c_str(), count, count});
}

void SetupStatusRow(void* status, void* row, int index) {
    const bool equipment = row && IsEquipmentStatus(status);
    const bool legacy = legacyRuntime;
    const auto stock = ResolveNamedCall<void(*)(void*, void*, int), kNamedSetupStatusRow>();
    if ((FrameworkOwnsLayout() && !showingFitComparison) || !equipment || index < 0 || index >= 2 * kStatsPerColumn) {
        stock(status, row, index);
        return;
    }

    // Both values live in the UI widget. Feed only the native row formatter
    // a forecast, then restore the comparison state for the next consumer.
    const auto offset = kStatusStatOffsets[index];
    const auto original = Field<int>(status, offset);
    auto* bytes = static_cast<std::byte*>(status);
    auto& comparison = *reinterpret_cast<int*>(bytes + offset + 0x6C);
    auto& compare = *reinterpret_cast<std::uint8_t*>(bytes + 0x4E8);
    bool hasDelta = compare && comparison != original;
    if (showingFitComparison) {
        const auto candidate = static_cast<long long>(original) + highlightedStatDeltas[index];
        const auto forecast = ProjectedStat(candidate, 0);
        hasDelta = forecast != original;
        const auto savedValue = comparison;
        const auto savedMode = compare;
        comparison = forecast;
        compare = 1;
        stock(status, row, index);
        comparison = savedValue;
        compare = savedMode;
    } else {
        stock(status, row, index);
    }
    // The forecast is content. All transforms belong to the shared panel.
    if (FrameworkOwnsLayout()) return;
    const float columnX = (index % 2) * kStatColumnWidth;
    const float rowY = (index / 2 - index) * kStatRowHeight;
    SetRowTransform(row, {columnX, rowY});
    auto* label = Field<void*>(row, 0x3D0);
    auto* value = Field<void*>(row, 0x3D8);
    SetRowTransform(label, {0.0f, 0.0f}, 0.88f);
    SetVisibility(label, kHitTestInvisible);
    if (hasDelta) {
        SetCompactComparisonLabel(label, index);
    }
    // The list recycles Speed's cell for other stats, so reset its panel on reuse.
    const bool positioned = SetSpeedValuePanelPosition(value, kStockStatusValuePanelX +
        (index == kSpeedStat ? kCompactStatusValueShift : 0.0f));
    SetRowTransform(value, {index == kSpeedStat && (!legacy || positioned)
        ? 0.0f : kCompactStatusValueShift, 0.0f}, 0.88f);
    if (legacy && index == kSpeedStat) SetVisibility(value, kHitTestInvisible);
    auto* delta = Field<void*>(row, 0x3E0);
    // Speed's widget has a different stock origin from the other rows.
    SetRowTransform(delta, {index == kSpeedStat ? -108.0f : -242.0f, 0.0f}, 0.78f);
}

void SetupExpandedStatusRow(void* status, void* row, int index) {
    ResolveNamedCall<void(*)(void*, void*, int), kNamedSetupExpandedStatusRow>()(
        status, row, index);
    if (!row || !IsEquipmentStatus(status)) {
        return;
    }

    // Both pages reuse the same cells. Restore the stock full-width layout.
    constexpr Size origin{};
    SetRowTransform(row, origin);
    SetRowTransform(Field<void*>(row, 0x3D0), origin);
    SetVisibility(Field<void*>(row, 0x3D0), kHitTestInvisible);
    auto* value = Field<void*>(row, 0x3D8);
    SetSpeedValuePanelPosition(value, kStockStatusValuePanelX);
    SetRowTransform(value, origin);
    SetRowTransform(Field<void*>(row, 0x3E0), origin);
}

void CompactStatusBackground(void* owner) {
    ShiftCanvasWidget(FindWidget(owner, "Bg"), 0.0f, -kStatsPerColumn * kStatRowHeight);
    const char* const hiddenDividers[] = {"Line_6", "Line_7", "Line_8", "Line_9", "Line_10"};
    for (const auto* name : hiddenDividers) {
        SetVisibility(FindWidget(owner, name), kCollapsed);
    }
}

constexpr int kPickerVisibleRows = 10;

bool BeginEquipmentLayout(void* widget, std::vector<std::uint64_t>& configured) {
    if (!widget) return false;
    const auto resolve = ResolveResolveWeakObject();
    configured.erase(std::remove_if(configured.begin(), configured.end(),
        [&](auto& handle) { return !resolve(&handle); }), configured.end());
    if (std::any_of(configured.begin(), configured.end(),
                    [&](auto& handle) { return resolve(&handle) == widget; })) {
        return false;
    }
    ResolveSetWeakObject()(&configured.emplace_back(0), widget);
    return true;
}

void ConfigureCompactAttributes(void* window) {
    ResolveSetWeakObject()(&equipmentWindow, window);
    constexpr float attributesShift = kStatsPerColumn * kStatRowHeight;
    auto* status = Field<void*>(window, 0x4F0);
    if (!status) return;
    static std::vector<std::uint64_t> configuredWindows;
    if (BeginEquipmentLayout(window, configuredWindows)) {
        ShiftCanvasWidget(FindWidget(window, "ListTitle_Status"), attributesShift);
        ShiftCanvasWidget(FindWidget(window, "Txt_ListTitle_Status"), attributesShift);
        ShiftCanvasWidget(FindWidget(window, "Pnl_StatusListBg"), attributesShift);
        CompactStatusBackground(window);
    }
    if (BeginEquipmentLayout(status, compactEquipmentStatuses)) {
        ShiftCanvasWidget(status, attributesShift);
        CompactStatusBackground(status);
        if (auto* list = Field<void*>(status, 0x400)) {
            ResolveNamedCall<void(*)(void*), kNamedRefreshItems>()(list);
        }
    }
}

void ConfigureEquipmentLayout(void* window) {
    ConfigureCompactAttributes(window);
    static std::vector<std::uint64_t> configuredCategories, configuredMateria, configuredPickers;
    if (auto* categories = Field<void*>(window, 0x538);
        BeginEquipmentLayout(categories, configuredCategories)) {
        ShiftCanvasWidget(categories, 0.0f, 62.0f);
    }
    if (auto* materia = FindWidget(window, "Pnl_MateriaSelect");
        BeginEquipmentLayout(materia, configuredMateria)) {
        ShiftCanvasWidget(materia, 52.0f);
    }
    if (auto* picker = Field<void*>(window, 0x540); BeginEquipmentLayout(picker, configuredPickers)) {
        constexpr float pickerGrowth = (kPickerVisibleRows - 7) * 52.0f;
        ShiftCanvasWidget(picker, 0.0f, pickerGrowth);
        ShiftCanvasWidget(FindWidget(picker, "Bg"), 0.0f, pickerGrowth);
        ShiftCanvasWidget(FindWidget(picker, "SelectList"), 0.0f, pickerGrowth);
        if (auto* list = Field<void*>(picker, 0x3D0)) {
            ResolveNamedCall<void(*)(void*, int), kNamedSetDesiredCount>()(list, kPickerVisibleRows);
        }
    }
}

void RefreshCharacterSelectorAttributes(void* window) {
    ConfigureCompactAttributes(window);
    const auto refresh = Binding::refreshCharacterSelector;
    At<void(*)(void*)>(refresh)(window);
}

void RefreshCategories(void* list) {
    ResolveNamedCall<void(*)(void*, bool), kNamedSetVariableItemSize>()(list, true);
    ResolveNamedCall<void(*)(void*, int), kNamedSetDesiredCount>()(list, kOutfits + 1);
    ResolveNamedCall<void(*)(void*, int), kNamedSetItemCount>()(list, kOutfits + 1);
    ResolveNamedCall<void(*)(void*), kNamedRefreshItems>()(list);
    Log("Equipment category list refreshed with four rows\r\n");
}

void UpdateOutfitOrbit(void* window);
std::uint64_t equipmentOrbitWindow{};
std::uint8_t orbitFlashPlayer = kNoPlayer;
ULONGLONG orbitFlashStarted{};

// The native menu tests only the player. Carry the actual category through
// each synchronous callback, including when FITS borrows the accessory row.
namespace guest_equipment {
using CanChange = bool(*)(std::uint8_t);
CanChange original{};
thread_local int category = -1;

struct CategoryScope {
    int previous;
    explicit CategoryScope(int index) : previous(std::exchange(category, index)) {}
    ~CategoryScope() { category = previous; }
};

bool CanChangeHere(std::uint8_t player) {
    const bool cosmetic = category == kWeapon || category == kOutfits;
    if (player == player_roster::zack) return cosmetic;
    if (player == player_roster::sephiroth && cosmetic) return true;
    return original(player);
}

bool CanRemoveGear(std::uint8_t player) {
    return player != player_roster::zack && original(player);
}

GameArray<wchar_t> LockedGearName(std::uint8_t player, int index) {
    if (player == player_roster::zack) {
        if (index == kArmor) return GameText(L"Genji Armor");
        if (index == kAccessories) return GameText(L"Divine Slayer");
    }
    return {};
}

const std::uint64_t* zackMateriaFlag{};
bool CanEditMateria(const std::uint64_t* flag) {
    return flag != zackMateriaFlag &&
        ResolveNamedCall<bool(*)(const std::uint64_t*), kNamedTestStoryFlag>()(flag);
}

std::wstring WeaponName(std::uint8_t player, void* label) {
    // Zack's W_TSW_9001 shares the Buster Sword localization key with Cloud.
    const bool masamune = player == player_roster::sephiroth;
    auto name = ResolveGameText(masamune ? L"$Item_W_SWD_0001" : L"$Item_W_TSW_0001", label);
    if (name.empty()) name = masamune ? L"Masamune" : L"Buster Sword";
    return name;
}

std::wstring WeaponDescription(std::uint8_t player, void* body) {
    const bool masamune = player == player_roster::sephiroth;
    // Zack shares Cloud's item text, but the sword has a different story in his hands.
    std::wstring text = masamune
        ? L"A katana of extraordinary length, wielded in Sephiroth's left hand. Tales of its silver arc spread far beyond the battlefields of Wutai."
        : L"A massive broadsword with a pristine edge, inherited from a friend. To Zack, it still carries the weight of a promise.";
    // Masamune references a BattleAbility. Zack's W_TSW_9001 has no learning
    // counter or ability, so describe his own command without a proficiency bar.
    const auto ability = ResolveGameText(masamune ? L"$PC0010_AtkBurst02" : L"$PC0009_AtkBurst01_Lv1", body);
    const auto help = ResolveGameText(masamune ? L"$PC0010_AtkBurst02_help" : L"$PC0009_AtkBurst01_help", body);
    if (!ability.empty() && !help.empty()) {
        text += L"\n\n<color=orange>" + ability + L"</color>\n" + help;
    }
    return text;
}

// Hover and unhover run after the setup scope has ended. Track the actual
// cells so the armor and accessory animations still use the game's choice.
std::uint64_t weaponRow{}, outfitRow{};
const std::uint64_t* enabledHover{};

void PlayCategoryHover(void* row, std::uint64_t animation, float start, int loops, int mode, float speed) {
    if (row && (ResolveResolveWeakObject()(&weaponRow) == row || ResolveResolveWeakObject()(&outfitRow) == row))
        animation = *enabledHover;
    ResolveNamedCall<void(*)(void*, std::uint64_t, float, int, int, float), kNamedPlayWidgetAnimation>()(
        row, animation, start, loops, mode, speed);
}
}

void SetupCategory(void* window, void* row, int index) {
    static std::uint64_t dimmedRow{};
    if (index == kWeapon || index == kOutfits) {
        auto& handle = index == kWeapon ? guest_equipment::weaponRow : guest_equipment::outfitRow;
        handle = 0;
        if (row && player_roster::IsGuest(SelectedPlayer(window))) ResolveSetWeakObject()(&handle, row);
    }
    const auto setOpacity = ResolveNamedCall<void(*)(void*, float), kNamedSetRenderOpacity>();
    if (row && ResolveResolveWeakObject()(&dimmedRow) == row) {
        setOpacity(row, 1.0f);
        dimmedRow = 0;
    }
    const auto original = ResolveNamedCall<void(*)(void*, void*, int), kNamedSetupCategory>();
    {
        guest_equipment::CategoryScope scope(index);
        original(window, row, index == kOutfits ? kAccessories : index);
    }
    if (!row) {
        return;
    }

    if (FrameworkOwnsLayout()) ResolveSetWeakObject()(&equipmentWindow, window);
    else ConfigureEquipmentLayout(window);
    ResolveSetWeakObject()(&equipmentOrbitWindow, window);

    const auto player = SelectedPlayer(window);
    if (const auto gear = guest_equipment::LockedGearName(player, index); gear.data) {
        // Labels only. Preserve the native lock, icons, stats, and inventory.
        if (auto* label = Field<void*>(row, 0x3C8)) SetText(label, gear);
    }
    if (index == kWeapon && player_roster::IsGuest(player)) {
        // The stock name still carries the disabled style after the lock is removed.
        if (auto* label = Field<void*>(row, 0x3C8)) {
            const auto name = guest_equipment::WeaponName(player, label);
            const int length = static_cast<int>(name.size() + 1);
            SetText(label, {name.c_str(), length, length});
            setOpacity(label, 1.0f);
        }
    }
    if (index == kOutfits) {
        SetOutfitName(window, Field<void*>(row, 0x3C8));
        SetCostumeIcon(Field<void*>(row, 0x3D8));
        if (IsMainMenuFitChangeLocked()) {
            setOpacity(row, 0.45f);
            ResolveSetWeakObject()(&dimmedRow, row);
        }
        UpdateOutfitOrbit(window);
        static bool logged;
        if (!logged) {
            Log("Outfits row set up\r\n");
            logged = true;
        }
    }
}

std::uint64_t outfitCategoryWindow{};
std::uint64_t fitsFocusWindow{};
bool restoreFitsFocus{};
void FocusListRow(void* list, int index);
void UpdateModifierPrompt(void* prompt, std::uint8_t player);
void SetOutfitComparison(void* window, const outfit_effects::Effects* effects,
                         const OutfitChoice* choice = nullptr);
bool OutfitModifiersEnabled(std::uint8_t player);
const outfit_effects::Effects* WornOutfitEffects(void* window);

void SelectCategory(void* window, int index) {
    const auto original = ResolveNamedCall<void(*)(void*, int), kNamedSelectCategory>();
    // Set Materia restores the saved native category during its closing
    // state. Restore list focus before that transition exposes the orbit.
    if (index == kAccessories && Field<std::uint8_t>(window, 0x590) == 16 &&
        restoreFitsFocus && ResolveResolveWeakObject()(&fitsFocusWindow) == window) {
        index = kOutfits;
        restoreFitsFocus = false;
        if (auto* category = Field<void*>(window, 0x538)) {
            if (auto* list = Field<void*>(category, 0x3D0)) {
                FocusListRow(list, kOutfits);
            }
        }
    }
    if (index != kOutfits) {
        if (ResolveResolveWeakObject()(&outfitCategoryWindow) == window) {
            if (auto* category = Field<void*>(window, 0x538)) {
                UpdateModifierPrompt(Field<void*>(category, 0x3E8), kNoPlayer);
            }
            outfitCategoryWindow = 0;
            SetOutfitComparison(window, nullptr);
        }
        original(window, index);
        return;
    }

    // The accessory category initializes the native Remove prompt and input glyph.
    original(window, kAccessories);
    ResolveSetWeakObject()(&outfitCategoryWindow, window);
    SetText(Field<void*>(window, 0x520), GameText(kLabel));
    if (void* category = Field<void*>(window, 0x538)) {
        SetVisibility(Field<void*>(category, 0x3E0), kCollapsed);
        const auto player = SelectedPlayer(window);
        UpdateModifierPrompt(Field<void*>(category, 0x3E8), player);
        SetOutfitComparison(window, OutfitModifiersEnabled(player) ? WornOutfitEffects(window) : nullptr);
    }
    UpdateOutfitOrbit(window);
    Log("Outfits row focused\r\n");
}

#ifdef REBIRTH_NATIVE_PICKER
bool OpenCostumePicker(void* manager, void* equipmentWorld) {
    auto* holder = Field<void*>(manager, 0x248);
    auto* fieldWorld = ResolveNamedCall<void*(*)(), kNamedGetFieldWorld>()();
    if (!holder || !fieldWorld) {
        Log("Changing-room menu has no field-world context\r\n");
        return false;
    }

    // Use the stock holder and the cooked ChangeClothes_Top class. The field
    // event also controls world actors and cameras, so enter at the widget.
    const auto title = GameText(kLabel);
    const auto show = ResolveNamedCall<void(*)(void*, const GameArray<wchar_t>*), kNamedShowOutfitMessage>();
    const auto resolve = ResolveResolveWeakObject();
    show(equipmentWorld, &title);
    auto* picker = resolve(holder);
    if (!picker && fieldWorld != equipmentWorld) {
        show(fieldWorld, &title);
        picker = resolve(holder);
    }
    if (!picker) {
        Log("Rebirth could not create ChangeClothes_Top\r\n");
        return false;
    }

    constexpr int pauseMenuLayer = 0x7C6;
    ResolveNamedCall<void(*)(void*, int), kNamedSetPickerLayer>()(picker, pauseMenuLayer);
    Log("Vanilla ChangeClothes_Top opened from Equipment\r\n");
    return true;
}
#endif

struct VisibilityChange {
    std::uint64_t widget;
    std::uint8_t value;
};

void* EquipmentPickerList(void* window) {
    auto* panel = Field<void*>(window, 0x540);
    return panel ? Field<void*>(panel, 0x3D0) : nullptr;
}

// The scroll box moves its arrow independently of the cell's blue background.
// Stock equipment setup replaces the button's Blueprint hover delegates with
// native handlers that play BtnHover. Our rows can get either a recycled cell
// with those handlers or a fresh one that still needs the animation.
struct PickerHighlight {
    int selected = -1;
    std::uint64_t animated{};

    static void Play(void* row, bool reverse) {
        static const auto hover = CostumeSpec("BtnHover");
        ResolveNamedCall<void(*)(void*, std::uint64_t, float, int, int, float), kNamedPlayWidgetAnimation>()(
            row, hover, 0.0f, 1, reverse ? 1 : 0, 1.0f);
    }

    void Show(void* row) {
        auto* previous = animated ? TrackedWeakObject(animated) : nullptr;
        if (previous && previous == row) return;
        if (previous) Play(previous, true);
        animated = 0;
        auto* button = row ? FindWidget(row, "MainMenu_Btn") : nullptr;
        if (!button) return;
        auto* event = unreal::Property(Field<void*>(button, 0x10), "OnHovered", true);
        const int offset = unreal::Offset(event, sizeof(GameArray<void*>));
        if (offset < 0 || Field<GameArray<void*>>(button, offset).count <= 0) return;
        SetTrackedWeakObject(animated, row);
        Play(row, false);
    }

    void Select(void* list, int index) {
        selected = index;
        Show(list && index >= 0 ?
            ResolveNamedCall<void*(*)(void*, int), kNamedGetListRow>()(list, index) : nullptr);
    }

    void Bind(void* row, int index) {
        // Scrolling can materialize the selected row after the selection callback.
        if (index == selected) Show(row);
        else if (animated && TrackedWeakObject(animated) == row) Show(nullptr);
    }

    void Clear() { Select(nullptr, -1); }
};

struct FitInfoScroll {
    std::uint64_t infoScroll{};
    std::uint64_t infoText{};
    std::vector<std::uint64_t> infoTextRuns;
    std::uint64_t infoScrollPrompt{};
    std::uint64_t infoScrollTrack{};
    std::uint64_t infoScrollThumb{};
    ULONGLONG infoScrollTick{};
    std::array<DWORD, XUSER_MAX_COUNT> infoScrollGamepadPackets{};
    bool infoScrollUsesGamepad{};
};

// Read the packed bit from FBoolProperty so neighboring flags are preserved.
struct ReflectedBit {
    int offset{};
    std::uint8_t mask{};

    static ReflectedBit From(void* property) {
        if (!property) return {};
        const auto size = Field<std::uint8_t>(property, 0x78);
        const auto byte = Field<std::uint8_t>(property, 0x79);
        const int field = unreal::Offset(property, size);
        if (field < 0 || byte >= size) return {};
        const auto bit = Field<std::uint8_t>(property, 0x7A);
        if (!bit || (bit & (bit - 1)) || bit != Field<std::uint8_t>(property, 0x7B)) return {};
        return {field + byte, bit};
    }
};

struct PortraitStreaming {
    std::uint64_t texture{};
    ReflectedBit resident;

    void Release() {
        if (!texture) return;
        if (auto* object = TrackedWeakObject(texture)) {
            static_cast<std::uint8_t*>(object)[resident.offset] &= static_cast<std::uint8_t>(~resident.mask);
        }
        texture = 0;
    }

    static void* Texture(void* artwork, const std::string& path);
    void Request(void* artwork);
};

struct PickerName {
    std::uint64_t row{}, label{};
    int index{};
    std::wstring full;
    float available{}, width{};
    outfit_ticker::Motion motion;
    std::uint64_t clip{}, moving{};
    float opacity{};

    void Stop();
};

struct OutfitList : FitInfoScroll {
    PickerHighlight highlight;
    std::vector<PickerName> names;
    std::uint64_t footer{};
    int footerTextOffset{};
    std::wstring originalHints;
    std::wstring displayedHints;
    bool hintsDirty = true;
    std::optional<bool> displayedModifierState;
    std::wstring displayedInfo;
    std::uint64_t window;
    OutfitDialog options;
    std::vector<outfit_effects::FamilyRow> families;
    std::vector<OutfitChoice> rootChoices;
    int openFamily = -1;
    OutfitChoice modularFit{};
    int modularChoiceRow = -1;
    int modularChoiceValue = 0;
    bool refreshing = false;
    bool appearance = false;
    std::uint8_t previousState;
    int previousCategory;
    std::vector<VisibilityChange> visibility;
    struct OpacityChange { std::uint64_t widget; float value; };
    std::vector<OpacityChange> opacity;
    std::uint64_t portraitWidget;
    Size portraitScale;
    std::uint64_t portraitAsset;
    PortraitStreaming streaming;
    int highlighted;
};

OutfitList outfitList{};

namespace modular_outfit {

const modular_native::Bindings& Native() {
    static const auto bindings = [] {
        const auto* pe = ImageAt<const IMAGE_NT_HEADERS64*>(ImageAt<const IMAGE_DOS_HEADER*>(0)->e_lfanew);
        const auto* header = IMAGE_FIRST_SECTION(pe);
        modular_native::Section text{}, data{};
        const auto imageSize = pe->OptionalHeader.SizeOfImage;
        for (unsigned i = 0; i < pe->FileHeader.NumberOfSections; ++i, ++header) {
            const auto rva = header->VirtualAddress;
            const auto size = header->Misc.VirtualSize;
            if (rva >= imageSize || size > imageSize - rva) continue;
            const modular_native::Section section{ImageAt<const std::byte*>(rva), size};
            if (std::memcmp(header->Name, ".text\0", 6) == 0 &&
                (header->Characteristics & IMAGE_SCN_MEM_EXECUTE)) text = section;
            if (std::memcmp(header->Name, ".data\0", 6) == 0 &&
                (header->Characteristics & IMAGE_SCN_MEM_WRITE)) data = section;
        }
        const auto resolved = modular_native::Resolve(text, data);
        if (resolved.hooked) Log("FITS using existing ProcessEvent hook\r\n");
        Log(resolved.processEvent ? "FITS verified modular native bindings\r\n" :
            "FITS modular options unavailable because native bindings could not be verified\r\n");
        return resolved;
    }();
    return bindings;
}

bool Available() {
    return Native().processEvent != nullptr;
}

const outfit_effects::ModularOutfit* Profile(const OutfitChoice& choice) {
    if (const auto* stock = Stock(choice)) return &stock->profile;
    if (!choice.custom || choice.custom > importedEffects.size()) return nullptr;
    const auto& profile = importedEffects[choice.custom - 1].modular;
    return profile ? &*profile : nullptr;
}

bool IsChoice(const OutfitChoice& choice) {
    return Profile(choice) != nullptr;
}

bool CanDiscover(const OutfitChoice& choice) {
    return choice.custom && choice.custom <= importedEffects.size() &&
        choice.custom <= importedOutfits.size() && importedOutfits[choice.custom - 1].wardrobe &&
        !importedEffects[choice.custom - 1].modularResolved;
}

void* FindProperty(void* type, const char* name, const char* propertyClass) {
    const auto key = CostumeSpec(name);
    const auto expected = CostumeSpec(propertyClass);
    for (; type; type = Field<void*>(type, 0x40)) {
        for (auto* property = Field<void*>(type, 0x50); property; property = Field<void*>(property, 0x20)) {
            if (Field<std::uint64_t>(property, 0x28) != key) continue;
            auto* fieldClass = Field<void*>(property, 8);
            return fieldClass && Field<std::uint64_t>(fieldClass, 0) == expected ? property : nullptr;
        }
    }
    return nullptr;
}

template<class String>
std::wstring DiscoveredId(const String& text) {
    // Hash the stable asset path or slot spelling, never the process-local FName.
    std::uint64_t hash = 14695981039346656037ull;
    for (auto ch : text) {
        if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        hash = (hash ^ static_cast<std::uint64_t>(ch)) * 1099511628211ull;
    }
    return std::to_wstring(hash);
}

void Discover(const OutfitChoice& choice, void* mesh) {
    if (!mesh || !CanDiscover(choice) || choice.custom > importedOutfits.size()) return;
    auto& effects = importedEffects[choice.custom - 1];
    effects.modularResolved = true;
    const auto& authored = importedOutfits[choice.custom - 1].wardrobe;
    const auto meshName = Field<std::uint64_t>(mesh, 0x18);
    if (std::none_of(authored->meshes.begin(), authored->meshes.end(), [&](const auto& target) {
        if (CostumeSpec(target.name.c_str()) != meshName) return false;
        if (target.package.empty()) return true;
        auto* package = Field<void*>(mesh, 0x20);
        return package && Field<std::uint64_t>(package, 0x18) == CostumeSpec(target.package.c_str());
    })) return;
    auto* meshType = Field<void*>(mesh, 0x10);
    auto* materials = FindProperty(meshType, "Materials", "ArrayProperty");
    if (!materials || Field<int>(materials, 0x3C) != sizeof(GameArray<std::byte>)) return;
    auto* inner = Field<void*>(materials, 0x78);
    auto* innerClass = inner ? Field<void*>(inner, 8) : nullptr;
    if (!innerClass || Field<std::uint64_t>(innerClass, 0) != CostumeSpec("StructProperty")) return;
    auto* materialType = Field<void*>(inner, 0x78);
    if (!materialType || Field<std::uint64_t>(materialType, 0x18) != CostumeSpec("SkeletalMaterial")) return;
    auto* slot = FindProperty(materialType, "MaterialSlotName", "NameProperty");
    if (!slot || Field<int>(slot, 0x3C) != sizeof(std::uint64_t)) return;
    const int stride = Field<int>(inner, 0x3C);
    const int slotOffset = Field<int>(slot, 0x4C);
    const int arrayOffset = Field<int>(materials, 0x4C);
    const int meshSize = Field<int>(meshType, 0x58);
    if (stride < 8 || stride > 512 || slotOffset < 0 || slotOffset > stride - 8 ||
        meshSize < 16 || arrayOffset < 0 || arrayOffset > meshSize - 16) return;
    const auto array = Field<GameArray<std::byte>>(mesh, arrayOffset);
    if (!array.data || array.count <= 0 || array.count > 128 || array.capacity < array.count) return;

    const auto& asset = importedOutfits[choice.custom - 1].AppearanceAsset();
    outfit_effects::ModularOutfit profile;
    profile.discovered = true;
    const auto slotName = [&](int index) {
        std::uint64_t name{};
        std::memcpy(&name, array.data + index * stride + slotOffset, sizeof(name));
        return name;
    };
    {
        std::vector<outfit_effects::ModularOption> options;
        const auto wide = [](const std::string& utf8) {
            const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(),
                                                static_cast<int>(utf8.size()), nullptr, 0);
            std::wstring result(size, L'\0');
            if (size) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(),
                                         static_cast<int>(utf8.size()), result.data(), size);
            return result;
        };
        for (const auto& setting : authored->settings) {
            if (setting.label.empty()) continue;
            outfit_effects::ModularOption option;
            option.id = DiscoveredId(setting.key);
            option.label = wide(setting.label);
            if (option.label.empty()) continue;
            if (setting.key == authored->colorKey) {
                const auto paletteSlot = CostumeSpec(authored->colorSlot.c_str());
                if (!paletteSlot || authored->colors.size() < 2) continue;
                int materialIndex = 0;
                while (materialIndex < array.count && slotName(materialIndex) != paletteSlot) ++materialIndex;
                if (materialIndex == array.count) continue;
                option.discoveredSlot = paletteSlot;
                for (const auto& materialPath : authored->colors) {
                    const auto dot = materialPath.rfind('.');
                    const auto mount = authored->controller.find('/', 1);
                    if (dot == materialPath.npos || mount == std::string::npos ||
                        materialPath.compare(0, mount + 1, authored->controller, 0, mount + 1) != 0) {
                        option.materials.clear();
                        break;
                    }
                    option.materials.push_back({DiscoveredId(materialPath),
                        L"Color " + std::to_wstring(option.materials.size() + 1), wide(materialPath)});
                }
                if (option.materials.empty()) continue;
                option.defaultValue = std::clamp(setting.number, 0, static_cast<int>(option.materials.size()) - 1);
            } else {
                const auto mapping = std::find_if(authored->slots.begin(), authored->slots.end(),
                    [&](const auto& candidate) { return candidate.first == setting.key; });
                if (mapping == authored->slots.end() || mapping->second < 0 || mapping->second >= array.count) continue;
                // SlotToggles addresses sections by index. Resolving a slot
                // name back to an index loses unnamed or repeated slots.
                option.visibilityIndex = mapping->second;
                option.defaultValue = setting.hidden;
            }
            options.push_back(std::move(option));
        }
        if (!options.empty()) {
            profile.options = std::move(options);
            profile.id = L"wardrobe-" + DiscoveredId(authored->controller);
            profile.competingController = authored->controller;
            Log("FITS imported authored wardrobe options from the installed outfit pack\r\n");
        }
    }
    if (!profile.options.empty()) {
        const auto trace = "FITS discovered " + std::to_string(profile.options.size()) +
            " material slots in " + asset + "\r\n";
        Log(trace.c_str());
        effects.modular = std::move(profile);
    }
}

void DiscoverForPicker(const OutfitChoice& choice) {
    if (CanDiscover(choice) && Available()) Discover(choice, LoadOutfitAppearance(choice).mesh);
}

std::uint8_t Player(const OutfitChoice& choice) {
    if (const auto* stock = Stock(choice)) return stock->player;
    return choice.custom && choice.custom <= importedOutfits.size()
        ? importedOutfits[choice.custom - 1].player : kNoPlayer;
}

std::wstring SettingsPath() {
    wchar_t executable[MAX_PATH]{};
    const auto length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
    if (!length || length >= MAX_PATH) return {};
    return (std::filesystem::path(executable).parent_path() / L"retroFITS.ini").wstring();
}

constexpr wchar_t settingsSection[] = L"ModularOutfits";
std::unordered_map<std::wstring, std::wstring> savedValues;

std::wstring SettingKey(const outfit_effects::ModularOutfit& profile, const outfit_effects::ModularOption& option) {
    return profile.id + L"." + option.id;
}

int Value(const outfit_effects::ModularOutfit& profile, const outfit_effects::ModularOption& option) {
    const auto key = SettingKey(profile, option);
    auto found = savedValues.find(key);
    if (found == savedValues.end()) {
        wchar_t id[65]{};
        const auto path = SettingsPath();
        if (!path.empty()) GetPrivateProfileStringW(settingsSection, key.c_str(), L"",
                                                   id, ARRAYSIZE(id), path.c_str());
        found = savedValues.emplace(key, id).first;
    }
    if (option.materials.empty()) return found->second.empty() ? option.defaultValue : found->second == L"hidden";
    const auto match = std::find_if(option.materials.begin(), option.materials.end(),
        [&](const auto& material) { return material.id == found->second; });
    return match != option.materials.end() ? static_cast<int>(match - option.materials.begin()) : option.defaultValue;
}

void* FindNativeFunction(void* object, const char* name, std::uint16_t size) {
    const auto key = CostumeSpec(name);
    for (auto* type = Field<void*>(object, 0x10); type; type = Field<void*>(type, 0x40)) {
        for (auto* child = Field<void*>(type, 0x48); child; child = Field<void*>(child, 0x28)) {
            if (Field<std::uint64_t>(child, 0x18) != key) continue;
            auto* childClass = Field<void*>(child, 0x10);
            constexpr unsigned native = 0x400;
            return childClass && Field<std::uint64_t>(childClass, 0x18) == CostumeSpec("Function") &&
                (Field<unsigned>(child, 0xB0) & native) &&
                Field<std::uint16_t>(child, 0xB6) == size ? child : nullptr;
        }
    }
    return nullptr;
}

void ProcessEvent(void* object, void* function, void* params) {
    using Dispatch = void(*)(void*, void*, void*);
    reinterpret_cast<Dispatch>(const_cast<void*>(Native().processEvent))(object, function, params);
}

void StopCompetingController(const outfit_effects::ModularOutfit& profile) {
    const auto& path = profile.competingController;
    if (path.empty()) return;
    auto* objects = const_cast<void*>(Native().objectChunks);
    auto** chunks = Field<std::byte**>(objects, 0);
    const int count = Field<int>(objects, 0x14);
    const int chunkCount = Field<int>(objects, 0x1C);
    if (!chunks || count <= 0 || chunkCount <= 0 || chunkCount > 128 ||
        count > chunkCount * 65536) return;
    const auto dot = path.find('.');
    const auto actorName = CostumeSpec(path.c_str() + dot + 1);
    const auto packageName = CostumeSpec(path.substr(0, dot).c_str());
    static std::vector<std::uint64_t> stopped;
    stopped.erase(std::remove_if(stopped.begin(), stopped.end(), [](auto& handle) {
        return !TrackedWeakObject(handle);
    }), stopped.end());
    for (int index = 0; index < count; ++index) {
        auto* chunk = chunks[index / 65536];
        if (!chunk) continue;
        auto* item = chunk + (index % 65536) * 0x18;
        auto* actor = Field<void*>(item, 0);
        if (!actor || (Field<unsigned>(item, 8) & 0x30000000) ||
            (Field<unsigned>(actor, 8) & 0x30)) continue;
        auto* type = Field<void*>(actor, 0x10);
        auto* package = type && Field<std::uint64_t>(type, 0x18) == actorName
            ? Field<void*>(type, 0x20) : nullptr;
        if (!package || Field<std::uint64_t>(package, 0x18) != packageName) continue;
        if (profile.discovered) {
            // A conventional ModActor can implement unrelated gameplay.
            // Only recognize the existing slot-toggle wardrobe convention.
            if (!FindProperty(type, "SlotToggles", "MapProperty") &&
                !FindProperty(type, "ColorMaterials", "ArrayProperty")) continue;
            const auto apply = CostumeSpec("ApplyWardrobe");
            auto* entry = Field<void*>(type, 0x48);
            while (entry && Field<std::uint64_t>(entry, 0x18) != apply) entry = Field<void*>(entry, 0x28);
            if (!entry) continue;
        }
        std::uint64_t handle{};
        SetTrackedWeakObject(handle, actor);
        if (!handle || std::find(stopped.begin(), stopped.end(), handle) != stopped.end()) continue;
        if (auto* setTick = FindNativeFunction(actor, "SetActorTickEnabled", 1)) {
            bool enabled = false;
            ProcessEvent(actor, setTick, &enabled);
            stopped.push_back(handle);
            Log("FITS stopped the configured competing wardrobe controller\r\n");
        }
    }
}

bool SetTiaraHidden(void* component, TrackedFitActor& tracked, const loveless::Outfit& outfit, bool hide) {
    if (tracked.tiaraHidden == hide) return true;
    auto* getLods = FindNativeFunction(component, "GetNumLODs", 4);
    auto* clear = FindNativeFunction(component, "ClearSkinWeightOverride", 4);
    auto* set = FindNativeFunction(component, "SetSkinWeightOverride", 24);
    if (!getLods || !clear || !set) return false;
    int lods{};
    ProcessEvent(component, getLods, &lods);
    if (lods != (legacyRuntime ? 5 : 6)) return false;
    if (!hide) {
        for (int lod = 0; lod < lods; ++lod) ProcessEvent(component, clear, &lod);
        tracked.tiaraHidden = false;
        return true;
    }

    // The engine accepts an array of FSkelMeshSkinWeightInfo, with fixed
    // arrays of int32 bone indices followed by uint8 weights. Check the
    // reflected element layout before borrowing a buffer for ProcessEvent.
    auto* array = FindProperty(set, "SkinWeights", "ArrayProperty");
    if (unreal::Offset(array, 16) != 8) return false;
    auto* inner = Field<void*>(array, 0x78);
    auto* innerClass = inner ? Field<void*>(inner, 8) : nullptr;
    if (!innerClass || Field<std::uint64_t>(innerClass, 0) != CostumeSpec("StructProperty")) return false;
    auto* type = Field<void*>(inner, 0x78);
    if (!type || Field<std::uint64_t>(type, 0x18) != CostumeSpec("SkelMeshSkinWeightInfo")) return false;
    auto* bones = FindProperty(type, "Bones", "IntProperty");
    auto* weights = FindProperty(type, "Weights", "ByteProperty");
    if (!bones || !weights) return false;
    const int slots = Field<int>(bones, 0x38);
    const int stride = Field<int>(inner, 0x3C);
    if ((slots != 8 && slots != 12) || Field<int>(weights, 0x38) != slots ||
        Field<int>(bones, 0x4C) != 0 || Field<int>(weights, 0x4C) != slots * 4 || stride != slots * 5)
        return false;

    try {
        // Decode only on first use. Keep compact weights and expand one LOD
        // at a time. The component owns its copy until ClearSkinWeightOverride.
        static std::array<std::optional<mesh_compatibility::SkinWeights>, kPlayerCount> cache;
        auto& entry = cache[outfit.player];
        if (!entry) {
            entry.emplace();
            *entry = custom_model_import::SongstressWeights(outfit.spec, outfit.accessorySection, outfit.tiaraHeight);
        }
        const auto& levels = *entry;
        if (levels.size() != static_cast<std::size_t>(lods)) return false;
        std::vector<std::uint8_t> buffer;
        buffer.reserve(std::max_element(levels.begin(), levels.end(),
            [](const auto& a, const auto& b) { return a.size() < b.size(); })->size() * stride);
        for (int lod = 0; lod < lods; ++lod) {
            const auto& level = levels[lod];
            buffer.assign(level.size() * stride, 0);
            for (std::size_t i = 0; i < level.size(); ++i) {
                auto* record = buffer.data() + i * stride;
                for (std::size_t j = 0; j < std::size(level[i].bones); ++j) {
                    const int bone = level[i].bones[j];
                    std::memcpy(record + j * sizeof(int), &bone, sizeof(bone));
                }
                std::memcpy(record + slots * 4, level[i].weights, sizeof(level[i].weights));
            }
            const int count = static_cast<int>(level.size());
            struct { int lod; GameArray<std::uint8_t> data; } params{lod, {buffer.data(), count, count}};
            ProcessEvent(component, set, &params);
        }
        tracked.tiaraHidden = true;
        return true;
    } catch (const std::exception& error) {
        Log((std::string("FITS could not prepare the Songstress tiara: ") + error.what() + "\r\n").c_str());
        return false;
    }
}

bool ShowSection(void* component, int index, bool shown);

int MaterialIndex(void* component, std::uint64_t slot) {
    auto* findMaterial = FindNativeFunction(component, "GetMaterialIndex", 12);
    if (!findMaterial) return -1;
    struct { std::uint64_t slot; int index; } lookup{slot, -1};
    ProcessEvent(component, findMaterial, &lookup);
    return lookup.index;
}

bool Apply(void* component, const OutfitChoice& choice, bool menu,
           const outfit_effects::ModularOption& option, int value) {
    if (const auto* stock = Stock(choice)) {
        auto& tracked = fitActors[stock->player][menu ? 1 : 0];
        auto* mesh = TrackedWeakObject(tracked.mesh);
        if (!mesh) return false;
        const auto name = Field<std::uint64_t>(mesh, 0x18);
        const bool noMask = stock->player == 0 && name == CostumeSpec("PC0000_17");
        if (!noMask && name != CostumeSpec(std::string(stock->spec, 9).c_str())) return false;
        if (!option.slot.empty()) {
            const auto* slot = noMask ? loveless::masklessCape : option.slot.c_str();
            const int index = MaterialIndex(component, CostumeSpec(slot));
            if (stock->accessorySection >= 0)
                return index == stock->accessorySection && SetTiaraHidden(component, tracked, *stock, value != 0);
            return ShowSection(component, index, !value);
        }

        if (stock->player != 0 || option.id != loveless::cloudMask.id) return false;
        const bool hide = value != 0;
        if (noMask == hide) return true;
        const int oldCape = MaterialIndex(component, CostumeSpec(loveless::CapeSlot(noMask)));
        auto* actor = TrackedWeakObject(tracked.actor);
        const auto next = LoadOutfitAppearance(choice, hide);
        if (oldCape < 0 || !actor || !CompatibleBodyMesh(mesh, next.mesh) || !SetLiveBodyMesh(actor, next.mesh))
            return false;
        SetTrackedWeakObject(tracked.mesh, next.mesh);
        SetOutfitMaterialPack(actor, next);
        // Both meshes have eleven slots, so the component can retain the
        // previous hidden slot. Restore it before applying the new mapping.
        ShowSection(component, oldCape, true);
        const int newCape = MaterialIndex(component, CostumeSpec(loveless::CapeSlot(hide)));
        return ShowSection(component, newCape, !Value(stock->profile, loveless::cloudCape));
    }
    if (option.visibilityIndex >= 0) return ShowSection(component, option.visibilityIndex, !value);
    const auto slot = option.discoveredSlot ? option.discoveredSlot : CostumeSpec(option.slot.c_str());
    const auto index = MaterialIndex(component, slot);
    if (index < 0) return false;

    if (!option.materials.empty()) {
        auto* setMaterial = FindNativeFunction(component, "SetMaterialByName", 16);
        if (!setMaterial) return false;
        auto* material = LoadMenuObject(option.materials[value].asset.c_str());
        if (!material) return false;
        const auto materialClass = CostumeSpec("MaterialInterface");
        auto* type = Field<void*>(material, 0x10);
        while (type && Field<std::uint64_t>(type, 0x18) != materialClass) type = Field<void*>(type, 0x40);
        if (!type) return false;
        if (auto* getMaterial = FindNativeFunction(component, "GetMaterial", 16)) {
            struct { int index; void* material; } current{index, nullptr};
            ProcessEvent(component, getMaterial, &current);
            if (current.material == material) return true;
        }
        struct { std::uint64_t slot; void* material; } params{slot, material};
        ProcessEvent(component, setMaterial, &params);
        return true;
    }

    return ShowSection(component, index, !value);
}

bool ShowSection(void* component, int index, bool shown) {
    if (index < 0) return false;
    auto* getLods = FindNativeFunction(component, "GetNumLODs", 4);
    auto* show = FindNativeFunction(component, "ShowMaterialSection", 16);
    if (!getLods || !show) return false;
    int lods = 0;
    ProcessEvent(component, getLods, &lods);
    if (lods <= 0 || lods > 16) return false;
    struct { int material; int section; bool shown; int lod; } params{index, -1, shown, 0};
    static_assert(sizeof(params) == 16);
    auto* isShown = FindNativeFunction(component, "IsMaterialSectionShown", 9);
    for (; params.lod < lods; ++params.lod) {
        if (isShown) {
            struct { int material; int lod; bool shown; } current{index, params.lod, false};
            ProcessEvent(component, isShown, &current);
            if (current.shown == params.shown) continue;
        }
        ProcessEvent(component, show, &params);
    }
    return true;
}

void* Component(void* actor, const OutfitChoice& choice, bool menu) {
    const auto player = Player(choice);
    if (!actor || player >= kPlayerCount) return nullptr;
    auto& tracked = fitActors[player][menu ? 1 : 0];
    if (tracked.custom != choice.custom || tracked.spec != choice.spec ||
        TrackedWeakObject(tracked.actor) != actor) return nullptr;
    auto* component = Field<void*>(actor, 0x288);
    const auto offset = legacyRuntime ? 0x518 : 0x508;
    auto* mesh = TrackedWeakObject(tracked.mesh);
    return mesh && component && Field<void*>(component, offset) == mesh ? component : nullptr;
}

void ApplyToActor(void* actor, const OutfitChoice& choice, bool menu, bool spawned) {
    const auto* profile = Profile(choice);
    if (!profile || !Available()) return;
    if (auto* component = Component(actor, choice, menu)) {
        const bool draft = menu && outfitList.modularFit.Same(choice) &&
            outfitList.modularChoiceRow >= 0;
        if (spawned && (!profile->discovered || (draft && outfitList.modularChoiceValue) ||
            std::any_of(profile->options.begin(), profile->options.end(), [&](const auto& option) {
                return Value(*profile, option) != 0;
            }))) StopCompetingController(*profile);
        for (std::size_t row = 0; row < profile->options.size(); ++row) {
            const auto& option = profile->options[row];
            const int value = draft && static_cast<int>(row) == outfitList.modularChoiceRow
                ? outfitList.modularChoiceValue : Value(*profile, option);
            if ((value || !option.materials.empty()) && !Apply(component, choice, menu, option, value) && spawned)
                Log("FITS could not apply a saved modular outfit setting\r\n");
        }
    }
}

void FinalizeFieldWardrobe(std::uint8_t player) {
    if (player >= kPlayerCount || !IsChoice(VisibleOutfit(player))) return;
    ApplyToActor(TrackedWeakObject(fitActors[player][0].actor), VisibleOutfit(player), false, false);
}

void EndPreview() {
    if (!wardrobe.preview) return;
    const auto player = wardrobe.preview->player;
    wardrobe.preview.reset();
    if (player < kPlayerCount) QueueMenuPreview(player, EquippedSpec(player));
}

void Preview(const OutfitChoice& choice) {
    const auto player = Player(choice);
    if (player >= kPlayerCount || !IsChoice(choice)) return;
    if (choice.Same(VisibleOutfit(player))) EndPreview();
    else if (wardrobe.PreviewLook(player, choice)) QueueMenuPreview(player, EquippedSpec(player));
}

int OptionCount(const OutfitChoice& choice = outfitList.modularFit) {
    const auto* config = Profile(choice);
    return config ? static_cast<int>(config->options.size()) : 0;
}

int Row(int index) {
    if (outfitList.openFamily < 0) return -1;
    const auto first = static_cast<int>(outfitList.options.choices.size());
    if (index < first || index >= first + OptionCount()) return -1;
    return index - first;
}

const std::vector<outfit_effects::ModularOption>& MenuOptions() {
    return Profile(outfitList.modularFit)->options;
}

int ChoiceCount(int row) {
    return std::max(2, static_cast<int>(MenuOptions()[row].materials.size()));
}

int MenuValue(int row) {
    const auto& profile = *Profile(outfitList.modularFit);
    return Value(profile, profile.options[row]);
}

const wchar_t* ValueLabel(int row, int value) {
    const auto& materials = MenuOptions()[row].materials;
    return materials.empty() ? (value ? L"Hidden" : L"Shown") : materials[value].label.c_str();
}

bool PreviewValue(const OutfitChoice& choice, int row, int value) {
    const auto player = Player(choice);
    const auto* profile = Profile(choice);
    if (player >= kPlayerCount || !profile) return false;
    auto* preview = Component(TrackedWeakObject(fitActors[player][1].actor), choice, true);
    if (preview) StopCompetingController(*profile);
    if (preview && !Apply(preview, choice, true, profile->options[row], value)) {
        Log("FITS preview could not apply the modular setting\r\n");
        return false;
    }
    return true;
}

void PreviewPaletteValue(int row, int value) {
    if (value == outfitList.modularChoiceValue) return;
    const auto& choice = outfitList.modularFit;
    const auto player = Player(choice);
    if (player >= kPlayerCount) return;
    const bool restoring = value == MenuValue(row);
    if (!PreviewValue(choice, row, value) && !restoring) return;
    outfitList.modularChoiceValue = value;
    // A live material swap can leave the previous tint visible even when
    // GetMaterial reports the saved material. Rebuild on hover-back or cancel.
    if (restoring) QueueMenuPreview(player, EquippedSpec(player));
}

void CancelChoice() {
    const int row = std::exchange(outfitList.modularChoiceRow, -1);
    if (row < 0 || row >= OptionCount()) return;
    PreviewPaletteValue(row, MenuValue(row));
}

bool SaveChoice(const OutfitChoice& choice, int row, int next) {
    const auto player = Player(choice);
    if (player >= kPlayerCount || row < 0 || row >= OptionCount(choice)) return false;
    const auto& profile = *Profile(choice);
    const auto& option = profile.options[row];
    if (next < 0 || next >= (option.materials.empty() ? 2 : static_cast<int>(option.materials.size()))) return false;
    // The palette cursor can move before the preview actor is ready. Always
    // synchronize the displayed material on commit, including Original (0).
    // Booth changes also arrive here without a prior palette preview.
    if (!PreviewValue(choice, row, next)) return false;
    if (!option.materials.empty() && outfitList.modularChoiceRow == row &&
        outfitList.modularFit.Same(choice)) {
        outfitList.modularChoiceValue = next;
        // An existing preview can retain a palette override even when the slot
        // reports the stock material. Recreate it through the outfit-row path.
        // The queued job runs after the palette closes and reads the saved value.
        QueueMenuPreview(player, EquippedSpec(player));
    }
    if (next == Value(profile, option)) return true;
    const auto key = SettingKey(profile, option);
    const auto id = option.materials.empty() ? (next ? L"hidden" : L"shown") : option.materials[next].id;
    savedValues[key] = id;
    const auto& active = VisibleOutfit(player);
    const auto* activeProfile = Profile(active);
    if (activeProfile && activeProfile->id == profile.id) {
        const auto match = std::find_if(activeProfile->options.begin(), activeProfile->options.end(),
            [&](const auto& candidate) { return candidate.id == option.id; });
        if (match != activeProfile->options.end()) {
            if (auto* field = Component(TrackedWeakObject(fitActors[player][0].actor), active, false)) {
                StopCompetingController(*activeProfile);
                if (!Apply(field, active, false, *match, Value(*activeProfile, *match)))
                    Log("FITS field model could not apply the modular setting\r\n");
            }
        }
    }
    const auto path = SettingsPath();
    if (path.empty() || !WritePrivateProfileStringW(settingsSection, key.c_str(), id.c_str(), path.c_str())) {
        Log("FITS could not save modular outfit settings\r\n");
    }
    return true;
}

bool ConfirmChoice(int row, int next) {
    return SaveChoice(outfitList.modularFit, row, next);
}
}

void SetWidgetScale(void* widget, Size scale) {
    *reinterpret_cast<Size*>(static_cast<std::byte*>(widget) + 0x98) = scale;
    ResolveNamedCall<void(*)(void*), kNamedInvalidateWidget>()(widget);
}

bool IsOutfitList(void* window) {
    return outfitList.window && ResolveResolveWeakObject()(&outfitList.window) == window;
}

void SetPickerVisibility(std::vector<VisibilityChange>& changes, void* widget, std::uint8_t value) {
    if (!widget) {
        return;
    }
    std::uint64_t handle{};
    ResolveSetWeakObject()(&handle, widget);
    if (std::none_of(changes.begin(), changes.end(),
                     [&](const VisibilityChange& change) { return change.widget == handle; })) {
        const auto previous = ResolveNamedCall<std::uint8_t(*)(void*), kNamedGetWidgetVisibility>()(widget);
        changes.push_back({handle, previous});
    }
    SetVisibility(widget, value);
}

void SetOutfitVisibility(void* widget, std::uint8_t value) {
    SetPickerVisibility(outfitList.visibility, widget, value);
}

constexpr char kSettingsIconLayer[] = "Icon_PageCategory";
constexpr int kSettingsIcon = 20; // U_Icon_Options
constexpr char kWeaponIconLayer[] = "Icon_WeaponIcon";

void SetPickerItemIcon(std::vector<VisibilityChange>& changes, void* icon, const char* layer, int index) {
    auto* active = icon ? FindWidget(icon, layer) : nullptr;
    if (!active) {
        SetPickerVisibility(changes, icon, kCollapsed);
        return;
    }

    // The equipment picker reuses each row's icon across gear categories.
    constexpr const char* layers[] = {
        kSettingsIconLayer, kWeaponIconLayer, "Icon_ArmorIcon", "Icon_AccessoryIcon", "Icon_ItemList",
    };
    for (const auto* name : layers) {
        auto* child = FindWidget(icon, name);
        SetPickerVisibility(changes, child, child == active ? kHitTestInvisible : kCollapsed);
    }
    SetPickerVisibility(changes, icon, kHitTestInvisible);
    ResolveNamedCall<void(*)(void*, int), kNamedSelectIcon>()(active, index);
}

void SetPickerOpacity(std::vector<OutfitList::OpacityChange>& changes, void* widget, float value) {
    if (!widget) {
        return;
    }
    std::uint64_t handle{};
    ResolveSetWeakObject()(&handle, widget);
    if (std::none_of(changes.begin(), changes.end(),
                     [&](const OutfitList::OpacityChange& change) { return change.widget == handle; })) {
        changes.push_back({handle, Field<float>(widget, 0xC4)});
    }
    ResolveNamedCall<void(*)(void*, float), kNamedSetRenderOpacity>()(widget, value);
}

void SetOutfitOpacity(void* widget, float value) {
    SetPickerOpacity(outfitList.opacity, widget, value);
}

void FocusListRow(void* list, int index) {
    ResolveNamedCall<void(*)(void*, int, int, std::uint8_t, bool, bool, void*), kNamedSelectListItem>()(
        list, 0, index, 5, false, true, nullptr);
}

namespace weapon_appearance {

constexpr wchar_t rowLabel[] = L"Weapon Appearance";
constexpr wchar_t pickerTitle[] = L"Wpn. Appearance"; // Leave room for Auto-Upgrade Settings.
constexpr wchar_t stockLabel[] = L"Match Equipped Weapon";
constexpr std::size_t stock = static_cast<std::size_t>(-1);
constexpr std::uint8_t weaponPickerReady = 0x17;
constexpr std::uint8_t appearancePickerReady = 0x23;

struct WeaponEmissive {
    weapon_looks::GlowSwap glow;
    std::uint64_t meshComponent{};
    std::vector<std::uint64_t> materials;
};

struct AppliedMesh {
    std::uint64_t component{};
    std::uint64_t original{};
    std::uint64_t replacement{};
    WeaponEmissive emissive;
};

struct StaticPreview {
    std::uint64_t actor{};
    std::uint64_t component{};
    std::uint64_t stockComponent{};
    std::size_t selection = stock;
    bool stockVisible{};
};

struct alignas(16) PreviewTransform {
    float rotation[4]{0, 0, 0, 1};
    float translation[4]{};
    float scale[4]{1, 1, 1, 0};
};

struct SwordFraming {
    PreviewTransform original;
    StaticPreview attached;
    std::uint64_t mesh{};
};

struct Picker {
    std::uint64_t window{};
    PickerHighlight highlight;
    std::uint8_t player = kNoPlayer;
    bool nested{};
    bool refreshing{};
    std::vector<std::size_t> choices;
    std::vector<outfit_effects::WeaponFamily> families;
    std::size_t openFamily = stock;
    const std::vector<std::size_t>& Rows() const {
        return openFamily == stock ? choices : families[openFamily].variants;
    }
    std::size_t draft = stock;
    AppliedMesh preview;
    StaticPreview staticPreview;
    std::vector<VisibilityChange> visibility;
    std::uint64_t swordPanel{};
    float swordPanelOpacity{};
    bool swordPanelReady{};
    bool requestedGuestPreview{};
    weapon_looks::PreviewRequest nativePreview;
    std::uint64_t originalPreviewItem{};
    SwordFraming framing;
    struct Row {
        std::uint64_t widget{};
        std::vector<VisibilityChange> visibility;
    };
    std::vector<Row> rows;
};

Picker picker;
std::array<AppliedMesh, kWeaponPlayerCount> menuMeshes, fieldMeshes;

bool IsType(void* object, const char* name) {
    if (!object) return false;
    const auto expected = CostumeSpec(name);
    for (auto* type = Field<void*>(object, 0x10); type; type = Field<void*>(type, 0x40)) {
        if (Field<std::uint64_t>(type, 0x18) == expected) return true;
    }
    return false;
}

void** ObjectPropertySlot(void* object, const char* name) {
    if (!object) return nullptr;
    auto* property = modular_outfit::FindProperty(Field<void*>(object, 0x10), name, "ObjectProperty");
    return property && Field<int>(property, 0x3C) == sizeof(void*)
        ? reinterpret_cast<void**>(static_cast<std::byte*>(object) + Field<int>(property, 0x4C)) : nullptr;
}

void* ObjectProperty(void* object, const char* name) {
    const auto slot = ObjectPropertySlot(object, name);
    return slot ? *slot : nullptr;
}

void* WeaponActor(std::uint8_t player, void* world, bool menu) {
    if (!world) return nullptr;
    static const auto aliases = [] {
        std::array<std::array<std::uint64_t, 2>, kWeaponPlayerCount> result{};
        for (std::size_t i = 0; i < result.size(); ++i) {
            const auto name = std::string(player_roster::characters[i].menu) + "_Weapon";
            result[i] = {CostumeSpec(name.c_str()), CostumeSpec((name + "_MainMenu").c_str())};
        }
        return result;
    }();
    auto* actor = FindPreviewActor(aliases[player][menu], world);
    return IsType(actor, "EndWeaponSkeletalMeshActor") ? actor : nullptr;
}

void* MeshComponent(void* actor) {
    auto* component = ObjectProperty(actor, "SkeletalMeshComponent");
    if (!component) component = ObjectProperty(actor, "RootComponent");
    return IsType(component, "SkeletalMeshComponent") ? component : nullptr;
}

void* WeaponComponent(std::uint8_t player, void* world, bool menu) {
    return MeshComponent(WeaponActor(player, world, menu));
}

void* MenuWorld() {
    return ResolveGetMenuWorld()(1);
}

// Stock and mod appearances use the same list of owned native item keys.
void AddStockAppearances() {
    static bool initialized{};
    if (initialized) return;
    for (const auto& w : stock_weapons::weapons) {
        outfit_effects::WeaponSkin skin{w.player, w.id, w.name, w.mesh, {}};
        weaponSkins.push_back({std::move(skin), fits_shop::OutfitKey(std::string("stock-weapon:") + w.id), &w});
    }
    initialized = true;
}

bool HasItem(const char* item) {
    return ResolveNamedCall<int(*)(std::uint64_t, std::uint8_t), kNamedCountInventoryItem>()(CostumeSpec(item), 4) > 0;
}

bool Unlocked(const RegisteredWeaponSkin& skin) {
    const auto& p = skin.profile;
    return (p.requiredItem.empty() || HasItem(p.requiredItem.c_str())) &&
           (p.requiredStoryFlag.empty() || IsStoryFlagSet(p.requiredStoryFlag.c_str()));
}

std::size_t FindSelection(std::uint8_t player, const std::string& key, bool appearance = false) {
    if (!key.empty()) {
        for (std::size_t i = 0; i < weaponSkins.size(); ++i) {
            const auto& skin = weaponSkins[i];
            if (skin.saveKey != key) continue;
            if (skin.player == player) return i;
            if (appearance) {
                const auto look = weapon_looks::ForPlayer(weaponSkins, i, player);
                if (look < weaponSkins.size()) return look;
            }
        }
    }
    return stock;
}

std::size_t EquippedItem(std::uint8_t player) {
    if (player >= equippedWeaponItems.size()) return stock;
    return FindSelection(player, equippedWeaponItems[player]);
}

std::size_t EquippedSkin(std::uint8_t player) {
    return FindSelection(player, equippedWeaponSkins[player], true);
}

std::size_t Appearance(std::uint8_t player) {
    static std::array<weapon_looks::SelectionCache, kWeaponPlayerCount> cache;
    static const std::string noItem;
    if (player >= cache.size()) return stock;
    const auto& item = player < equippedWeaponItems.size() ? equippedWeaponItems[player] : noItem;
    return cache[player].Get(equippedWeaponSkins[player], item, weaponSkins.size(), [player] {
        const auto choice = EquippedSkin(player);
        return choice != stock ? choice : EquippedItem(player);
    });
}

using GetWeaponName = std::uint64_t*(*)(std::uint64_t*, std::uint8_t);

GetWeaponName WeaponNameReader() {
    // Resolve the native equipped-row getter from the same validated handler
    // used below. It supplies the current FName to the transfer comparison.
    static const auto read = []() -> GetWeaponName {
        const auto* code = reinterpret_cast<const unsigned char*>(
            ResolveNamedCall<void(*)(void*, int), kNamedPressPicker>());
        constexpr unsigned char prefix[]{0x40,0x8a,0xd7,0x48,0x8d,0x8d,0xa8,0x01,0,0,0xe8};
        constexpr unsigned char after[]{0x40,0x8a,0xd7,0x48,0x8d,0x8d,0xd0,0,0,0,0x4c,0x8b,0x00};
        for (int i = 0x100; i < 0x200; ++i) {
            auto* end = code + i + sizeof(prefix) + 4;
            if (std::memcmp(code + i, prefix, sizeof(prefix)) || std::memcmp(end, after, sizeof(after))) continue;
            std::int32_t delta{};
            std::memcpy(&delta, end - 4, 4);
            return reinterpret_cast<GetWeaponName>(const_cast<unsigned char*>(end + delta));
        }
        Log("Weapon name reader unavailable. Using the equipment list for slot matching.\r\n");
        return nullptr;
    }();
    return read;
}

std::uint64_t CurrentSlot(std::uint8_t player) {
    std::uint64_t name{};
    if (const auto read = WeaponNameReader()) read(&name, player);
    return name;
}

struct ResidentTable {
    std::uint64_t owner{};
    weapon_data::Table data;

    bool Valid() {
        auto* object = owner ? TrackedWeakObject(owner) : nullptr;
        return object && Field<std::byte*>(object, 0x38) == data.memory;
    }

    bool Load(const char* type, const char* name, std::size_t stride) {
        if (Valid()) return true;
        std::int32_t cursor{};
        auto* object = reinterpret_cast<void*>(rebirth_addr::live_find_instance(type, name, cursor));
        if (!object) return false;
        auto* image = Field<std::byte*>(object, 0x38);
        MEMORY_BASIC_INFORMATION region{};
        if (!image || !VirtualQuery(image, &region, sizeof(region)) ||
            region.State != MEM_COMMIT || region.Protect != PAGE_READWRITE) return false;
        const auto length = reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize -
            reinterpret_cast<std::uintptr_t>(image);
        SetTrackedWeakObject(owner, object);
        data = {image, length, stride};
        return true;
    }
};

// The data manager builds its reverse ID index once by iterating Item.
// Add the new definitions at that boundary, before it sees any inventory.
std::unique_ptr<weapon_data::Registry> nativeRegistry;
std::vector<weapon_data::Registration> nativeRows;
std::array<std::uint64_t, kWeaponPlayerCount> lastSlot{};
std::uintptr_t poolAddress{};

unsigned HashWeaponName(std::uint64_t name) {
    const auto index = static_cast<std::uint32_t>(name);
    weapon_data::Check(poolAddress && (index >> 16) < 8192, "invalid name index");
    const auto block = weapon_data::Read<std::uintptr_t>(
        reinterpret_cast<const std::byte*>(poolAddress + 16 + 8 * (index >> 16)));
    weapon_data::Check(block != 0, "missing name block");
    const auto* entry = reinterpret_cast<const std::byte*>(block + (index & 65535) * 4);
    return weapon_data::Read<unsigned>(entry) + static_cast<unsigned>(name >> 32);
}

void PrepareNativeWeapons() {
    if (nativeRegistry) return;
    {
        for (const auto& loose : looseStockAppearances) {
            const auto& plugin = loose.plugin;
            auto player = generatedPortraitMods / L".retroprofiles" / (plugin + L".json");
            if (generatedPortraitMods.empty()) {
                wchar_t exe[MAX_PATH]{};
                if (!GetModuleFileNameW(nullptr, exe, MAX_PATH)) return;
                player = std::filesystem::path(exe).parent_path().parent_path().parent_path() /
                    L"Mods" / L".retroprofiles" / (plugin + L".json");
            }
            RegisterWeaponSkins(outfit_effects::ResolveWeaponSkins(loose.weapons,
                outfit_effects::LoadWeaponSkins(loose.profile, Log), player, Log),
                std::filesystem::path(plugin).u8string());
        }
        const std::lock_guard lock(nativeOutfitMountMutex);
        for (const auto& pair : nativeOutfitMounts) {
            const auto& mount = pair.second;
            if (mount.mounted && !mount.vanillaCatalog) RegisterWeaponSkins(mount.weaponSkins, mount.plugin);
        }
    }
    std::vector<std::size_t> candidates;
    for (std::size_t i=0; i<weaponSkins.size(); ++i)
        if (!weaponSkins[i].vanilla && weaponSkins[i].player < equippedWeaponItems.size()) candidates.push_back(i);
    std::vector<weapon_data::Registration> entries;
    const auto groups = outfit_effects::GroupWeaponVariants(weaponSkins, candidates);
    for (const auto& group : groups) {
        if (!group.equipment) continue;
        const auto& owner = weaponSkins[*group.equipment];
        entries.push_back({&owner, owner.saveKey});
        for (auto i : group.variants) weaponSkins[i].equipment = group.equipment;
    }
    Log(("Non-guest weapon appearances: " + std::to_string(candidates.size()) + " in " +
         std::to_string(groups.size()) + " groups\r\n").c_str());
    Log(("Weapon definitions at item indexing: " + std::to_string(entries.size()) + "\r\n").c_str());
    if (entries.empty()) return;
    ResidentTable it, eq, up;
    weapon_data::Check(it.Load("EndDataObjectItem","Item",0x178) &&
                       eq.Load("EndDataObjectEquipment","Equipment",0x210) &&
                       up.Load("EndDataObjectWeaponUpgrade","WeaponUpgrade",0xd8),
                       "resident tables are unavailable");
    poolAddress = rebirth_addr::resolve("ue.FNamePool").address;
    auto registry = std::make_unique<weapon_data::Registry>();
    registry->Prepare(it.data, eq.data, up.data, CostumeSpec, HashWeaponName, entries);
    for (auto& entry : entries) entry.skin = nullptr;
    nativeRows = std::move(entries);
    lastSlot.fill(0);
    nativeRegistry = std::move(registry);
    nativeRegistry->Publish();
}

void (*startDataWorkers)(){};
void (*indexItems)(){};
using LookupItem = std::uint64_t*(*)(std::uint64_t*, int);
LookupItem lookupItem{};

// One of the startup jobs builds the skill index. It must see the new
// definitions before the item-to-character index runs on the main thread.
void StartWorkersWithWeapons() {
    try {
        PrepareNativeWeapons();
    } catch (const std::exception& e) {
        Log(("Weapon registration skipped: " + std::string(e.what()) + "\r\n").c_str());
    }
    startDataWorkers();
}

void IndexItemsWithWeapons() {
    indexItems();
    if (nativeRegistry) {
        unsigned matched = 0;
        for (const auto& entry : nativeRows) {
            std::uint64_t result{};
            lookupItem(&result, entry.unique);
            if (result == entry.name) ++matched;
        }
        Log(("Native weapon ID round trips: " + std::to_string(matched) + "/" +
             std::to_string(nativeRows.size()) + "\r\n").c_str());
    }
}

std::array<bool, kWeaponPlayerCount> validateLoadedWeapon{};
fits_shop::WeaponLoadouts savedSkills;

const weapon_data::Registration* Definition(const RegisteredWeaponSkin& skin) {
    if (skin.equippable) {
        for (const auto& entry : nativeRows)
            if (entry.identity == skin.saveKey) return &entry;
    }
    return nullptr;
}

std::size_t NativeSelection(std::uint8_t player, std::uint64_t row) {
    if (row) for (const auto& entry : nativeRows) {
        if (entry.name == row) return FindSelection(player, entry.identity);
    }
    return stock;
}

// A cosmetic pack has no native item. For an opted-in family, every finish
// requires the same owned item, plus any additional gate on that finish.
template<class Owns>
bool AvailableLook(const RegisteredWeaponSkin& skin, Owns owns) {
    if (skin.vanilla) return owns(skin.vanilla->id);
    if (skin.equipment) {
        const auto& owner = weaponSkins[*skin.equipment];
        const auto* item = Definition(owner);
        if (!item || !owns(item->row.c_str())) return false;
        if (&skin == &owner) return true;
    } else if (skin.equippable) return false;
    return skin.unlockKey.empty() || fits_shop::IsOwned(skin.unlockKey) || Unlocked(skin);
}

void SyncItems(std::uint8_t player) {
    if (validateLoadedWeapon[player]) {
        validateLoadedWeapon[player] = false;
        lastSlot[player] = 0;
        const auto look = EquippedSkin(player);
        if (look != stock) {
            const auto& skin = weaponSkins[look];
            if (!AvailableLook(skin, HasItem)) equippedWeaponSkins[player].clear();
        }
    }
    if (player >= equippedWeaponItems.size() || nativeRows.empty() || !WeaponNameReader()) return;
    const auto current = CurrentSlot(player);
    // Keep observing native equipment. Only map a changed item back to
    // its mod identity, including the first observation after each load.
    if (!current || current == lastSlot[player]) return;
    const auto index = NativeSelection(player, current);
    lastSlot[player] = current;
    if (index == stock) equippedWeaponItems[player].clear();
    else if (equippedWeaponItems[player] != weaponSkins[index].saveKey) {
        equippedWeaponItems[player] = weaponSkins[index].saveKey;
        Log(("Equipped native mod weapon " + weaponSkins[index].id + "\r\n").c_str());
    }
}

void PopulateInventory(std::byte* buffer, int size) {
    // A previous build may have equipped an item which now exists only as
    // a finish. Keep its model unless a separate appearance was selected.
    for (std::uint8_t player=0; player<equippedWeaponItems.size(); ++player) {
        const auto i = EquippedItem(player);
        if (i == stock || weaponSkins[i].vanilla) {
            equippedWeaponItems[player].clear();
            continue;
        }
        const auto owner = weaponSkins[i].equipment;
        if (owner && *owner == i) continue;
        if (equippedWeaponSkins[player].empty()) equippedWeaponSkins[player] = weaponSkins[i].saveKey;
        equippedWeaponItems[player] = owner ? weaponSkins[*owner].saveKey : std::string{};
    }
    if (nativeRows.empty()) return;
    weapon_data::Inventory inventory;
    if (!inventory.Bind(buffer, size)) {
        Log("Skipped weapon grants on an unsupported save layout\r\n");
        return;
    }
    unsigned count = 0;
    for (const auto& skin : weaponSkins) {
        const auto* entry = Definition(skin);
        // The active world can still belong to the previous save here.
        if (entry && (skin.unlockKey.empty() || fits_shop::IsOwned(skin.unlockKey)) &&
            inventory.Grant(*entry, skin.player, equippedWeaponItems, savedSkills)) ++count;
    }
    Log(("Registered mod weapons in the load buffer: " + std::to_string(count) + "\r\n").c_str());
}

// New games and party members joining after a load need the same inventory
// records as a loaded save. Only use the normal party's two verified arrays.
std::byte* partyItems{};
std::byte* partyUpgrades{};

bool PartyRowsWritable(std::byte* rows, std::size_t bytes) {
    MEMORY_BASIC_INFORMATION region{};
    if (!VirtualQuery(rows, &region, sizeof(region)) || region.State != MEM_COMMIT ||
        (region.Protect != PAGE_READWRITE && region.Protect != PAGE_WRITECOPY)) return false;
    return reinterpret_cast<std::uintptr_t>(rows) + bytes <=
           reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize;
}

void RefreshGrants(void* field) {
    if (!field || !partyItems || nativeRows.empty()) return;
    static ULONGLONG next{};
    const auto now = GetTickCount64();
    if (now < next) return;
    next = now + 1000;
    if (!fits_shop::CanPurchase() || !PartyRowsWritable(partyItems, 128*32) ||
        !PartyRowsWritable(partyUpgrades, 128*96)) return;
    weapon_data::Inventory inventory;
    if (!inventory.BindRows(partyItems, partyUpgrades)) return;
    static bool checked{};
    if (!checked) {
        Log("Verified live weapon inventory and upgrade slots.\r\n");
        checked = true;
    }
    unsigned count = 0;
    for (const auto& skin : weaponSkins) {
        const auto* entry = Definition(skin);
        if (!entry || inventory.Contains(entry->unique) ||
            !inventory.Contains(stock_weapons::weapons[skin.player * 7].uniqueId)) continue;
        if (!skin.unlockKey.empty() && !fits_shop::IsOwned(skin.unlockKey) && !Unlocked(skin)) continue;
        if (inventory.Grant(*entry, skin.player, equippedWeaponItems, savedSkills)) ++count;
    }
    if (count) Log(("Granted mod weapons in the field: " + std::to_string(count) + "\r\n").c_str());
}

void ExtractInventory(std::byte* buffer, int size, fits_shop::WeaponEquipment& equipped,
                      fits_shop::WeaponLoadouts& loadouts) {
    if (nativeRows.empty()) return;
    for (std::size_t offset : {std::size_t{0}, std::size_t{0x771130}}) {
        if (offset >= static_cast<std::size_t>(size)) break;
        weapon_data::Inventory inventory;
        if (!inventory.Bind(buffer+offset, size-offset)) continue;
        fits_shop::WeaponEquipment keys{};
        fits_shop::WeaponLoadouts skills;
        for (const auto& skin : weaponSkins) {
            const auto* entry = Definition(skin);
            if (entry && inventory.Extract(*entry, skin.player, keys, skills) && !offset && !skin.unlockKey.empty())
                fits_shop::RememberUnlock(skin.unlockKey);
        }
        if (!offset) {
            equipped = std::move(keys);
            loadouts = std::move(skills);
        }
    }
}

void* BaseMesh(void* component, AppliedMesh& applied) {
    auto* mesh = ObjectProperty(component, "SkeletalMesh");
    if (mesh && TrackedWeakObject(applied.component) == component &&
        TrackedWeakObject(applied.replacement) == mesh) return TrackedWeakObject(applied.original);
    return mesh;
}

// Stock models for one party member share a skeleton. A recipe's legacy
// baseMeshes list records its original target, not an ownership requirement.
bool CompatibleBase(const RegisteredWeaponSkin& skin, void* mesh) {
    if (!mesh) return false;
    const auto name = Field<std::uint64_t>(mesh, 0x18);
    if (skin.baseMeshes.empty()) return true;
    for (const auto& item : stock_weapons::weapons) {
        if (item.player != skin.player) continue;
        const auto* leaf = std::strrchr(item.mesh, '.');
        if (leaf && CostumeSpec(leaf + 1) == name) return true;
    }
    return std::any_of(skin.baseMeshes.begin(), skin.baseMeshes.end(),
        [&](const auto& entry) { return CostumeSpec(entry.c_str()) == name; });
}

void* SkinMesh(RegisteredWeaponSkin& skin) {
    if (auto* mesh = TrackedWeakObject(skin.loadedMesh)) return mesh;
    if (skin.loadFailed) return nullptr;
    const auto target = legacyRuntime ? mesh_compatibility::Target::Rebirth104
                                                          : mesh_compatibility::Target::Rebirth105;
    auto* mesh = custom_model_import::LoadMesh(skin.mesh, target);
    if (!mesh) {
        skin.loadFailed = true;
        Log(("Could not load weapon skin " + skin.mesh + "\r\n").c_str());
        return nullptr;
    }
    SetTrackedWeakObject(skin.loadedMesh, mesh);
    return mesh;
}

bool SetWeaponMesh(void* component, void* mesh) {
    const auto slot = SkeletalMeshSetterSlot();
    if (!component || !mesh || !slot) return false;
    using Setter = void(*)(void*, void*, bool);
    Field<Setter>(Field<void*>(component, 0), slot)(component, mesh, true);
    return ObjectProperty(component, "SkeletalMesh") == mesh;
}

void* MeshEmissiveSettings(void* mesh);
void ReleaseWeaponEmissive(WeaponEmissive& state, bool restoreMaterials);
void ApplyWeaponEmissive(WeaponEmissive& state, void* actor, void* mesh);
void RestoreWeaponEmissive(WeaponEmissive& state, void* settings);

bool ReplaceMesh(void* actor, void* component, AppliedMesh& applied, void* original, void* desired) {
    auto* current = ObjectProperty(component, "SkeletalMesh");
    if (current == desired && desired != original) return true;
    // Native equipment changes can reuse a component with a new mesh. Never
    // replay the old weapon's materials or glow onto that new mesh.
    const auto equippedGlow = [&] {
        auto& glow = applied.emissive.glow;
        if (!glow.active || TrackedWeakObject(applied.original) != original) return MeshEmissiveSettings(original);
        return glow.equipped ? TrackedWeakObject(glow.equipped) : nullptr;
    };
    ReleaseWeaponEmissive(applied.emissive, current && TrackedWeakObject(applied.replacement) == current);
    if (current != desired && !SetWeaponMesh(component, desired)) {
        RestoreWeaponEmissive(applied.emissive, current == original ? equippedGlow() : MeshEmissiveSettings(current));
        return false;
    }
    if (desired == original) {
        RestoreWeaponEmissive(applied.emissive, equippedGlow());
        applied = {};
    } else {
        SetTrackedWeakObject(applied.component, component);
        SetTrackedWeakObject(applied.original, original);
        SetTrackedWeakObject(applied.replacement, desired);
        if (actor) ApplyWeaponEmissive(applied.emissive, actor, desired);
    }
    return true;
}

bool Apply(void* actor, void* component, AppliedMesh& applied, std::size_t selection) {
    auto* original = BaseMesh(component, applied);
    if (!original) return false;
    auto* desired = original;
    bool accepted = selection == stock;
    if (selection != stock) {
        auto& skin = weaponSkins[selection];
        if (selection == EquippedItem(skin.player) || CompatibleBase(skin, original)) {
            auto* mesh = SkinMesh(skin);
            // The component rebuilds its pose for the new mesh. Dresscode weapons
            // may ship their own skeleton, even when the mesh uses a stock rig.
            if (ObjectProperty(mesh, "Skeleton")) {
                desired = mesh;
                accepted = true;
            }
        }
    }
    return ReplaceMesh(actor, component, applied, original, desired) && accepted;
}

bool UpdateMesh(void* actor, AppliedMesh& applied, std::size_t selection) {
    auto* component = MeshComponent(actor);
    auto* previous = applied.component ? TrackedWeakObject(applied.component) : nullptr;
    if (applied.component && (!previous || previous != component)) {
        if (previous) Apply(nullptr, previous, applied, stock);
        ReleaseWeaponEmissive(applied.emissive, false);
        RestoreWeaponEmissive(applied.emissive, MeshEmissiveSettings(ObjectProperty(component, "SkeletalMesh")));
        applied = {};
    }
    return Apply(actor, component, applied, selection);
}

bool UpdateMenu(std::uint8_t player, std::size_t selection) {
    return UpdateMesh(WeaponActor(player, MenuWorld(), true), menuMeshes[player], selection);
}

void* NativeWeaponPreview(void* window, void* world) {
    if (!world || !IsType(window, "EndEquipWindow")) return nullptr;
    // The equipment window keeps the current preview item key and a sparse
    // map of item keys to its own actors. Steam 1.004 and 1.005 use this
    // layout when switching the model in the native weapon list.
    const auto key = Field<std::uint64_t>(window, 0x420);
    auto* entries = Field<std::byte*>(window, 0x450);
    const auto count = Field<int>(window, 0x458);
    if (!key || !entries || count <= 0 || count > 512) return nullptr;
    for (int i = 0; i < count; ++i) {
        auto* entry = entries + i * 0x58;
        if (Field<std::uint64_t>(entry, 0) != key) continue;
        auto handle = Field<std::uint64_t>(entry, 0x38);
        auto* actor = handle ? TrackedWeakObject(handle) : nullptr;
        if (IsType(actor, "EndWeaponSkeletalMeshActor") ||
            IsType(ObjectProperty(actor, "RootComponent"), "StaticMeshComponent")) {
            auto* level = Field<void*>(actor, 0x20);
            if (level && Field<void*>(level, 0x20) == world) return actor;
        }
    }
    return nullptr;
}

void* MeshEmissiveSettings(void* mesh) {
    if (!mesh) return nullptr;
    auto* property = modular_outfit::FindProperty(Field<void*>(mesh, 0x10), "AssetUserData", "ArrayProperty");
    if (!property) return nullptr;
    const auto entries = Field<GameArray<void*>>(mesh, Field<int>(property, 0x4C));
    if (!entries.data || entries.count < 0 || entries.count > 64) return nullptr;
    for (int i = 0; i < entries.count; ++i) {
        if (IsType(entries.data[i], "EndEmissiveColorUserData")) {
            return ObjectProperty(entries.data[i], "EmissiveColorSettings");
        }
    }
    return nullptr;
}

void* AddPreviewComponent(void* actor, void* type, const PreviewTransform& transform, bool deferred) {
    auto* add = modular_outfit::FindNativeFunction(actor, "AddComponentByClass", 80);
    if (!type || !add || !modular_outfit::FindNativeFunction(actor, "K2_DestroyComponent", 8)) return nullptr;
    struct AddComponent {
        void* type;
        bool manualAttachment{};
        std::byte padding0[7]{};
        PreviewTransform transform;
        bool deferred;
        std::byte padding1[7]{};
        void* result{};
    } params{type, false, {}, transform, deferred};
    static_assert(sizeof(AddComponent) == 80 && offsetof(AddComponent, result) == 72);
    modular_outfit::ProcessEvent(actor, add, &params);
    return params.result;
}

void DestroyPreviewComponent(void* actor, void* component) {
    if (component) {
        if (auto* destroy = modular_outfit::FindNativeFunction(actor, "K2_DestroyComponent", 8)) {
            modular_outfit::ProcessEvent(actor, destroy, &component);
        }
    }
}

auto PreviewObjectArray(void* object, const char* name) -> GameArray<void*>* {
    if (!object) return nullptr;
    auto* property = modular_outfit::FindProperty(Field<void*>(object, 0x10), name, "ArrayProperty");
    return property ? reinterpret_cast<GameArray<void*>*>(static_cast<std::byte*>(object) +
        Field<int>(property, 0x4C)) : nullptr;
}

void* AddWeaponEmissive(void* actor, void* meshComponent, void* settings, void** actorComponent) {
    auto* finish = modular_outfit::FindNativeFunction(actor, "FinishAddComponent", 64);
    auto* getMeshes = modular_outfit::FindNativeFunction(actor, "K2_GetComponentsByClass", 24);
    if (!finish || !getMeshes) return nullptr;
    const auto target = legacyRuntime ? mesh_compatibility::Target::Rebirth104
                                      : mesh_compatibility::Target::Rebirth105;
    static auto* type = custom_model_import::LoadNativeClass(L"/Script/EndGame.EndEmissiveColorComponent", target);
    auto* component = AddPreviewComponent(actor, type, {}, true);
    if (!component) return nullptr;
    auto** componentSettings = ObjectPropertySlot(component, "EmissiveColorSettings");
    auto* meshes = PreviewObjectArray(component, "Meshes");
    if (!componentSettings || !meshes || meshes->data) {
        DestroyPreviewComponent(actor, component);
        return nullptr;
    }
    struct { void* type; GameArray<void*> result{}; } params{Field<void*>(meshComponent, 0x10)};
    modular_outfit::ProcessEvent(actor, getMeshes, &params);
    // Transfer the engine-allocated array to the new component. That component
    // owns the storage and releases it when the component is removed.
    *meshes = params.result;
    if (!meshes->data || meshes->count != 1 || meshes->data[0] != meshComponent) {
        DestroyPreviewComponent(actor, component);
        return nullptr;
    }
    *componentSettings = settings;
    *actorComponent = component;
    struct Finish {
        void* component;
        bool manualAttachment{};
        std::byte padding[7]{};
        PreviewTransform transform;
    } registration{component, false, {}, {}};
    static_assert(sizeof(Finish) == 64);
    modular_outfit::ProcessEvent(actor, finish, &registration);
    return component;
}

void RestorePreviewMaterials(void* component, std::vector<std::uint64_t>& original) {
    auto* materials = PreviewObjectArray(component, "OverrideMaterials");
    auto* set = modular_outfit::FindNativeFunction(component, "SetMaterial", 16);
    if (!materials || !set || !materials->data || materials->count < 0 || materials->count > 64) return;
    const auto count = std::max(materials->count, static_cast<int>(original.size()));
    for (int i = 0; i < count; ++i) {
        auto* material = static_cast<std::size_t>(i) < original.size() ? TrackedWeakObject(original[i]) : nullptr;
        auto* current = materials->data && i < materials->count ? materials->data[i] : nullptr;
        if (current == material) continue;
        struct { int slot; int layer; void* material; } params{i, 0, material};
        modular_outfit::ProcessEvent(component, set, &params);
    }
}

struct GlowEngine {
    std::uint64_t Weak(void* object) {
        std::uint64_t handle{};
        if (object) SetTrackedWeakObject(handle, object);
        return handle;
    }
    void* Object(std::uint64_t handle) { return TrackedWeakObject(handle); }
    void*& Controller(void* actor) { return *ObjectPropertySlot(actor, "EmissiveColorComponent"); }
    void*& Override(void* actor) { return *ObjectPropertySlot(actor, "OverrideEmissiveColorSettings"); }
    void* Settings(void* controller) { return ObjectProperty(controller, "EmissiveColorSettings"); }
    // Destroying the component unregisters it, which is the game's own path
    // for releasing the colors it registered for the mesh.
    void Destroy(void* actor, void* controller) { DestroyPreviewComponent(actor, controller); }
    void* Create(void* actor, void* settings) {
        return AddWeaponEmissive(actor, MeshComponent(actor), settings, &Controller(actor));
    }
};

void ReleaseWeaponEmissive(WeaponEmissive& state, bool restoreMaterials) {
    GlowEngine engine;
    state.glow.Release(engine);
    if (restoreMaterials) {
        if (auto* component = state.meshComponent ? TrackedWeakObject(state.meshComponent) : nullptr)
            RestorePreviewMaterials(component, state.materials);
    }
    state.meshComponent = 0;
    state.materials.clear();
}

void RestoreWeaponEmissive(WeaponEmissive& state, void* settings) {
    GlowEngine engine;
    if (!state.glow.Restore(engine, settings)) Log("Could not restore the equipped weapon's glow\r\n");
    state = {};
}

void ApplyWeaponEmissive(WeaponEmissive& state, void* actor, void* mesh) {
    auto** controller = ObjectPropertySlot(actor, "EmissiveColorComponent");
    auto* apply = modular_outfit::FindNativeFunction(actor, "SetDirectEmissiveColor", 20);
    auto* meshComponent = MeshComponent(actor);
    const auto* materials = PreviewObjectArray(meshComponent, "OverrideMaterials");
    if (!controller || !ObjectPropertySlot(actor, "OverrideEmissiveColorSettings") || !apply || !materials ||
        materials->count < 0 || materials->count > 64 || (materials->count && !materials->data) ||
        !modular_outfit::FindNativeFunction(actor, "K2_DestroyComponent", 8)) return;
    // Only retire a controller dedicated to this weapon. It can be rebuilt.
    if (*controller) {
        const auto* meshes = PreviewObjectArray(*controller, "Meshes");
        if (!meshes || !meshes->data || meshes->count != 1 || meshes->data[0] != meshComponent) return;
    }
    state.materials.resize(materials->count);
    for (int i = 0; i < materials->count; ++i) {
        SetTrackedWeakObject(state.materials[i], materials->data[i]);
    }
    SetTrackedWeakObject(state.meshComponent, meshComponent);
    GlowEngine engine;
    if (!state.glow.Apply(engine, actor, MeshEmissiveSettings(mesh))) {
        Log("Could not apply the weapon appearance's glow\r\n");
        return;
    }
    if (!state.glow.controller) return;
    struct { std::uint64_t request, settingsId; float intensity; } params{
        CostumeSpec("RetroFITSWeaponAppearance"), 0, 1.0f,
    };
    modular_outfit::ProcessEvent(actor, apply, &params);
}

struct PreviewBounds {
    float center[3]{};
    float extent[3]{};
    float radius{};
};

void ReadPreviewBounds(void* mesh, const char* method, PreviewBounds& bounds) {
    if (mesh) {
        if (auto* get = modular_outfit::FindNativeFunction(mesh, method, sizeof(bounds))) {
            modular_outfit::ProcessEvent(mesh, get, &bounds);
        }
    }
}

void SetPreviewVisibility(void* component, bool visible) {
    if (auto* set = modular_outfit::FindNativeFunction(component, "SetVisibility", 2)) {
        bool params[]{visible, false};
        modular_outfit::ProcessEvent(component, set, &params);
    }
}

bool UseStockPreviewBounds(void* component, void* root) {
    auto* property = modular_outfit::FindProperty(Field<void*>(component, 0x10),
        "bUseAttachParentBound", "BoolProperty");
    auto* refresh = modular_outfit::FindNativeFunction(component, "SetBoundsScale", sizeof(float));
    if (!property || !refresh || ObjectProperty(component, "AttachParent") != root) return false;

    const auto bounds = ReflectedBit::From(property);
    if (!bounds.mask) return false;
    static_cast<std::uint8_t*>(component)[bounds.offset] |= bounds.mask;

    // The asset's imported bounds still describe the gloves on Tifa's arms.
    // Recompute the render bounds from the colocated, posed stock prop.
    float scale = 1.f;
    modular_outfit::ProcessEvent(component, refresh, &scale);
    return true;
}

void RestoreStaticPreview(StaticPreview& state) {
    if (auto* component = TrackedWeakObject(state.stockComponent)) {
        SetPreviewVisibility(component, state.stockVisible);
    }
    if (auto* actor = TrackedWeakObject(state.actor)) {
        DestroyPreviewComponent(actor, TrackedWeakObject(state.component));
    }
    state = {};
}

using PreviewVector = std::array<float, 3>;

PreviewVector CrossProduct(const PreviewVector& a, const PreviewVector& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

// Masamune's grip is the pivot. Rebirth's default framing puts the blade
// below the viewport. Offset in mesh space so the native diagonal is retained.
PreviewTransform FrameSephirothSword(PreviewTransform pose, const PreviewBounds& bounds) {
    constexpr float maxHalfLength = 80.f;
    constexpr float centerX = -62.f;
    const auto scale = std::min(1.f, maxHalfLength / bounds.extent[0]);
    PreviewVector offset{};
    for (int i = 0; i < 3; ++i) {
        offset[i] = ((i == 0 ? centerX : 0.f) - scale * bounds.center[i]) * pose.scale[i];
        pose.scale[i] *= scale;
    }
    const PreviewVector axis{pose.rotation[0], pose.rotation[1], pose.rotation[2]};
    const auto cross = CrossProduct(axis, offset);
    const auto twice = CrossProduct(axis, cross);
    for (int i = 0; i < 3; ++i)
        pose.translation[i] += offset[i] + 2.f * (pose.rotation[3] * cross[i] + twice[i]);
    return pose;
}

bool ValidSwordBounds(const PreviewBounds& bounds) {
    return bounds.extent[0] > 1.f && bounds.extent[0] < 1000.f &&
        std::all_of(std::begin(bounds.center), std::end(bounds.center),
                    [](float x) { return std::abs(x) <= 1000.f; });
}

void SetPreviewTransform(void* component, const PreviewTransform& pose) {
    unreal::Call move(component, "K2_SetWorldTransform");
    move.Put("NewTransform", pose).Put("bTeleport", true).Invoke(modular_outfit::ProcessEvent);
}

void RestoreSwordFraming() {
    auto& frame = picker.framing;
    if (!frame.mesh) return;
    if (frame.attached.actor) {
        RestoreStaticPreview(frame.attached);
    } else if (auto* component = TrackedWeakObject(frame.attached.stockComponent)) {
        try { SetPreviewTransform(component, frame.original); }
        catch (const std::exception& e) { Log(e.what()); Log("\r\n"); }
    }
    frame = {};
}

// Rebirth animates the preview actor's root after the menu tick. Keep the
// framing on a child so the native turntable cannot overwrite its offset.
bool AttachSwordPreview(void* actor, void* root, void* mesh, bool skeletal, const PreviewBounds& bounds) {
    auto* visible = modular_outfit::FindNativeFunction(root, "IsVisible", 1);
    if (!visible || !modular_outfit::FindNativeFunction(root, "SetVisibility", 2)) return false;
    const auto target = legacyRuntime ? mesh_compatibility::Target::Rebirth104
                                      : mesh_compatibility::Target::Rebirth105;
    auto* type = custom_model_import::LoadNativeClass(skeletal ? L"/Script/Engine.SkeletalMeshComponent"
                                                              : L"/Script/Engine.StaticMeshComponent", target);
    auto* child = AddPreviewComponent(actor, type, FrameSephirothSword({}, bounds), false);
    if (!child) return false;
    try {
        if (auto* collision = modular_outfit::FindNativeFunction(child, "SetCollisionEnabled", 1)) {
            std::uint8_t disabled{};
            modular_outfit::ProcessEvent(child, collision, &disabled);
        }
        if (skeletal) {
            SetWeaponMesh(child, mesh);
        } else {
            unreal::Call set(child, "SetStaticMesh");
            set.Put("NewMesh", mesh).Invoke(modular_outfit::ProcessEvent);
        }
        if (ObjectProperty(child, "AttachParent") != root ||
            ObjectProperty(child, skeletal ? "SkeletalMesh" : "StaticMesh") != mesh) {
            DestroyPreviewComponent(actor, child);
            return false;
        }
        auto* materials = PreviewObjectArray(root, "OverrideMaterials");
        auto* set = modular_outfit::FindNativeFunction(child, "SetMaterial", 16);
        if (set && materials && materials->data && materials->count <= 64) {
            for (int i = 0; i < materials->count; ++i) {
                if (!materials->data[i]) continue;
                struct { int slot; int layer; void* material; } params{i, 0, materials->data[i]};
                modular_outfit::ProcessEvent(child, set, &params);
            }
        }
    } catch (const std::exception& e) {
        DestroyPreviewComponent(actor, child);
        Log(("Could not attach Sephiroth weapon preview: " + std::string(e.what()) + "\r\n").c_str());
        return false;
    }
    auto& state = picker.framing.attached;
    modular_outfit::ProcessEvent(root, visible, &state.stockVisible);
    SetTrackedWeakObject(state.actor, actor);
    SetTrackedWeakObject(state.component, child);
    SetTrackedWeakObject(state.stockComponent, root);
    SetPreviewVisibility(root, false);
    return true;
}

void UpdateSwordFraming(void* window, void* world) {
    if (Field<std::uint64_t>(window, 0x420) != CostumeSpec("W_SWD_0001")) {
        RestoreSwordFraming();
        return;
    }
    auto* actor = NativeWeaponPreview(window, world);
    if (!actor) return;
    // A skin on a static prop already has its own child with a relative pose.
    if (picker.staticPreview.component && TrackedWeakObject(picker.staticPreview.actor) == actor) return;
    auto* component = MeshComponent(actor);
    const bool skeletal = component != nullptr;
    if (!component) component = ObjectProperty(actor, "RootComponent");
    auto* mesh = ObjectProperty(component, skeletal ? "SkeletalMesh" : "StaticMesh");
    if (!mesh) return;
    auto& frame = picker.framing;
    if (frame.attached.stockComponent && TrackedWeakObject(frame.attached.stockComponent) == component &&
        TrackedWeakObject(frame.mesh) == mesh &&
        (!frame.attached.actor || TrackedWeakObject(frame.attached.component))) return;
    RestoreSwordFraming();
    PreviewBounds bounds;
    ReadPreviewBounds(mesh, skeletal ? "GetImportedBounds" : "GetBounds", bounds);
    // The cooked Masamune bounds are also usable on builds without a reflected getter.
    if (!ValidSwordBounds(bounds))
        bounds = {{91.84f, 0.f, 7.04f}, {124.94f, 3.56f, 11.99f}, 125.57f};
    if (ObjectProperty(actor, "RootComponent") == component &&
        AttachSwordPreview(actor, component, mesh, skeletal, bounds)) {
        SetTrackedWeakObject(frame.mesh, mesh);
        return;
    }
    try {
        unreal::Call get(component, "K2_GetComponentToWorld");
        get.Invoke(modular_outfit::ProcessEvent);
        frame.original = get.Get<PreviewTransform>("ReturnValue");
        SetPreviewTransform(component, FrameSephirothSword(frame.original, bounds));
        SetTrackedWeakObject(frame.attached.stockComponent, component);
        SetTrackedWeakObject(frame.mesh, mesh);
    } catch (const std::exception& e) {
        Log(("Could not center Sephiroth weapon preview: " + std::string(e.what()) + "\r\n").c_str());
    }
}

bool ApplyStockGlovePose(void* component) {
    // The stock previews are baked static meshes. These component-space
    // transforms come from matching UVs between the stock Leather Gloves and
    // Crystal Gloves render meshes (WE0002_00 and WE0002_15) and their UI props.
    constexpr struct {
        const char* forearm;
        const char* hand;
        PreviewVector bindOrigin;
        PreviewVector axis;
        float w;
        PreviewVector offset;
    } poses[] = {
        {"R_Forearm_a", "R_Hand_a", {0.09951f, 27.98214f, 123.10185f},
         {0.63934190f, 0.57000506f, 0.48758250f}, 0.16911378f, {-106.184316f, -22.440371f, 17.732993f}},
        {"L_Forearm_a", "L_Hand_a", {0.09951f, -27.98214f, 123.10184f},
         {-0.47500453f, -0.58336369f, -0.05578729f}, 0.65646422f, {97.903564f, -50.926906f, -13.754041f}},
    };
    auto* find = modular_outfit::FindNativeFunction(component, "GetBoneIndex", 12);
    auto* get = modular_outfit::FindNativeFunction(component, "GetBoneTransformByName", 64);
    auto* set = modular_outfit::FindNativeFunction(component, "SetBoneTransformByName", 65);
    if (!find || !get || !set) return false;

    struct ReadPose {
        std::uint64_t bone;
        std::uint8_t space{1}; // EBoneSpaces::ComponentSpace
        std::byte padding[7]{};
        PreviewTransform transform;
    };
    struct WritePose {
        std::uint64_t bone;
        std::byte padding0[8]{};
        PreviewTransform transform;
        std::uint8_t space{1};
        std::byte padding1[15]{};
    };
    static_assert(sizeof(ReadPose) == 64 && offsetof(WritePose, space) == 64);
    std::array<WritePose, std::size(poses)> commands{};
    for (std::size_t i = 0; i < std::size(poses); ++i) {
        const auto& pose = poses[i];
        for (const auto name : {pose.forearm, pose.hand}) {
            struct { std::uint64_t bone; int index{-1}; } lookup{CostumeSpec(name)};
            modular_outfit::ProcessEvent(component, find, &lookup);
            if (lookup.index < 0) return false;
        }
        ReadPose current{CostumeSpec(pose.forearm), 1, {}, {}};
        modular_outfit::ProcessEvent(component, get, &current);
        const auto& rest = current.transform;
        const PreviewVector point{rest.translation[0], rest.translation[1], rest.translation[2]};
        const auto& bind = pose.bindOrigin;
        if (!(std::hypot(point[0] - bind[0], point[1] - bind[1], point[2] - bind[2]) < 10.f)) return false;

        auto& command = commands[i];
        command.bone = current.bone;
        command.transform = rest;
        const auto& delta = pose.axis;
        const auto uv = CrossProduct(delta, point);
        const auto uuv = CrossProduct(delta, uv);
        const PreviewVector restAxis{rest.rotation[0], rest.rotation[1], rest.rotation[2]};
        const auto uvRotation = CrossProduct(delta, restAxis);
        const float w = rest.rotation[3];
        for (int j = 0; j < 3; ++j) {
            command.transform.translation[j] = point[j] + 2 * (pose.w * uv[j] + uuv[j]) + pose.offset[j];
            command.transform.rotation[j] = pose.w * restAxis[j] + w * delta[j] + uvRotation[j];
        }
        command.transform.rotation[3] = pose.w * w -
            delta[0] * restAxis[0] - delta[1] * restAxis[1] - delta[2] * restAxis[2];
    }
    for (auto& command : commands) modular_outfit::ProcessEvent(component, set, &command);
    return true;
}

void ShowSkinOnStaticPreview(void* actor, void* root, void* mesh) {
    auto& state = picker.staticPreview;
    SetTrackedWeakObject(state.actor, actor);
    state.selection = picker.draft;
    if (!mesh) return;
    auto* visible = modular_outfit::FindNativeFunction(root, "IsVisible", 1);
    if (!visible || !modular_outfit::FindNativeFunction(root, "SetVisibility", 2)) return;
    const auto target = legacyRuntime ? mesh_compatibility::Target::Rebirth104
                                      : mesh_compatibility::Target::Rebirth105;
    void* component = nullptr;
    if (std::string_view(player_roster::characters[picker.player].menu) == "Tifa") {
        static auto* poseable = custom_model_import::LoadNativeClass(L"/Script/Engine.PoseableMeshComponent", target);
        component = AddPreviewComponent(actor, poseable, {}, false);
        if (component && (!UseStockPreviewBounds(component, root) ||
            !SetWeaponMesh(component, mesh) || !ApplyStockGlovePose(component))) {
            DestroyPreviewComponent(actor, component);
            component = nullptr;
        }
    }
    if (!component) {
        static auto* skeletal = custom_model_import::LoadNativeClass(L"/Script/Engine.SkeletalMeshComponent", target);
        PreviewTransform transform;
        PreviewBounds stockBounds, skinBounds;
        ReadPreviewBounds(ObjectProperty(root, "StaticMesh"), "GetBounds", stockBounds);
        ReadPreviewBounds(mesh, "GetImportedBounds", skinBounds);
        if (picker.player == player_roster::sephiroth && ValidSwordBounds(skinBounds)) {
            transform = FrameSephirothSword({}, skinBounds);
        } else if (std::isfinite(stockBounds.radius) && std::isfinite(skinBounds.radius) &&
            stockBounds.radius > 0 && skinBounds.radius > 0) {
            const auto scale = std::clamp(stockBounds.radius / skinBounds.radius, 0.25f, 4.f);
            for (int i = 0; i < 3; ++i) {
                transform.scale[i] = scale;
                transform.translation[i] = stockBounds.center[i] - skinBounds.center[i] * scale;
            }
        }
        component = AddPreviewComponent(actor, skeletal, transform, false);
        if (!component) return;
        if (!SetWeaponMesh(component, mesh)) {
            DestroyPreviewComponent(actor, component);
            return;
        }
    }
    if (auto* collision = modular_outfit::FindNativeFunction(component, "SetCollisionEnabled", 1)) {
        std::uint8_t disabled{};
        modular_outfit::ProcessEvent(component, collision, &disabled);
    }
    modular_outfit::ProcessEvent(root, visible, &state.stockVisible);
    SetTrackedWeakObject(state.component, component);
    SetTrackedWeakObject(state.stockComponent, root);
    SetPreviewVisibility(root, false);
}

void RestorePreview() {
    RestoreSwordFraming();
    if (picker.staticPreview.actor) RestoreStaticPreview(picker.staticPreview);
    UpdateMesh(nullptr, picker.preview, stock);
}

bool RequestWeaponPreview(void* window, std::uint64_t item);

void TickPreview(void* window, void* world) {
    // Stock rows have their own native preview actors, including material,
    // animation, and lighting setup. Cosmetic-only meshes have no item ID.
    if (picker.nested && !player_roster::IsGuest(picker.player)) {
        const auto look = picker.draft == stock ? EquippedItem(picker.player) : picker.draft;
        const auto* vanilla = look == stock ? nullptr : weaponSkins[look].vanilla;
        const auto item = vanilla ? CostumeSpec(vanilla->id) :
            look == stock ? CurrentSlot(picker.player) : 0;
        if (picker.nativePreview.Show(item, Field<std::uint64_t>(window, 0x420),
            [] { if (picker.preview.component || picker.staticPreview.actor) RestorePreview(); },
            [window](auto key) { return RequestWeaponPreview(window, key); })) return;
    }
    auto* actor = NativeWeaponPreview(window, world);
    auto* component = MeshComponent(actor);
    if (!component) {
        auto* root = ObjectProperty(actor, "RootComponent");
        if (IsType(root, "StaticMeshComponent") && picker.draft != stock) {
            auto& state = picker.staticPreview;
            if (TrackedWeakObject(state.actor) == actor && state.selection == picker.draft) return;
            RestorePreview();
            ShowSkinOnStaticPreview(actor, root, SkinMesh(weaponSkins[picker.draft]));
        } else {
            RestorePreview();
        }
        return;
    }
    if (picker.staticPreview.actor) RestoreStaticPreview(picker.staticPreview);
    auto& preview = picker.preview;
    if (preview.component && TrackedWeakObject(preview.component) != component) RestorePreview();
    auto* original = BaseMesh(component, preview);
    if (!original) return;

    const auto look = picker.draft == stock ? EquippedItem(picker.player) : picker.draft;
    auto* desired = look == stock
        ? BaseMesh(WeaponComponent(picker.player, world, true), menuMeshes[picker.player])
        : SkinMesh(weaponSkins[look]);
    if (!desired) desired = original;
    ReplaceMesh(actor, component, preview, original, desired);
}

bool IsOpen(void* window) {
    if (!window || !picker.window || TrackedWeakObject(picker.window) != window ||
        Field<int>(window, 0x7B4) != kWeapon) return false;
    const auto state = Field<std::uint8_t>(window, 0x590);
    return picker.nested ? state == appearancePickerReady : state >= 0x14 && state <= 0x19;
}

void ResetPicker();
void MaintainPicker(void* window);
void BackToWeapons(void* window);
void BackFromAppearance(void* window);

}

// Alphreid shares Cloud's spine but omits C_Weapon_a/b, so the inherited
// Attach_Weapon01 resolves to the mesh origin. Rebind only a sheathed sword
// to the shared spine. Native draws, visibility, and subsequent swaps stay intact.
void AttachAlphreidSword(void* body, void* root) {
    static const auto spine = CostumeSpec("C_Spine_d");
    unreal::Call bone(body, "GetBoneIndex");
    bone.Put("BoneName", spine).Invoke(modular_outfit::ProcessEvent);
    if (bone.Get<int>("ReturnValue") < 0) return;
    bone.Put("BoneName", CostumeSpec("C_Weapon_b")).Invoke(modular_outfit::ProcessEvent);
    if (bone.Get<int>("ReturnValue") >= 0) return; // A replacement mesh already supports the socket.

    // Standard Cloud's Attach_Weapon01 relative to C_Spine_d in the reference pose.
    // Let Unreal follow the animated bone instead of updating world position each frame.
    constexpr weapon_appearance::PreviewTransform back{
        {-0.135044f, 0.040515f, 0.981993f, -0.125741f},
        {36.30798f, -6.38806f, 14.83100f}
    };
    unreal::Call move(root, "K2_SetRelativeTransform");
    move.Put("NewTransform", back).Put("bTeleport", true);
    unreal::Call attach(root, "K2_AttachToComponent");
    constexpr std::uint8_t keepRelative = 0;
    attach.Put("Parent", body).Put("SocketName", spine)
        .Put("LocationRule", keepRelative).Put("RotationRule", keepRelative)
        .Put("ScaleRule", keepRelative).Put("bWeldSimulatedBodies", false)
        .Invoke(modular_outfit::ProcessEvent);
    if (attach.Get<bool>("ReturnValue")) {
        move.Invoke(modular_outfit::ProcessEvent);
        static bool reported{};
        if (!reported) Log("Attached Alphreid sword to Cloud's upper spine\r\n");
        reported = true;
    }
}

void UpdateAlphreidWeaponAttachment() {
    using namespace weapon_appearance;
    static bool incompatible{};
    if (incompatible) return;
    static const auto alphreid = CostumeSpec("PC0000_11");
    static const auto noMask = CostumeSpec("PC0000_17");
    static const auto sheathed = CostumeSpec("Attach_Weapon01");
    for (std::size_t i = 0; i < fitActors[0].size(); ++i) {
        auto& tracked = fitActors[0][i];
        if (!tracked.actor) continue;
        auto* cloud = TrackedWeakObject(tracked.actor);
        auto* body = cloud ? Field<void*>(cloud, 0x288) : nullptr;
        auto* mesh = body ? Field<void*>(body, legacyRuntime ? 0x518 : 0x508) : nullptr;
        if (!mesh) continue;
        const auto name = Field<std::uint64_t>(mesh, 0x18);
        if ((name != alphreid && name != noMask) || !modular_outfit::Available()) continue;

        auto* level = Field<void*>(cloud, 0x20);
        auto* world = level ? Field<void*>(level, 0x20) : nullptr;
        auto* actor = WeaponActor(0, world, i == 1);
        auto* root = ObjectProperty(actor, "RootComponent");
        if (!root || ObjectProperty(root, "AttachParent") != body) continue;
        auto* socket = modular_outfit::FindProperty(Field<void*>(root, 0x10), "AttachSocketName", "NameProperty");
        const auto offset = unreal::Offset(socket, sizeof(sheathed));
        if (offset < 0 || Field<std::uint64_t>(root, offset) != sheathed) continue;
        try {
            AttachAlphreidSword(body, root);
        } catch (const std::exception& error) {
            incompatible = true;
            Log((std::string("Alphreid attachment failed: ") + error.what() + "\r\n").c_str());
            return;
        }
    }
}

void TickWeaponSkins() {
    using namespace weapon_appearance;
    AddStockAppearances();
    auto* window = picker.window ? TrackedWeakObject(picker.window) : nullptr;
    if (picker.window && (!window || !IsOpen(window))) {
        ResetPicker();
        window = nullptr;
    }
    if (window) MaintainPicker(window);
    const bool preview = window && IsOpen(window) && (picker.nested || picker.draft != stock);
    auto* menu = MenuWorld();
    auto* field = ResolveNamedCall<void*(*)(), kNamedGetFieldWorld>()();
    RefreshGrants(field);
    for (std::uint8_t player = 0; player < kWeaponPlayerCount; ++player) {
        const bool hasInventory = player < equippedWeaponItems.size();
        if (validateLoadedWeapon[player] || (hasInventory && !nativeRows.empty())) SyncItems(player);
        const bool hasSelection = !equippedWeaponSkins[player].empty() ||
            (hasInventory && !equippedWeaponItems[player].empty());
        const auto equipped = hasSelection ? Appearance(player) : stock;
        // Guests can lack a separate inventory preview actor.
        const auto displayed = preview && picker.nested && picker.player == player &&
            player_roster::IsGuest(player) ? picker.draft : equipped;
        if (displayed != stock || menuMeshes[player].component) {
            UpdateMesh(WeaponActor(player, menu, true), menuMeshes[player], displayed);
        }
        if (equipped != stock || fieldMeshes[player].component) {
            UpdateMesh(WeaponActor(player, field, false), fieldMeshes[player], equipped);
        }
    }
    if (preview) TickPreview(window, menu);
    if (window && picker.player == player_roster::sephiroth && picker.requestedGuestPreview)
        UpdateSwordFraming(window, menu);
}

void AddOutfit(OutfitDialog& options, std::uint64_t spec, int variant, const wchar_t* label,
               std::size_t custom = 0) {
    if (!spec && !custom) {
        return;
    }
    if (std::any_of(options.choices.begin(), options.choices.end(), [&](const OutfitChoice& choice) {
            return custom ? choice.custom == custom : !choice.custom && choice.spec == spec;
        })) {
        return;
    }
    auto& choice = options.choices.emplace_back(OutfitChoice{spec, variant, custom, {}});
    lstrcpynW(choice.label, label, ARRAYSIZE(choice.label));
}

std::wstring FormatCustomLabel(const dresscode_catalog::Outfit& outfit) {
    auto text = outfit.name.empty() ? outfit.description : outfit.name;
    const auto& path = outfit.actorPath.empty() ? outfit.meshPath : outfit.actorPath;
    if (text.empty()) {
        const auto object = path.find_last_of('.');
        text = path.substr(object == path.npos ? path.find_last_of('/') + 1 : object + 1);
    }
    if (!outfit.variantParentName.empty()) {
        text += " (" + outfit.variantParentName + ")";
    }
    // Some colorways reuse the same label in nested folders. Include the
    // subfolder to distinguish them without depending on the pack's name.
    const auto duplicate = std::count_if(importedOutfits.begin(), importedOutfits.end(), [&](const auto& other) {
        return other.player == outfit.player && (other.name.empty() ? other.description : other.name) == text;
    });
    if (duplicate > 1) {
        const auto root = path.find('/', 1);
        const auto group = root == path.npos ? path.npos : path.find('/', root + 1);
        const auto leaf = path.find_last_of('/');
        if (group != path.npos && leaf > group) {
            text += " (" + path.substr(group + 1, leaf - group - 1) + ")";
        } else if (!outfit.name.empty() && !outfit.description.empty()) {
            const auto identical = std::count_if(importedOutfits.begin(), importedOutfits.end(),
                [&](const auto& other) {
                    return other.player == outfit.player && other.name == outfit.name &&
                           other.description == outfit.description;
                });
            const auto object = path.find_last_of('.');
            const auto qualifier = identical <= 1 ? outfit.description :
                path.substr(object == path.npos ? leaf + 1 : object + 1);
            text += " (" + qualifier + ")";
        }
    }
    const auto count = static_cast<int>(text.size());
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), count, nullptr, 0);
    if (!length) return L"Custom Outfit";
    std::wstring output(length, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), count, output.data(), length);
    return output;
}

std::wstring CustomLabel(const dresscode_catalog::Outfit& outfit) {
    const auto& effects = importedEffects[&outfit - importedOutfits.data()];
    return effects.displayName.empty() ? FormatCustomLabel(outfit) : effects.displayName;
}

bool IsStoryFlagSet(const char* name) {
    const auto flag = CostumeSpec(name);
    return ResolveNamedCall<bool(*)(const std::uint64_t*), kNamedTestStoryFlag>()(&flag);
}

bool IsMainMenuFitChangeLocked() {
    if (IsStoryFlagSet("stfStory2100_Ch06_Amor")) {
        return true;
    }
    if (IsStoryFlagSet("stfStory1360_FERRY_Chapter05_Parent")) {
        return false;
    }

    // Upper Junon story steps cover the uniform sequence through boarding the ferry.
    static constexpr const char* kJunonUniformSteps[] = {
        "stfStory1350_Ch04_Step530", "stfStory1350_Ch04_Step530_s010",
        "stfStory1350_Ch04_Step530_s020", "stfStory1350_Ch04_Step540",
        "stfStory1350_Ch04_Step545", "stfStory1350_Ch04_Step545_s010",
        "stfStory1350_Ch04_Step550", "stfStory1350_Ch04_Step570",
        "stfStory1350_Ch04_Step570_s010", "stfStory1350_Ch04_Step610",
        "stfStory1350_Ch04_Step610_s010", "stfStory1350_Ch04_Step630",
        "stfStory1350_Ch04_Step670", "stfStory1350_Ch04_Step680",
        "stfStory1350_Ch04_Step685",
    };
    return std::any_of(std::begin(kJunonUniformSteps), std::end(kJunonUniformSteps), IsStoryFlagSet);
}

bool IsVanillaOutfitUnlocked(const CostumeLabel& costume) {
    switch (costume.unlock) {
    case OutfitRequirement::Flashback:
        // The story equips the clean and dirty uniforms as distinct native
        // variants. Never offer either as a permanent replacement for Cloud.
        return EquippedSpec(0) == CostumeSpec(costume.spec);
    case OutfitRequirement::Default:
        return true;
    case OutfitRequirement::KeyItem:
        return ResolveNamedCall<int(*)(std::uint64_t, std::uint8_t), kNamedCountInventoryItem>()(CostumeSpec(costume.unlockId), 4) > 0;
    case OutfitRequirement::StoryFlag:
        return IsStoryFlagSet(costume.unlockId);
    case OutfitRequirement::Loveless:
        // Both outcomes complete the final interactive act, regardless of performance rank.
        return IsStoryFlagSet("stfStory2350_LOVELESS_3rdRound_Good") ||
               IsStoryFlagSet("stfStory2350_LOVELESS_3rdRound_Normal");
    }
    return false;
}

// Native completion and history flags from docs/AcquisitionCatalog.md.
struct QuestAcquisition {
    const char* id;
    const char* completion;
    const char* history;
};
constexpr QuestAcquisition kAcquisitionQuests[] = {
    {"Quest01", "stfStory_Quest01_End", "stfStory_Quest01_HasCleared"},
    {"Quest02", "stfStory_Quest02_End", "stfStory_Quest02_HasCleared"},
    {"Quest03", "stfStory_Quest03_End", "stfStory_Quest03_HasCleared"},
    {"Quest03_R", "stfStory_Quest03_End", "stfStory_Quest03_HasCleared"},
    {"Quest04", "stfStory_Quest04_End", "stfStory_Quest04_HasCleared"},
    {"Quest05", "stfStory_Quest05_End", "stfStory_Quest05_HasCleared"},
    {"Quest05_R", "stfStory_Quest05_End", "stfStory_Quest05_HasCleared"},
    {"Quest06", "stfStory_Quest06_End", "stfStory_Quest06_HasCleared"},
    {"Quest07", "stfStory_Quest07_End", "stfStory_Quest07_HasCleared"},
    {"Quest08", "stfStory_Quest08_End", "stfStory_Quest08_HasCleared"},
    {"Quest09", "stfStory_Quest09_End", "stfStory_Quest09_HasCleared"},
    {"Quest10", "stfStory_Quest10_End", "stfStory_Quest10_HasCleared"},
    {"Quest11", "stfStory_Quest11_End", "stfStory_Quest11_HasCleared"},
    {"Quest12", "stfStory_Quest12_End", "stfStory_Quest12_HasCleared"},
    {"Quest13", "stfStory_Quest13_End", "stfStory_Quest13_HasCleared"},
    {"Quest14", "stfStory_Quest14_End", "stfStory_Quest14_HasCleared"},
    {"Quest15", "stfStory_Quest15_End", "stfStory_Quest15_HasCleared"},
    {"Quest16", "stfStory_Quest16_End", "stfStory_Quest16_HasCleared"},
    {"Quest19", "stfStory_Quest19_End", "stfStory_Quest19_HasCleared"},
    {"Quest17", "stfStory_Quest17_End", "stfStory_Quest17_HasCleared"},
    {"Quest18", "stfStory_Quest18_End", "stfStory_Quest18_HasCleared"},
    {"Quest21", "stfStory_Quest21_End", "stfStory_Quest21_HasCleared"},
    {"quest20", "stfStory_Quest20_End", "stfStory_Quest20_HasCleared"},
    {"Quest36", "stfStory_Quest36_End", "stfStory_Quest36_HasCleared"},
    {"Quest22", "stfStory_Quest22_End", "stfStory_Quest22_HasCleared"},
    {"Quest23", "stfStory_Quest23_End", "stfStory_Quest23_HasCleared"},
    {"Quest24", "stfStory_Quest24_End", "stfStory_Quest24_HasCleared"},
    {"Quest25", "stfStory_Quest25_End", "stfStory_Quest25_HasCleared"},
    {"Quest26", "stfStory_Quest26_End", "stfStory_Quest26_HasCleared"},
    {"Quest27", "stfStory_Quest27_End", "stfStory_Quest27_HasCleared"},
    {"Quest28", "stfStory_Quest28_End", "stfStory_Quest28_HasCleared"},
    {"Quest29", "stfStory_Quest29_End", "stfStory_Quest29_HasCleared"},
    {"Quest30", "stfStory_Quest30_End", "stfStory_Quest30_HasCleared"},
    {"Quest31", "stfStory_Quest31_End", "stfStory_Quest31_HasCleared"},
    {"Quest32", "stfStory_Quest32_End", "stfStory_Quest32_HasCleared"},
    {"Quest33", "stfStory_Quest33_End", "stfStory_Quest33_HasCleared"},
    {"Quest34", "stfStory_Quest34_End", "stfStory_Quest34_HasCleared"},
    {"Quest35", "stfStory_Quest35_End", "stfStory_Quest35_HasCleared"},
};

struct ChestSource {
    std::uint64_t location;
    std::uint64_t placement;
};

ChestSource ChestSourceNames(const std::string& source) {
    // Sidecar loading stores canonical location/placement IDs.
    const auto slash = source.find('/');
    return {CostumeSpec(source.substr(0, slash).c_str()),
            CostumeSpec(source.c_str() + slash + 1)};
}

bool IsChestOpened(ChestSource source) {
    // False selects saved state in the native getter.
    return ResolveNamedCall<bool(*)(void*, std::uint64_t, std::uint64_t, bool), kNamedTestAcquisitionFlag>()(
        nullptr, source.location, source.placement, false);
}

bool IsOutfitQuestCleared(const std::string& id) {
    const auto quest = std::find_if(std::begin(kAcquisitionQuests), std::end(kAcquisitionQuests),
        [&](const QuestAcquisition& row) { return _stricmp(id.c_str(), row.id) == 0; });
    return quest != std::end(kAcquisitionQuests) &&
        (IsStoryFlagSet(quest->completion) || IsStoryFlagSet(quest->history));
}

bool IsCustomOutfitUnlocked(std::size_t index) {
    return outfit_effects::IsOutfitUnlocked(importedEffects, index, UnlockModdedOutfits(),
        [](std::size_t member) { return fits_shop::IsOwned(outfitPurchaseKeys[member]); },
        [](const auto& source) { return IsChestOpened(ChestSourceNames(source)); },
        IsOutfitQuestCleared);
}

bool BoothCanEquip(const changing_room::Row& row, const OutfitChoice& choice) {
    return row.CanEquip(choice, importedEffects) &&
        (!choice.custom || IsCustomOutfitUnlocked(choice.custom - 1));
}

struct ShopProduct {
    std::byte type[8]{};
    GameArray<wchar_t> name{};
    std::uint64_t item = 0;
    std::uint64_t id = 0;
    std::byte properties[0x10]{};
    int itemIndex = -1;
    int owned = 0;
    int inventory[2]{};
    int price = 0;
    int stockType = 0;
    int maxQuantity = 1;
    int remaining = 1;
    int stockDisplay = 1;
    int reserved = 0;
    std::byte icon[4]{};
    std::uint8_t limitedStock = 1;
    std::byte extra[11]{};
};
static_assert(sizeof(ShopProduct) == 0x70 && offsetof(ShopProduct, price) == 0x48 &&
              offsetof(ShopProduct, id) == 0x20 && offsetof(ShopProduct, limitedStock) == 0x64);

struct ShopBuild {
    void* model = nullptr;
    std::uint64_t shop = 0;
};

thread_local ShopBuild shopBuild;
std::unordered_map<std::uint64_t, std::size_t> shopProducts;

ShopProduct* NativeShopProduct(void* model, int row) {
    return ResolveNamedCall<ShopProduct*(*)(void*, int), kNamedGetShopProduct>()(model, row);
}

int GilBalance() {
    // The stock shop uses this getter when its currency is gil.
    return ResolveNamedCall<int(*)(), kNamedGetGil>()();
}

bool PayGil(int amount) {
    const int before = GilBalance();
    if (before < amount) {
        return false;
    }
    // The native Gil-shop purchase applies this same inventory mutation.
    ResolveNamedCall<void(*)(int), kNamedAddGil>()(-amount);
    return GilBalance() == before - amount;
}

constexpr char kCatchUpShop[] = "GOLDS_ITEM_001";
constexpr char kCatchUpChapter12[] = "stfStory2350_GOLDS_ch12_parent";
constexpr char kCatchUpChapter13[] = "stfStory3100_FOREA_ch13_parent";
constexpr char kCatchUpChapter14[] = "stfStory3120_CAPTL_Ch14_parent";

bool IsCatchUpShop(std::uint64_t shop) {
    // The common chapter-start flags can be clear during normal play.
    return shop == CostumeSpec(kCatchUpShop) &&
        (IsStoryFlagSet(kCatchUpChapter12) || IsStoryFlagSet(kCatchUpChapter13)) &&
        !IsStoryFlagSet(kCatchUpChapter14);
}

int ShopOfferPrice(std::size_t index, std::uint64_t shop) {
    if (shop == CostumeSpec(kCatchUpShop) && !IsCatchUpShop(shop)) {
        return 0;
    }
    const auto& offers = importedEffects[index].acquisition.shops;
    const auto offer = std::find_if(offers.begin(), offers.end(), [&](const auto& candidate) {
        return CostumeSpec(candidate.id.c_str()) == shop;
    });
    return offer != offers.end() ? offer->gil : 0;
}

void SetFitShopStock(ShopProduct& product, bool unlocked) {
    product.owned = unlocked ? 1 : 0;
    product.maxQuantity = unlocked ? 0 : 1;
    product.remaining = product.maxQuantity;
    product.stockDisplay = product.remaining;
}

std::optional<std::uint64_t> ShopCurrency(std::uint64_t shop) {
    if (!shop) {
        return std::nullopt;
    }
    // The ShopList accessor writes its final flag at offset 0x18.
    alignas(8) std::byte accessor[0x20]{};
    ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedLookupShopCurrency>()(accessor, shop);
    auto* row = Field<void*>(accessor, 8);
    if (!row) {
        return std::nullopt;
    }
    const auto currency = Field<std::uint64_t>(row, 0x30);
    return currency == CostumeSpec("it_gil") ? 0 : currency;
}

bool IsCompanionCardShop(std::uint64_t shop) {
    return shop == CostumeSpec("COSTT_SPITEM_CLOUD") ||
           shop == CostumeSpec("COSTT_SPITEM_TIFA") || shop == CostumeSpec("COSTT_SPITEM_AERITH");
}

int ShopBalance(std::uint64_t shop) {
    const auto currency = ShopCurrency(shop);
    if (!currency) return 0;
    return *currency ? ResolveNamedCall<int(*)(std::uint64_t, std::uint8_t), kNamedCountInventoryItem>()(*currency, 4) : GilBalance();
}

bool PayShopCurrency(std::uint64_t shop, int amount) {
    const auto currency = ShopCurrency(shop);
    if (!currency) return false;
    if (!*currency) return !IsCompanionCardShop(shop) && PayGil(amount);
    if (!IsCompanionCardShop(shop)) return false;
    const int before = ShopBalance(shop);
    if (before < amount) return false;
    // Native shop checkout debits a key-item currency using its FName and a positive cost.
    ResolveNamedCall<void(*)(const std::uint64_t*, int), kNamedAddInventoryCurrency>()(&*currency, amount);
    return ShopBalance(shop) == before - amount;
}

std::uint64_t CurrentShop() {
    std::uint64_t shop{};
    ResolveNamedCall<void(*)(std::uint64_t*), kNamedGetCurrentShop>()(&shop);
    return shop;
}

void BuildShopProducts(void* model, std::uint64_t shop, std::uint8_t category,
                       std::uint64_t options, bool rebuild) {
    // These are the native product filters for the Items and All Products tabs.
    constexpr std::uint8_t items = 0;
    constexpr std::uint8_t allProducts = 9;
    const auto currency = ShopCurrency(shop);
    const bool gilShop = currency && !*currency;
    const bool cardShop = currency && *currency && IsCompanionCardShop(shop);
    if ((gilShop || cardShop) && legacyRuntime) RegisterMountedOutfits104();
    const auto previous = std::exchange(shopBuild,
        !importedOutfits.empty() && ((gilShop && (category == items || category == allProducts)) || cardShop)
            ? ShopBuild{model, shop} : ShopBuild{});
    ResolveNamedCall<void(*)(void*, std::uint64_t, std::uint8_t, std::uint64_t, bool), kNamedBuildShopProducts>()(
        model, shop, category, options, rebuild);
    shopBuild = previous;
}

void AppendFitsToShopProducts(void* productNames, int count) {
    auto* model = shopBuild.model;
    if (model && static_cast<std::byte*>(model) + 0x78 == productNames && fits_shop::CanPurchase()) {
        try {
            // The native Buy list is about to enumerate keys from its product map.
            const auto existing = Field<GameArray<std::uint64_t>>(model, 0x78);
            std::vector<std::size_t> candidates;
            for (std::size_t i = 0; i < importedOutfits.size(); ++i) {
                if (!importedEffects[i].hidden && ShopOfferPrice(i, shopBuild.shop) > 0) {
                    candidates.push_back(i);
                }
            }
            for (const auto& row : outfit_effects::GroupVariants(importedOutfits, importedEffects, candidates)) {
                // Only group variants explicitly offered at this shop.
                const auto i = row.variants.front();
                const int price = ShopOfferPrice(i, shopBuild.shop);
                ShopProduct product;
                product.id = CostumeSpec(("retroFITS_Shop_" + std::to_string(i)).c_str());
                // The native detail panel requires a real ItemData record.
                // Checkout identifies the FIT by its separate shop product ID.
                product.item = CostumeSpec("key_CostaClothes_card");
                product.price = price;
                const bool unlocked = IsCustomOutfitUnlocked(i);
                SetFitShopStock(product, unlocked);
                const auto* end = existing.data ? existing.data + existing.count : nullptr;
                const auto* prior = existing.data ? std::find(existing.data, end, product.id) : nullptr;
                if (prior != end) {
                    if (auto* current = NativeShopProduct(model, static_cast<int>(prior - existing.data))) {
                        SetFitShopStock(*current, unlocked);
                        current->price = price;
                        continue;
                    }
                }
                const auto& outfit = importedOutfits[i];
                const auto* player = player_roster::characters[outfit.player].menu;
                const auto& family = importedEffects[i].OutfitLabel(outfit);
                const auto text = (family.empty() ? CustomLabel(outfit) : family) +
                    L" (" + std::wstring(player, player + std::strlen(player)) + L")";
                const auto length = static_cast<int>(text.size() + 1);
                product.name = {text.c_str(), length, length};
                shopProducts.emplace(product.id, i);
                const void* entry[] = {&product.id, &product};
                std::uint64_t index{};
                ResolveNamedCall<void(*)(void*, std::uint64_t*, const void**), kNamedAppendShopProductNames>()(
                    static_cast<std::byte*>(model) + 0x88, &index, entry);
                Log("Added FIT to native shop stock\r\n");
            }
        } catch (const std::exception& failure) {
            Log(failure.what());
            Log("\r\n");
        }
    }
    ResolveNamedCall<void(*)(void*, int), kNamedReserveShopProductNames>()(productNames, count);
}

bool ShopCanAffordProduct(void* model, int row) {
    const auto* product = NativeShopProduct(model, row);
    if (product && shopProducts.count(product->id)) {
        return product->remaining > 0 && ShopBalance(CurrentShop()) >= product->price;
    }
    return ResolveNamedCall<bool(*)(void*, int), kNamedCheckShopProductStock>()(model, row);
}

GameArray<wchar_t>* FormatShopBuyConfirmation(void* textManager, GameArray<wchar_t>* output,
                                             const std::uint64_t* shop, const std::uint64_t* productId,
                                             int quantity, int total) {
    if (productId && shopProducts.count(*productId)) {
        // The native formatter receives the address of the row's product ID.
        // FITs have a display name in the row but no native sale-item text record.
        const auto* product = reinterpret_cast<const ShopProduct*>(
            reinterpret_cast<const std::byte*>(productId) - offsetof(ShopProduct, id));
        if (product->name.data && product->name.count > 1) {
            try {
                const auto* unit = shop && IsCompanionCardShop(*shop) ?
                    (total == 1 ? L" Companion Card?" : L" Companion Cards?") : L" gil?";
                const auto message = L"Buy " + std::wstring(product->name.data, product->name.count - 1)
                    + L" for " + std::to_wstring(total) + unit;
                const auto length = static_cast<int>(message.size() + 1);
                const GameArray<wchar_t> text{message.c_str(), length, length};
                return ResolveNamedCall<GameArray<wchar_t>*(*)(GameArray<wchar_t>*, const GameArray<wchar_t>*), kNamedInitializeGameString>()(output, &text);
            } catch (const std::exception& failure) {
                Log(failure.what());
                Log("\r\n");
            }
        }
    }
    return ResolveNamedCall<GameArray<wchar_t>*(*)(void*, GameArray<wchar_t>*, const std::uint64_t*,
        const std::uint64_t*, int, int), kNamedFormatShopBuyConfirmation>()(textManager, output, shop, productId, quantity, total);
}

void SortShopProductsForDisplay(void* list, int count) {
    if (auto* model = shopBuild.model) {
        const auto rows = Field<GameArray<std::uint64_t>>(model, 0x78);
        auto* keys = const_cast<std::uint64_t*>(rows.data);
        int firstSoldOut = 0;
        for (int row = 0; row < rows.count; ++row) {
            const auto* product = NativeShopProduct(model, row);
            if (!product || (product->limitedStock && product->remaining == 0)) {
                continue;
            }
            if (firstSoldOut != row && shopProducts.count(product->id)) {
                std::rotate(keys + firstSoldOut, keys + row, keys + row + 1);
                ++firstSoldOut;
            } else if (firstSoldOut == row) {
                ++firstSoldOut;
            }
        }
    }
    ResolveNamedCall<void(*)(void*, int), kNamedSetItemCount>()(list, count);
}

std::uint8_t ShopProductIcon(void* context, std::uint64_t shop, const ShopProduct* product) {
    // Shop icons are selected using the shop's currency classification.
    // Use the Companion Card classification for artwork only.
    if (shopProducts.count(product->id)) {
        shop = CostumeSpec("COSTT_SPITEM_CLOUD");
    }
    return ResolveNamedCall<std::uint8_t(*)(void*, std::uint64_t, const ShopProduct*), kNamedGetShopProductIcon>()(context, shop, product);
}

void SetFitShopPortrait(void* panel, std::size_t outfitIndex);
void SetShopBillboardPath(void* billboard, std::uint64_t asset);

struct ShopPortraitSelection {
    std::uint64_t billboard = 0;
    std::uint64_t lastVanillaProduct = 0;
    std::unordered_map<std::uint64_t, std::uint64_t> vanillaPaths;
    bool overriding = false;
};

void RenderShopProductDetails(void* state, std::uint8_t mode, const ShopProduct* product, bool buying) {
    static thread_local ShopPortraitSelection selection;
    const auto outfit = product ? shopProducts.find(product->id) : shopProducts.end();
    const auto weakObject = ResolveResolveWeakObject();
    auto* panel = static_cast<std::byte*>(weakObject(static_cast<std::byte*>(state) + 0x18));
    auto* billboard = panel ? FindWidget(panel, "Billboard_Item") : nullptr;
    if (billboard) {
        if (weakObject(&selection.billboard) != billboard) {
            selection = {};
            ResolveSetWeakObject()(&selection.billboard, billboard);
        }
        if (outfit != shopProducts.end()) {
            if (!selection.overriding && selection.lastVanillaProduct) {
                // Read the settled native image before the FIT changes the brush.
                const auto asset = Field<std::uint64_t>(billboard, 0x108);
                if (asset) selection.vanillaPaths[selection.lastVanillaProduct] = asset;
            }
            selection.overriding = true;
        } else {
            if (selection.overriding) {
                // The native panel can reuse its previous item-art selection.
                // Restore that path before the native detail update runs.
                const auto saved = product ? selection.vanillaPaths.find(product->id) :
                    selection.vanillaPaths.end();
                SetShopBillboardPath(billboard, saved == selection.vanillaPaths.end() ? 0 : saved->second);
                if (saved != selection.vanillaPaths.end()) {
                    SetVisibility(billboard, kHitTestInvisible);
                }
                selection.overriding = false;
            }
            selection.lastVanillaProduct = product ? product->id : 0;
        }
    }
    ResolveNamedCall<void(*)(void*, std::uint8_t, const ShopProduct*, bool), kNamedShowShopProductDetails>()(state, mode, product, buying);
    if (panel && outfit != shopProducts.end()) {
        SetText(weakObject(panel + 0x428), product->name);
        const auto& description = importedEffects[outfit->second].description;
        const int length = static_cast<int>(description.size() + 1);
        SetText(weakObject(panel + 0x4F8), description.empty() ? GameText(L"Unlocks this FIT in Materia & Equipment.") :
            GameArray<wchar_t>{description.c_str(), length, length});
        SetFitShopPortrait(panel, outfit->second);
    }
}

int SetShopPurchaseQuantity(void* model, int row, int quantity, int direction, bool maximum) {
    const auto* product = NativeShopProduct(model, row);
    if (product && shopProducts.count(product->id)) {
        return product->remaining > 0 && ShopBalance(CurrentShop()) >= product->price ? 1 : 0;
    }
    return ResolveNamedCall<int(*)(void*, int, int, int, bool), kNamedSetShopPurchaseQuantity>()(model, row, quantity, direction, maximum);
}

void CommitShopPurchase(void* model, int row, int quantity) {
    auto* product = NativeShopProduct(model, row);
    const auto outfit = product ? shopProducts.find(product->id) : shopProducts.end();
    if (outfit == shopProducts.end()) {
        ResolveNamedCall<void(*)(void*, int, int), kNamedCommitShopPurchase>()(model, row, quantity);
        return;
    }
    const auto shop = CurrentShop();
    try {
        const int price = ShopOfferPrice(outfit->second, shop);
        if (quantity == 1 && product->remaining == 1 && price > 0 && price == product->price &&
            !IsCustomOutfitUnlocked(outfit->second) &&
            fits_shop::Purchase(outfitPurchaseKeys[outfit->second],
                [shop](int amount) { return PayShopCurrency(shop, amount); }, price)) {
            SetFitShopStock(*product, true);
            if (auto* list = ResolveResolveWeakObject()(static_cast<std::byte*>(model) + 0x14)) {
                ResolveNamedCall<void(*)(void*), kNamedRefreshItems>()(list);
            }
            Log("Purchased a FIT from native shop stock\r\n");
        }
    } catch (const std::exception& failure) {
        Log(failure.what());
        Log("\r\n");
    }
}

std::wstring_view NativeSaveName(void* work, std::size_t offset) {
    auto* manager = Field<void*>(work, 0x60);
    auto* names = manager ? Field<void*>(manager, 0x100) : nullptr;
    if (!names) {
        return {};
    }
    const auto name = Field<GameArray<wchar_t>>(names, offset);
    if (!name.data || name.count < 2 || name.count > 260 || name.count > name.capacity ||
        name.data[name.count - 1] != L'\0') {
        return {};
    }
    return {name.data, static_cast<std::size_t>(name.count - 1)};
}

bool CanWearLook(std::uint8_t player, const OutfitChoice& choice, bool appearance) {
    if (player >= kPlayerCount) return false;
    if (choice.custom) {
        const auto i = choice.custom - 1;
        return i < importedOutfits.size() && i < importedEffects.size() &&
            importedOutfits[i].player == player && !importedEffects[i].hidden &&
            ((appearance && UnlockAppearances()) || IsCustomOutfitUnlocked(i));
    }
    if (!choice.spec) return true; // Match Equipped Outfit
    const auto* costume = FindCostume(choice.spec);
    return costume && costume->player == player && IsVanillaOutfitUnlocked(*costume);
}

std::string StockLookKey(const CostumeLabel& costume) {
    return fits_shop::OutfitKey(std::string("stock-outfit:") + costume.spec);
}

fits_shop::OutfitSkins OutfitLookKeys() {
    fits_shop::OutfitSkins keys{};
    for (std::size_t i=0; i<wardrobe.looks.size(); ++i) {
        const auto& look = wardrobe.looks[i];
        if (look.custom && look.custom <= outfitPurchaseKeys.size()) keys[i] = outfitPurchaseKeys[look.custom-1];
        else if (look.spec) {
            if (const auto* costume = FindCostume(look.spec)) keys[i] = StockLookKey(*costume);
        }
    }
    return keys;
}

void RestoreOutfitLooks(const fits_shop::OutfitSkins& keys) {
    for (std::size_t player=0; player<keys.size(); ++player) {
        if (keys[player].empty()) continue;
        auto& look = wardrobe.looks[player];
        const auto it = std::find(outfitPurchaseKeys.begin(), outfitPurchaseKeys.end(), keys[player]);
        if (it != outfitPurchaseKeys.end()) {
            const auto i = static_cast<std::size_t>(it - outfitPurchaseKeys.begin());
            if (i >= importedOutfits.size() || importedOutfits[i].player != player) continue;
            look = {0, 0, i+1, {}};
            lstrcpynW(look.label, CustomLabel(importedOutfits[i]).c_str(), ARRAYSIZE(look.label));
        } else {
            for (const auto& costume : kCostumeLabels) {
                if (costume.player != player || keys[player] != StockLookKey(costume)) continue;
                look = {CostumeSpec(costume.spec), -1, 0, {}};
                lstrcpynW(look.label, costume.text.data, ARRAYSIZE(look.label));
                break;
            }
        }
        validateLoadedLook[player] = look.Selected();
    }
}

void ResetLoadedOutfits() {
    wardrobe = {};
    restoredFits = {};
    validateLoadedLook.fill(false);
    ++fitMateriaGeneration;
    std::fill(std::begin(customOutfits), std::end(customOutfits), OutfitChoice{});
    std::fill(std::begin(pendingOutfits), std::end(pendingOutfits), OutfitChoice{});
    fieldOutfitRebuildPending.fill(false);
    boothOutfitRebuildPending.fill(false);
    equippedWeaponSkins = {};
    equippedWeaponItems = {};
    weapon_appearance::savedSkills.clear();
    weapon_appearance::validateLoadedWeapon.fill(true);
}

void SaveWithShopOwnership(void* work) {
    const auto original = ResolveWriteSave();
    const auto operation = Field<std::uint8_t>(work, 0x68);
    std::set<std::string> equipped;
    if ((operation == 1 || operation == 5) && Field<int>(work, 0x6C) == 0) {
        const auto data = Field<GameArray<std::byte>>(work, 0x80);
        try {
            // The native writer passes the string at +0x140 to the save service.
            for (std::size_t player = 0; player < restoredFits.size(); ++player) {
                const auto& outfit = restoredFits[player].ForSave(customOutfits[player]);
                if (outfit.custom && outfit.custom <= outfitPurchaseKeys.size()) {
                    equipped.insert(outfitPurchaseKeys[outfit.custom - 1]);
                } else if (outfit.variant < 0) {
                    if (const auto* infantry = FindInfantryOutfit(outfit.spec)) {
                        equipped.insert(InfantryHelmetSaveKey(*infantry));
                    }
                }
            }
            if (data.data && data.count > 0 && data.count <= data.capacity) {
                auto items = equippedWeaponItems;
                fits_shop::WeaponLoadouts skills;
                weapon_appearance::ExtractInventory(const_cast<std::byte*>(data.data), data.count, items, skills);
                fits_shop::Save(data.data, data.count, NativeSaveName(work, 0x140), equipped,
                                equippedWeaponSkins, items, skills, OutfitLookKeys());
            }
        } catch (const std::exception& failure) {
            Log(failure.what());
            Log("\r\n");
        }
    }
    original(work);
}

void LoadWithShopOwnership(void* work) {
    ResolveReadSave()(work);
    if (Field<std::uint8_t>(work, 0x68) != 2) {
        return;
    }
    const auto data = Field<GameArray<std::byte>>(work, 0x70);
    if (!data.data || data.count <= 0 || data.count > data.capacity) return;
    ResetLoadedOutfits();
    try {
        // The native reader copies the string at +0x130 for the same service.
        if (legacyRuntime) RegisterMountedOutfits104();
        fits_shop::OutfitSkins looks{};
        const auto equipped = fits_shop::Load(data.data, data.count, NativeSaveName(work, 0x130),
            equippedWeaponSkins, equippedWeaponItems, &weapon_appearance::savedSkills, &looks);
        RestoreOutfitLooks(looks);
        weapon_appearance::PopulateInventory(const_cast<std::byte*>(data.data), data.count);
        std::size_t restoredCount = 0;
        for (std::size_t i = 0; i < outfitPurchaseKeys.size(); ++i) {
            if (!equipped.count(outfitPurchaseKeys[i])) continue;
            auto restored = i;
            const auto family = importedEffects[i].familyBase;
            if (importedEffects[i].hidden && family) {
                const auto chosen = std::find_if(importedEffects.begin() + *family, importedEffects.end(),
                    [&](const auto& effects) {
                        return effects.familyBase == family && effects.familyDefault && !effects.hidden;
                    });
                if (chosen != importedEffects.end()) {
                    restored = static_cast<std::size_t>(chosen - importedEffects.begin());
                }
            }
            const auto& outfit = importedOutfits[restored];
            if (outfit.player < kPlayerCount && !importedEffects[restored].hidden) {
                const bool gear = importedEffects[restored].equippable;
                if (!gear && wardrobe.looks[outfit.player].Selected()) {
                    ++restoredCount;
                    continue;
                }
                auto& choice = gear ? restoredFits[outfit.player].pending : wardrobe.looks[outfit.player];
                if (!gear) validateLoadedLook[outfit.player] = true;
                choice = {0, 0, restored + 1, {}};
                ++restoredCount;
                lstrcpynW(choice.label, CustomLabel(outfit).c_str(), ARRAYSIZE(choice.label));
            }
        }
        for (const auto& infantry : kInfantryOutfits) {
            if (!equipped.count(InfantryHelmetSaveKey(infantry))) continue;
            const auto spec = CostumeSpec(infantry.helmet);
            const auto* costume = FindCostume(spec);
            if (!costume || costume->player != infantry.player) continue;
            auto& choice = restoredFits[infantry.player].pending;
            choice = {spec, -1, 0, {}};
            ++restoredCount;
            lstrcpynW(choice.label, costume->text.data, ARRAYSIZE(choice.label));
        }
        if (restoredCount < equipped.size()) {
            Log("Saved FIT unavailable or locked. Keeping the game's outfit for affected characters.\r\n");
        }
    } catch (const std::exception& failure) {
        Log(failure.what());
        Log("\r\n");
    }
}

void OpenNewGameOptions(void* menu) {
    // The title menu's New Game action starts a fresh playthrough.
    // Loading an existing save restores its own ownership afterward.
    fits_shop::Reset();
    ResetLoadedOutfits();
    ResolveNamedCall<void(*)(void*), kNamedOpenNewGameOptions>()(menu);
}

struct PickupArtwork {
    std::uint64_t marker;
    std::wstring nativePath;
    std::size_t outfitIndex;
};

std::vector<PickupArtwork> pickupArtwork;

std::wstring PickupIconName(std::size_t index) {
    const auto name = "retroFITS_Pickup_" + std::to_string(index);
    const auto path = "/Game/Menu/Billboard/Common/" + name + "." + name;
    const auto marker = CostumeSpec(path.c_str());
    if (std::none_of(pickupArtwork.begin(), pickupArtwork.end(),
                     [&](const auto& entry) { return entry.marker == marker; })) {
        pickupArtwork.push_back({marker, std::wstring(path.begin(), path.end()), index});
    }
    return std::wstring(name.begin(), name.end());
}

void NotifyOutfitAcquired(std::size_t index) {
    const auto message = L"Obtained " + CustomLabel(importedOutfits[index]) + L" FIT";
    const int length = static_cast<int>(message.size() + 1);
    const GameArray<wchar_t> text{message.c_str(), length, length};
    const auto iconName = PickupIconName(index);
    const int iconLength = static_cast<int>(iconName.size() + 1);
    const GameArray<wchar_t> icon{iconName.c_str(), iconLength, iconLength};
    ResolveNamedCall<void(*)(const GameArray<wchar_t>*, std::uint8_t, const GameArray<wchar_t>*,
               std::uint64_t, bool), kNamedShowPickupNotice>()(&icon, 1, &text, 0, false);
}

void CommitChestWithOutfitNotification(void* manager, std::uint64_t placement) {
    std::vector<std::pair<std::size_t, ChestSource>> newlyEligible;
    for (std::size_t i = 0; i < importedEffects.size(); ++i) {
        const auto& acquisition = importedEffects[i].acquisition;
        for (const auto& source : acquisition.chests) {
            const auto names = ChestSourceNames(source);
            if (names.placement == placement && !IsCustomOutfitUnlocked(i)) {
                newlyEligible.emplace_back(i, names);
                break;
            }
        }
    }

    // This exact call site follows the game's item grant for an opened chest.
    ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedCommitChest>()(manager, placement);
    for (const auto& [index, chest] : newlyEligible) {
        if (!IsChestOpened(chest)) {
            continue;
        }
        NotifyOutfitAcquired(index);
    }
}

void CommitQuestWithOutfitNotification(void* manager, std::uint64_t quest) {
    std::vector<std::size_t> lockedOutfits;
    for (std::size_t index = 0; index < importedEffects.size(); ++index) {
        if (!importedEffects[index].acquisition.quests.empty() && !IsCustomOutfitUnlocked(index)) {
            lockedOutfits.push_back(index);
        }
    }

    // The quest update grants native rewards before this call commits the clear flags.
    ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedCommitQuest>()(manager, quest);
    for (const auto index : lockedOutfits) {
        if (IsCustomOutfitUnlocked(index)) {
            NotifyOutfitAcquired(index);
        }
    }
}

const outfit_effects::Effects* OutfitEffects(const OutfitChoice& choice);

using outfit_effects::SortMode;

#include "FrameworkPreferences.inl"
#include "FrameworkSettings.inl"

// Share the same durable character and family identity as progression, but
// keep menu preferences independent of equipment and save-slot data.
const std::string& OutfitProgressionKey(const OutfitChoice& choice);
constexpr wchar_t favoriteSection[] = L"OutfitFavorites";

std::wstring FavoriteKey(const OutfitChoice& choice) {
    if (!choice.Selected()) return {};
    if (!choice.custom) {
        const auto* costume = FindCostume(choice.spec);
        if (!costume || costume->isDefault) return {};
    }
    const auto id = OutfitProgressionKey(choice);
    return {id.begin(), id.end()};
}

std::unordered_map<std::wstring, bool> outfitFavorites;

bool OutfitFavorite(const std::wstring& key) {
    if (key.empty()) return false;
    const auto [item, inserted] = outfitFavorites.try_emplace(key, false);
    if (inserted) {
        const auto path = modular_outfit::SettingsPath();
        item->second = !path.empty() && GetPrivateProfileIntW(favoriteSection, key.c_str(), 0, path.c_str()) != 0;
    }
    return item->second;
}

outfit_effects::MenuOrder OutfitOrder(const OutfitChoice& choice, void* textWidget,
                                      const outfit_effects::FamilyRow* group = nullptr) {
    const auto* effects = OutfitEffects(choice);
    const auto* costume = choice.custom ? nullptr : FindCostume(choice.spec);
    const auto* label = group && !group->Label().empty() ? group->Label().c_str() : choice.label;
    // The native $costume_change keys need the menu's localization context.
    outfit_effects::MenuOrder key{effects ? effects->rarity : std::nullopt, ResolveGameText(label, textWidget),
                                  costume && costume->isDefault, OutfitFavorite(FavoriteKey(choice))};
    if (choice.custom && OutfitSortMode() == SortMode::Dresscode && (!group || !group->dresscodeLabel.empty()))
        key.UseDresscode(importedOutfits, choice.custom - 1, group);
    return key;
}

// Resolve game text once per row. Keep choices, families, and item IDs together
// when ordering the picker, its submenus, and the native changing room.
template<class Row, class Order>
void SortOutfitRows(std::vector<Row>& rows, Order order) {
    struct Entry {
        outfit_effects::MenuOrder key;
        Row row;
    };
    std::vector<Entry> entries;
    entries.reserve(rows.size());
    for (auto& row : rows) entries.push_back({order(row), std::move(row)});
    // The star is still shown and editable when favorites no longer sort first.
    if (!FavoritesFirst()) for (auto& entry : entries) entry.key.favorite = false;
    std::stable_sort(entries.begin(), entries.end(),
        [mode = OutfitSortMode()](const auto& a, const auto& b) { return a.key.Before(b.key, mode); });
    rows.clear();
    for (auto& entry : entries) rows.push_back(std::move(entry.row));
}

void SortOutfitChoices(OutfitDialog& options, void* textWidget) {
    SortOutfitRows(options.choices, [textWidget](const auto& choice) { return OutfitOrder(choice, textWidget); });
}

OutfitDialog VanillaOutfitOptions(std::uint8_t player) {
    OutfitDialog options{};
    options.player = player;
    if (options.player >= kPlayerCount) {
        return options;
    }
    const auto* current = options.player == 0 ? FindCostume(EquippedSpec(0)) : nullptr;
    const bool flashback = current && current->unlock == OutfitRequirement::Flashback;
    for (const auto& costume : kCostumeLabels) {
        if (costume.player != options.player) continue;
        if (costume.unlock == OutfitRequirement::Flashback) {
            if (&costume != current) continue;
        } else if ((flashback && costume.isDefault) || !IsVanillaOutfitUnlocked(costume)) continue;
        const auto spec = CostumeSpec(costume.spec);
        if (SharedInfantrySpec(spec) != spec) continue;
        int variant = 0;
        if (costume.unlock == OutfitRequirement::Flashback) {
            variant = ResolveNamedCall<int(*)(std::uint8_t), kNamedGetCostumeVariant>()(options.player);
        } else if (!player_roster::IsGuest(options.player)) {
            variant = ResolveNamedCall<int(*)(std::uint8_t, std::uint64_t), kNamedFindCostumeVariant>()(options.player, spec);
        }
        if (variant || costume.isDefault) {
            const auto* label = options.player == 0 && costume.isDefault && CloudFitSpec(spec) == CostumeSpec(kCloudFlashback)
                ? kFirstClass : costume.text.data;
            AddOutfit(options, spec, variant, label);
        } else if (costume.useModelFallback) {
            AddOutfit(options, spec, -1, costume.text.data);
        }
    }
    return options;
}

OutfitDialog GetOutfitOptions(void* window, bool appearance = false) {
    if (legacyRuntime) RegisterMountedOutfits104();
    auto options = VanillaOutfitOptions(SelectedPlayer(window));
    if (options.player >= kPlayerCount) return options;
    for (std::size_t i = 0; i < importedOutfits.size(); ++i) {
        if (!importedEffects[i].hidden && importedOutfits[i].player == options.player &&
            (appearance || importedEffects[i].equippable) &&
            ((appearance && UnlockAppearances()) || IsCustomOutfitUnlocked(i))) {
            AddOutfit(options, 0, 0, CustomLabel(importedOutfits[i]).c_str(), i + 1);
        }
    }
    return options;
}

bool IsEquippedOutfit(void* window, std::uint8_t player, const OutfitChoice& choice) {
    const auto& active = customOutfits[player];
    if (UsesModelOverride(active) || UsesModelOverride(choice)) {
        return UsesModelOverride(active) && UsesModelOverride(choice) &&
            active.custom == choice.custom && active.spec == choice.spec;
    }
    const auto* pending = PendingOutfit(window, player);
    return choice.spec == (pending ? pending->spec : EquippedSpec(player));
}

bool UpdateOutfitEffectsPanel(void* window, int index);
void UpdateOutfitListModifierPrompt(void* window);
void UpdateOutfitHints();
enum class InfoPanel { Equipment, ChangingBooth };
void TickOutfitInfoScroll(FitInfoScroll& info, InfoPanel panel);
void DeletePanelChild(void* widget);
void TickPickerNames(void* window);
void ClearPickerNames();

void KeepOutfitPanelVisible() {
    auto* window = ResolveResolveWeakObject()(&outfitList.window);
    if (!outfitList.names.empty()) TickPickerNames(window);
    if (!window) outfitList.streaming.Release();
    if (window && outfitList.highlighted >= 0) {
        TickOutfitInfoScroll(outfitList, InfoPanel::Equipment);
        if (Field<std::uint8_t>(window, 0x590) != 0x23) return;
        UpdateOutfitListModifierPrompt(window);
        UpdateOutfitHints();
        if (auto* panel = Field<void*>(window, 0x558)) {
            // AccessorySelect_In can overwrite the stock details visibility and opacity.
            const auto visibility = outfitList.infoScroll ? kChildrenHitTestVisible : kHitTestInvisible;
            if (ResolveNamedCall<std::uint8_t(*)(void*), kNamedGetWidgetVisibility>()(panel) != visibility) {
                SetVisibility(panel, visibility);
            }
            if (Field<float>(panel, 0xC4) != 1.0f) {
                ResolveNamedCall<void(*)(void*, float), kNamedSetRenderOpacity>()(panel, 1.0f);
            }
        }
    }
}

std::array<int, std::size(outfit_effects::stats)> PreviewFitStatDeltas(
    std::uint8_t player, const OutfitChoice& choice, std::array<int, 2>* resourceBase = nullptr);
OutfitChoice ActiveFit(std::uint8_t player);

void* FitPlayerManager() {
    const auto mode = Binding::playerGameMode;
    if (*At<int*>(mode) != 0xE) return nullptr;
    auto* gameState = *At<void**>(Binding::playerGameState);
    auto* manager = gameState ? Field<void*>(gameState, 0x490) : nullptr;
    return manager && Field<void*>(manager, 0x58) ? manager : nullptr;
}

std::byte* FitPreviewPlayerState(std::uint8_t player) {
    auto* manager = FitPlayerManager();
    if (player >= kPlayerCount || !manager) return nullptr;
    auto* state = static_cast<std::byte*>(manager) + 0x88 + player * 0x8BA0;
    return Field<void*>(state, 0x58) && Field<std::uint8_t>(state, 0xC) == player ? state : nullptr;
}

void RenderOutfitComparison(void* window, const outfit_effects::Effects* effects,
                            const decltype(highlightedStatDeltas)& deltas,
                            const std::array<int, 2>& resourceBase, bool hasResourceBase) {
    const bool legacy = legacyRuntime;
    static std::array<int, 2> displayedResourceDeltas{};
    std::array<int, 2> resourceDeltas{};
    std::array<int, 2> resourceTotals{};
    if (hasResourceBase) {
        for (std::size_t i = 0; i < resourceDeltas.size(); ++i) {
            const auto current = resourceBase[i];
            resourceTotals[i] = ProjectedStat(static_cast<long long>(current) + deltas[10 + i], 0);
            resourceDeltas[i] = resourceTotals[i] - current;
        }
    }
    if (highlightedEffects == effects && highlightedStatDeltas == deltas &&
        displayedResourceDeltas == resourceDeltas) {
        return;
    }
    const auto previousResourceDeltas = displayedResourceDeltas;
    highlightedEffects = effects;
    highlightedStatDeltas = deltas;
    showingFitComparison = effects || deltas != decltype(highlightedStatDeltas){};
    if (auto* status = Field<void*>(window, 0x4F0)) {
        if (auto* list = Field<void*>(status, 0x400)) {
            ResolveNamedCall<void(*)(void*), kNamedRefreshItems>()(list);
        }
        const char* const widgets[] = {"Txt_Hp_Difference", "Txt_Mp_Difference"};
        const char* const totals[] = {"Txt_Hp_Total", "Txt_Mp_Total"};
        for (std::size_t i = 0; i < std::size(widgets); ++i) {
            const auto delta = resourceDeltas[i];
            if (!delta && !previousResourceDeltas[i]) continue;
            if (auto* total = hasResourceBase ? FindWidget(status, totals[i]) : nullptr) {
                const auto text = std::to_wstring(resourceTotals[i]);
                const auto count = static_cast<int>(text.size() + 1);
                (legacy ? SetPickerText104 : SetText)(total, {text.c_str(), count, count});
            }
            if (auto* label = FindWidget(status, widgets[i])) {
                const auto text = delta ? (delta > 0 ? L"<color=cyan>(+" : L"<color=red>(") +
                    std::to_wstring(delta) + L")</color>" : std::wstring{};
                const auto count = static_cast<int>(text.size() + 1);
                (legacy ? SetPickerText104 : SetText)(label, {text.c_str(), count, count});
                SetVisibility(label, delta ? kHitTestInvisible : kCollapsed);
            }
            displayedResourceDeltas[i] = delta;
        }
    }
}

void SetOutfitComparison(void* window, const outfit_effects::Effects* effects,
                         const OutfitChoice* choice) {
    const auto player = SelectedPlayer(window);
    const auto worn = effects && !choice && player < kPlayerCount ? ActiveFit(player) : OutfitChoice{};
    const bool legacy = legacyRuntime;
    static std::array<int, 2> previewBase{};
    auto* base = legacy ? &previewBase : nullptr;
    const auto deltas = choice ? PreviewFitStatDeltas(player, *choice, base) :
        effects ? PreviewFitStatDeltas(player, worn) : decltype(highlightedStatDeltas){};
    if (effects && deltas == decltype(deltas){} &&
        std::none_of(effects->modifiers.begin(), effects->modifiers.end(),
                               [](const auto& stat) { return stat.percent; })) {
        effects = nullptr;
    }
    if (legacy) {
        RenderOutfitComparison(window, effects, deltas, previewBase, previewBase[0] > 0);
        if (!choice && !effects) previewBase = {};
        return;
    }
    auto* state = FitPreviewPlayerState(player);
    const std::array<int, 2> resourceBase = state
        ? std::array{Field<int>(state, 0x94), Field<int>(state, 0x98)} : std::array<int, 2>{};
    RenderOutfitComparison(window, effects, deltas, resourceBase, state != nullptr);
}

void SetOutfitListOptions(void* window, OutfitDialog options) {
    modular_outfit::CancelChoice();
    modular_outfit::EndPreview();
    struct Row {
        OutfitChoice choice;
        outfit_effects::FamilyRow family;
    };
    std::vector<Row> rows;
    std::vector<std::size_t> candidates;
    for (const auto& choice : options.choices) {
        if (choice.custom) {
            candidates.push_back(choice.custom - 1);
        } else {
            rows.push_back({choice, {}});
            if (FindInfantryOutfit(choice.spec) ||
                (modular_outfit::IsChoice(choice) && modular_outfit::Available()))
                rows.back().family.family = choice.label;
        }
    }
    for (auto& group : outfit_effects::GroupVariants(importedOutfits, importedEffects, candidates, CustomLabel)) {
        const auto index = group.variants.front();
        OutfitChoice choice{0, 0, index + 1, {}};
        const auto name = CustomLabel(importedOutfits[index]);
        lstrcpynW(choice.label, name.c_str(), ARRAYSIZE(choice.label));
        // Modular outfits need a submenu even when only one base is available.
        if (group.family.empty() && (modular_outfit::IsChoice(choice) || modular_outfit::CanDiscover(choice)) &&
            modular_outfit::Available()) group.family = name;
        rows.push_back({choice, std::move(group)});
    }
    SortOutfitRows(rows, [title = Field<void*>(window, 0x520)](const Row& row) {
        return OutfitOrder(row.choice, title, &row.family);
    });
    outfitList.families.clear();
    outfitList.rootChoices.clear();
    outfitList.openFamily = -1;
    outfitList.modularFit = {};
    options.choices.clear();
    for (auto& row : rows) {
        options.choices.push_back(row.choice);
        outfitList.families.push_back(std::move(row.family));
    }
    if (options.player >= kPlayerCount) {
        outfitList.options = std::move(options);
        return;
    }
    // Keep synthetic actions outside the catalog so they cannot enter a
    // variant family, the equipment state, or an ownership record.
    OutfitChoice action{};
    lstrcpynW(action.label, outfitList.appearance ? kMatchOutfit : kOutfitAppearance, ARRAYSIZE(action.label));
    if (outfitList.appearance) {
        options.choices.insert(options.choices.begin(), action);
        outfitList.families.insert(outfitList.families.begin(), outfit_effects::FamilyRow{});
    } else {
        options.choices.push_back(action);
        outfitList.families.emplace_back();
    }
    outfitList.options = std::move(options);
}

const outfit_effects::FamilyRow* PickerFamily(int index) {
    if (outfitList.openFamily >= 0 || index < 0 ||
        static_cast<std::size_t>(index) >= outfitList.families.size() ||
        outfitList.families[index].family.empty()) {
        return nullptr;
    }
    return &outfitList.families[index];
}

// A standalone outfit can show its mod name without becoming a submenu.
const wchar_t* PickerRowLabel(int index) {
    if (outfitList.openFamily >= 0 || static_cast<std::size_t>(index) >= outfitList.families.size())
        return nullptr;
    const auto& label = outfitList.families[index].Label();
    return label.empty() ? nullptr : label.c_str();
}

GameArray<wchar_t> PickerOutfitText(int index) {
    if (const auto* label = PickerRowLabel(index)) {
        const int size = lstrlenW(label) + 1;
        return {label, size, size};
    }
    return OutfitText(outfitList.options.choices[index]);
}

bool IsEquippedPickerRow(void* window, int index) {
    const auto player = outfitList.options.player;
    const auto& choice = outfitList.options.choices[index];
    if (outfitList.appearance) {
        const auto& look = wardrobe.looks[player];
        if (const auto* family = PickerFamily(index)) {
            if (family->variants.empty()) return !look.custom && SharedInfantrySpec(look.spec) == choice.spec;
            return std::any_of(family->variants.begin(), family->variants.end(),
                [&](std::size_t variant) { return look.custom == variant+1; });
        }
        return look.Same(choice);
    }
    if (!choice.Selected()) return false;
    if (const auto* family = PickerFamily(index)) {
        if (family->variants.empty()) {
            const auto& active = customOutfits[player];
            if (active.custom) return false;
            const auto* pending = PendingOutfit(window, player);
            const auto spec = UsesModelOverride(active) ? active.spec :
                pending ? pending->spec : EquippedSpec(player);
            return SharedInfantrySpec(spec) == outfitList.options.choices[index].spec;
        }
        return std::any_of(family->variants.begin(), family->variants.end(), [&](auto variant) {
            return IsEquippedOutfit(window, player, OutfitChoice{0, 0, variant + 1, {}});
        });
    }
    return IsEquippedOutfit(window, player, outfitList.options.choices[index]);
}

const OutfitChoice& PickerPreviewChoice(void* window, int index) {
    // Back restores the original family list. Preview its latest confirmed
    // variant without replacing the base choice used to build the submenu.
    if (outfitList.appearance && PickerFamily(index) && IsEquippedPickerRow(window, index)) {
        return wardrobe.looks[outfitList.options.player];
    }
    return outfitList.options.choices[index];
}

void SelectEquipmentPickerRow(void* window, int index);

void RefreshOutfitList(void* window, void* list, int selected = -1) {
    const auto& options = outfitList.options;
    const auto count = static_cast<int>(options.choices.size());
    if (selected < 0) {
        selected = 0;
        for (int i = 0; i < count; ++i) {
            if (IsEquippedPickerRow(window, i)) {
                selected = i;
                break;
            }
        }
    }
    const auto settingsCount = modular_outfit::OptionCount();
    const int setting = outfitList.modularChoiceRow;
    const int rows = setting >= 0 ? modular_outfit::ChoiceCount(setting) : count + settingsCount;
    outfitList.refreshing = true;
    ClearPickerNames();
    outfitList.highlight.Clear();
    ResolveNamedCall<void(*)(void*, int), kNamedSetItemCount>()(list, rows);
    ResolveNamedCall<void(*)(void*), kNamedRefreshItems>()(list);
    ResolveNamedCall<void(*)(void*, float, bool), kNamedSetPickerScrollOffset>()(list, 0.0f, false);
    FocusListRow(list, selected);
    outfitList.refreshing = false;
    SelectEquipmentPickerRow(window, selected);
}

bool CanReorderOutfits() {
    return !outfitList.refreshing && outfitList.openFamily < 0 && outfitList.modularChoiceRow < 0 &&
        outfitList.highlight.selected >= 0 &&
        static_cast<std::size_t>(outfitList.highlight.selected) < outfitList.options.choices.size();
}

void ReorderOutfits(void* window) {
    auto* list = EquipmentPickerList(window);
    if (!list) return;
    const auto selection = outfitList.options.choices[outfitList.highlight.selected];
    SetOutfitListOptions(window, GetOutfitOptions(window, outfitList.appearance));
    const auto& choices = outfitList.options.choices;
    const auto found = std::find_if(choices.begin(), choices.end(),
        [&](const auto& choice) { return choice.Same(selection); });
    outfitList.highlighted = -1;
    RefreshOutfitList(window, list, found == choices.end() ? -1 : static_cast<int>(found - choices.begin()));
}

void ToggleOutfitSort() {
    FitsOptions before{};
    if (!ReadFitsPreferences(&before) ||
        !CommitFitsPreferences(before, {int(NextSort(OutfitSortMode())), before.favoritesFirst}))
        Log("Could not save outfit sort preference\r\n");
}

bool ToggleOutfitFavorite(const OutfitChoice& choice) {
    const auto key = FavoriteKey(choice);
    if (key.empty()) return false;
    const bool favorite = !OutfitFavorite(key);
    outfitFavorites[key] = favorite;
    const auto path = modular_outfit::SettingsPath();
    if (path.empty() || !WritePrivateProfileStringW(favoriteSection, key.c_str(),
            favorite ? L"1" : nullptr, path.c_str())) {
        Log("Could not save outfit favorite\r\n");
    }
    return true;
}

// The menu footer is a separate UMG window. Its EndTextBlock handles input
// changes, remapped button glyphs, and the localized navigation instructions.
std::wstring_view FooterText(void* label, int offset) {
    const auto text = Field<GameArray<wchar_t>>(label, offset);
    if (!text.data || text.count <= 1 || text.count > 4096 || text.data[text.count - 1]) return {};
    return {text.data, static_cast<std::size_t>(text.count - 1)};
}

void SetLabelText(void* label, const std::wstring& text) {
    const auto size = static_cast<int>(text.size() + 1);
    SetText(label, {text.c_str(), size, size});
}

void FindOutfitFooter() {
    int cursor = 0;
    while (const auto object = rebirth_addr::live_find_instance("Foot_C", nullptr, cursor)) {
        auto* label = FindWidget(reinterpret_cast<void*>(object), "Txt_Btn");
        if (!label || !Field<void*>(label, 0x220)) continue;
        auto* text = modular_outfit::FindProperty(Field<void*>(label, 0x10), "Text", "StrProperty");
        const int offset = unreal::Offset(text, sizeof(GameArray<wchar_t>));
        if (offset < 0) continue;
        SetTrackedWeakObject(outfitList.footer, label);
        outfitList.footerTextOffset = offset;
        return;
    }
}

std::wstring OutfitShortcutHints(const OutfitChoice& choice) {
    std::wstring hints = L"<button=triangle>\u00a0Sort by ";
    hints += outfit_effects::sortNames[int(NextSort(OutfitSortMode()))];
    hints += L"  ";
    const auto key = FavoriteKey(choice);
    if (!key.empty()) hints += OutfitFavorite(key)
        ? L"<button=R1>\u00a0Unfavorite  " : L"<button=R1>\u00a0Favorite  ";
    return hints;
}

void UpdateOutfitHints() {
    auto* label = outfitList.footer ? TrackedWeakObject(outfitList.footer) : nullptr;
    if (!label) return;
    const auto current = FooterText(label, outfitList.footerTextOffset);
    // Only replace the equipment-priority command, which doesn't apply to FITS.
    // Rebirth can rebuild the footer after a character or input change.
    if (current != outfitList.displayedHints) {
        if (current.find(L"<button=square>") != 0 || current.find(L"<button=L2>") == current.npos) return;
        outfitList.originalHints = current;
    } else if (!outfitList.hintsDirty) return;
    if (outfitList.originalHints.empty()) return;
    outfitList.hintsDirty = false;
    std::wstring hints;
    if (CanReorderOutfits()) {
        hints = OutfitShortcutHints(outfitList.options.choices[outfitList.highlight.selected]);
    }
    hints.append(outfitList.originalHints, outfitList.originalHints.find(L"<button=L2>"));
    if (hints == current) return;
    outfitList.displayedHints = std::move(hints);
    SetLabelText(label, outfitList.displayedHints);
}

void SwitchOutfitListMode(void* window, bool appearance) {
    auto* picker = Field<void*>(window, 0x540);
    auto* list = picker ? Field<void*>(picker, 0x3D0) : nullptr;
    if (!list) return;
    outfitList.appearance = appearance;
    SetOutfitListOptions(window, GetOutfitOptions(window, appearance));
    outfitList.highlighted = -1;
    SetText(Field<void*>(window, 0x520), appearance ? GameText(kOutfitAppearance) : GameText(kLabel));
    const int last = static_cast<int>(outfitList.options.choices.size()) - 1;
    RefreshOutfitList(window, list, appearance ? -1 : last);
    Log(appearance ? "Outfit Appearance opened\r\n" : "Returned to FITS equipment\r\n");
}

void ReturnToModularSetting(void* window, void* list, int setting) {
    const int row = static_cast<int>(outfitList.options.choices.size()) + setting;
    RefreshOutfitList(window, list, row);
}

void RefreshEquippedOutfitRow(void* window, int index) {
    if (!IsOutfitList(window)) {
        return;
    }
    auto* picker = Field<void*>(window, 0x540);
    if (auto* list = picker ? Field<void*>(picker, 0x3D0) : nullptr) {
        RefreshOutfitList(window, list, index >= 0 ? index : outfitList.highlighted);
    }
}

void PlayEquipmentPickerAnimation(void* window, bool reverse) {
    const auto name = Binding::accessorySelectAnimationName;
    const auto animation = *At<const std::uint64_t*>(name); // AccessorySelect_In
    ResolveNamedCall<void(*)(void*, std::uint64_t, float, int, int, float), kNamedPlayWidgetAnimation>()(
        window, animation, 0.0f, 1, reverse ? 1 : 0, 1.0f);
}

void SetModifierPromptLabel(void* prompt, const GameArray<wchar_t>& label);
void SetBillboardImage(void* billboard, const char* path);

void CloseOutfitList(void* window) {
    const auto close = ResolveNamedCall<void(*)(void*), kNamedCloseEquipmentPicker>();
    if (!IsOutfitList(window)) {
        close(window);
        return;
    }

    outfitList.streaming.Release();
    ClearPickerNames();
    outfitList.highlight.Clear();
    if (auto* label = outfitList.footer ? TrackedWeakObject(outfitList.footer) : nullptr) {
        if (!outfitList.originalHints.empty() &&
            FooterText(label, outfitList.footerTextOffset) == outfitList.displayedHints)
            SetLabelText(label, outfitList.originalHints);
    }
    modular_outfit::CancelChoice();
    modular_outfit::EndPreview();
    SetOutfitComparison(window, nullptr);
    for (auto* handle : {&outfitList.infoScroll, &outfitList.infoScrollPrompt,
                         &outfitList.infoScrollTrack, &outfitList.infoScrollThumb}) {
        if (auto* widget = ResolveResolveWeakObject()(handle)) {
            DeletePanelChild(widget);
        }
    }
    if (auto* panel = Field<void*>(window, 0x558)) {
        SetText(FindWidget(panel, "Txt_Title"), GameText(L"$menu_mainmenu_0010_0009"));
    }
    if (auto* billboard = ResolveResolveWeakObject()(&outfitList.portraitWidget)) {
        if (outfitList.portraitAsset) {
            SetBillboardImage(billboard, nullptr);
        }
        SetWidgetScale(billboard, outfitList.portraitScale);
    }
    PlayEquipmentPickerAnimation(window, true);
    if (auto* picker = Field<void*>(window, 0x540)) {
        if (auto* list = Field<void*>(picker, 0x3D0)) {
            ResolveNamedCall<void(*)(void*, int), kNamedSetItemCount>()(list, 0);
            ResolveNamedCall<void(*)(void*), kNamedRefreshItems>()(list);
        }
    }
    *reinterpret_cast<std::uint8_t*>(static_cast<std::byte*>(window) + 0x590) =
        outfitList.previousState;
    *reinterpret_cast<int*>(static_cast<std::byte*>(window) + 0x7B4) =
        outfitList.previousCategory;
    for (auto it = outfitList.visibility.rbegin(); it != outfitList.visibility.rend(); ++it) {
        auto& change = *it;
        SetVisibility(ResolveResolveWeakObject()(&change.widget), change.value);
    }
    for (auto it = outfitList.opacity.rbegin(); it != outfitList.opacity.rend(); ++it) {
        auto& change = *it;
        if (auto* widget = ResolveResolveWeakObject()(&change.widget)) {
            ResolveNamedCall<void(*)(void*, float), kNamedSetRenderOpacity>()(widget, change.value);
        }
    }
    outfitList = {};
    if (auto* category = Field<void*>(window, 0x538)) {
        if (auto* categories = Field<void*>(category, 0x3D0)) {
            ResolveNamedCall<void(*)(void*), kNamedRefreshItems>()(categories);
            FocusListRow(categories, kOutfits);
            if (auto* row = ResolveNamedCall<void*(*)(void*, int), kNamedGetListRow>()(categories, kOutfits)) {
                SetOutfitName(window, Field<void*>(row, 0x3C8));
            }
        }
    }
    SelectCategory(window, kOutfits);
    modular_outfit::FinalizeFieldWardrobe(SelectedPlayer(window));
    Log("Outfit list closed\r\n");
}

void BackOutfitList(void* window) {
    if (weapon_appearance::IsOpen(window) && weapon_appearance::picker.nested) {
        weapon_appearance::BackFromAppearance(window);
        return;
    }
    if (IsOutfitList(window) && outfitList.openFamily >= 0) {
        auto* picker = Field<void*>(window, 0x540);
        auto* list = picker ? Field<void*>(picker, 0x3D0) : nullptr;
        if (const int setting = outfitList.modularChoiceRow; setting >= 0) {
            modular_outfit::CancelChoice();
            if (list) {
                ReturnToModularSetting(window, list, setting);
                return;
            }
        }
        const auto selected = outfitList.openFamily;
        modular_outfit::EndPreview();
        outfitList.openFamily = -1;
        outfitList.modularFit = {};
        outfitList.options.choices = std::move(outfitList.rootChoices);
        outfitList.highlighted = -1;
        if (list) {
            RefreshOutfitList(window, list, selected);
            return;
        }
    }
    if (IsOutfitList(window) && outfitList.appearance) {
        SwitchOutfitListMode(window, false);
        return;
    }
    CloseOutfitList(window);
}

constexpr const char* kStockGearRowWidgets[] = {
    "Ap", "Materia_List", "Icon_Core", "Icon_Materia", "Icon_New",
    "Txt_MateriaLv", "Txt_Num", "OwnerTag", "OwnerTag_In", "OwnerTag_Out", "AwayIcon",
    "Materia_ListNew2", "Materia_LinkIcon", "Materia_Level", "Core_List", "Pnl_Core",
    "Pnl_AutoMark", "Sp_AutoIcon", "Gauge_AbilityExp", "Img_AbilityExp_Waku",
    "Icon_Ability", "Icon_AbilityClear", "Txt_Ap_Total", "Txt_Ap_Vol",
};
constexpr const char* kStockGearDetailWidgets[] = {
    "EquipInfo", "EquipInfoDetail_Ability", "EquipInfoDetail_Accessory", "EquipInfoDetail_Core",
};

namespace weapon_appearance {

void RestoreVisibility(std::vector<VisibilityChange>& changes) {
    for (auto it = changes.rbegin(); it != changes.rend(); ++it) {
        SetVisibility(TrackedWeakObject(it->widget), it->value);
    }
    changes.clear();
}

void RestoreRows() {
    for (auto& row : picker.rows) RestoreVisibility(row.visibility);
    picker.rows.clear();
}

void SetAppearanceMode(void* window, bool appearance) {
    // The appearance list and its finish submenus share the FITS input state.
    // Restore the native localized category title when returning to inventory.
    picker.nested = appearance;
    *reinterpret_cast<std::uint8_t*>(static_cast<std::byte*>(window) + 0x590) =
        appearance ? appearancePickerReady : weaponPickerReady;
    SetText(Field<void*>(window, 0x520), appearance ? GameText(pickerTitle) : GameText(L"$menu_mainmenu_0010_0000"));
}

void RestoreSwordPanel() {
    if (!picker.swordPanel) return;
    if (auto* panel = TrackedWeakObject(picker.swordPanel)) {
        ResolveNamedCall<void(*)(void*, float), kNamedSetRenderOpacity>()(panel, picker.swordPanelOpacity);
    }
    picker.swordPanel = 0;
    picker.swordPanelReady = false;
}

void ResetPicker() {
    picker.highlight.Clear();
    RestoreSwordPanel();
    RestorePreview();
    if (auto* window = picker.nested ? TrackedWeakObject(picker.window) : nullptr;
        window && Field<std::uint8_t>(window, 0x590) == appearancePickerReady) {
        SetAppearanceMode(window, false);
    }
    RestoreRows();
    RestoreVisibility(picker.visibility);
    picker = {};
}

GameArray<std::uint64_t> Inventory(void* window) {
    const auto names = Field<GameArray<std::uint64_t>>(window, 0x5D0);
    if (!names.data || names.count <= 0 || names.count > names.capacity || names.count > 512) return {};
    return names;
}

int NativeIndex(void* window, const char* id) {
    const auto names = Inventory(window);
    const auto key = CostumeSpec(id);
    for (int i = 0; i < names.count; ++i) if (names.data[i] == key) return i;
    return -1;
}

// Guest chapters can equip a sword without listing it in inventory. Supply
// a display row only. Never pass that index to the native inventory handlers.
bool GuestSwordRow(void* window, int index) {
    return index == 0 && player_roster::IsGuest(picker.player) && Inventory(window).count == 0;
}

std::size_t WeaponPreviewSlot() {
    // Use the same virtual call as OnEquipIdListSelectedItem after it has
    // resolved the inventory index to an item name. Check the argument setup
    // and slot before invoking it independently of the native list.
    const auto* select = At<const std::uint8_t*>(kEquipment.selectPicker.target);
    constexpr std::uint8_t setup[]{
        0x48, 0x8B, 0x03, 0x45, 0x33, 0xC0, 0x49, 0x8B, 0xD6, 0x48, 0x8B, 0xCB, 0xFF, 0x90};
    if (std::memcmp(select + 0x22A, setup, sizeof(setup))) return 0;
    std::uint32_t offset{};
    std::memcpy(&offset, select + 0x22A + sizeof(setup), sizeof(offset));
    return offset == (legacyRuntime ? 0x4E8u : 0x4F0u) ? offset / sizeof(void*) : 0;
}

bool RequestWeaponPreview(void* window, std::uint64_t item) {
    static const auto slot = WeaponPreviewSlot();
    if (!slot || !item || !IsType(window, "EndEquipWindow")) return false;
    using Preview = void(*)(void*, const std::uint64_t*, bool);
    const auto preview = reinterpret_cast<Preview>(Field<void**>(window, 0)[slot]);
    preview(window, &item, false);
    return Field<std::uint64_t>(window, 0x420) == item;
}

void RequestGuestSwordPreview(void* window) {
    const auto item = CostumeSpec(picker.player == player_roster::sephiroth ? "W_SWD_0001" : "W_TSW_9001");
    if (!RequestWeaponPreview(window, item)) Log("Guest weapon preview item unavailable\r\n");
}

int AppearanceRow(void* window) {
    return GuestSwordRow(window, 0) ? 1 : Inventory(window).count;
}

bool CustomRow(void* window, int index) {
    return picker.nested || GuestSwordRow(window, index) || index == AppearanceRow(window);
}

bool OwnsLook(void* window, const RegisteredWeaponSkin& skin) {
    // The guest weapon list omits Cloud's inventory. Use the same ownership
    // check for shared equipment as when restoring a saved appearance.
    if (picker.player == player_roster::zack && skin.player == 0) return AvailableLook(skin, HasItem);
    return AvailableLook(skin, [&](const char* id) { return NativeIndex(window, id) >= 0; });
}

void HideGearDetails(void* window) {
    RestoreSwordPanel();
    for (const auto* name : kStockGearDetailWidgets) {
        SetPickerVisibility(picker.visibility, FindWidget(window, name), kCollapsed);
    }
}

void ShowGuestSwordDetails(void* window) {
    // There is no inventory selection to populate the shared Ability Info panel.
    // Overwrite both text fields, and suppress the previous weapon's video and bonus.
    auto* panel = Field<void*>(window, 0x558);
    auto* title = panel ? Field<void*>(panel, 0x3D0) : nullptr;
    auto* body = panel ? Field<void*>(panel, 0x3D8) : nullptr;
    if (!title || !body) return;
    const bool ready = Field<std::uint8_t>(window, 0x590) == weaponPickerReady;
    if (!picker.swordPanel || TrackedWeakObject(picker.swordPanel) != panel) {
        HideGearDetails(window);
        SetTrackedWeakObject(picker.swordPanel, panel);
        picker.swordPanelOpacity = Field<float>(panel, 0xC4);
    } else if (picker.swordPanelReady) {
        return;
    }
    const auto name = guest_equipment::WeaponName(picker.player, title);
    const auto text = guest_equipment::WeaponDescription(picker.player, body);
    const int nameSize = static_cast<int>(name.size() + 1);
    const int textSize = static_cast<int>(text.size() + 1);
    SetText(title, {name.c_str(), nameSize, nameSize});
    SetText(body, {text.c_str(), textSize, textSize});
    SetPickerVisibility(picker.visibility, Field<void*>(panel, 0x3C8), kCollapsed);
    SetPickerVisibility(picker.visibility, FindWidget(panel, "MovieBillboard"), kCollapsed);
    SetPickerVisibility(picker.visibility, FindWidget(panel, "BonusTitleBox"), kCollapsed);
    for (auto* widget : {title, body, panel}) SetPickerVisibility(picker.visibility, widget, kHitTestInvisible);
    ResolveNamedCall<void(*)(void*, float), kNamedSetRenderOpacity>()(panel, 1.0f);
    picker.swordPanelReady = ready;
}

void Refresh(void* window, int count, int focus = -1) {
    auto* list = EquipmentPickerList(window);
    if (!list) return;
    picker.refreshing = true;
    picker.highlight.Clear();
    RestoreRows();
    ResolveNamedCall<void(*)(void*, int), kNamedSetItemCount>()(list, count);
    ResolveNamedCall<void(*)(void*), kNamedRefreshItems>()(list);
    if (focus >= 0) FocusListRow(list, focus);
    picker.refreshing = false;
    if (focus >= 0 && CustomRow(window, focus)) {
        picker.highlight.Select(list, focus);
        if (!picker.nested && GuestSwordRow(window, focus)) ShowGuestSwordDetails(window);
    }
}

void Attach(void* window) {
    AddStockAppearances();
    const auto state = Field<std::uint8_t>(window, 0x590);
    if ((legacyRuntime && !fitsEquip104Installed) ||
        !SkeletalMeshSetterSlot() || !EquipmentPickerList(window) || Field<int>(window, 0x7B4) != kWeapon ||
        state < 0x14 || state > weaponPickerReady) return;
    const auto player = SelectedPlayer(window);
    if (player >= kWeaponPlayerCount) return;
    if (!player_roster::IsGuest(player) && std::none_of(weaponSkins.begin(), weaponSkins.end(),
        [&](const auto& skin) { return skin.player == player; })) return;
    SetTrackedWeakObject(picker.window, window);
    picker.player = player;
    const auto names = Inventory(window);
    int mods = 0;
    for (int i=0; i<names.count; ++i)
        if (NativeSelection(player, names.data[i]) != stock) ++mods;
    Log(("Native weapon picker: " + std::to_string(names.count) + " items including " +
         std::to_string(mods) + " modded\r\n").c_str());
    Refresh(window, AppearanceRow(window) + 1, GuestSwordRow(window, 0) ? 0 : -1);
}

void MaintainPicker(void* window) {
    if (picker.player != SelectedPlayer(window)) {
        ResetPicker();
        Attach(window);
        return;
    }
    if (!picker.nested && Field<std::uint8_t>(window, 0x590) == weaponPickerReady) {
        if (!picker.requestedGuestPreview && GuestSwordRow(window, 0)) {
            picker.requestedGuestPreview = true;
            RequestGuestSwordPreview(window);
        }
        auto* list = EquipmentPickerList(window);

        const auto count = AppearanceRow(window) + 1;
        if (list && Field<int>(list, 0x838) != count)
            Refresh(window, count, GuestSwordRow(window, 0) ? 0 : -1);
        if (GuestSwordRow(window, picker.highlight.selected)) ShowGuestSwordDetails(window);
    }
}

void BackToWeapons(void* window) {
    RestorePreview();
    SetAppearanceMode(window, false);
    if (picker.originalPreviewItem && Field<std::uint64_t>(window, 0x420) != picker.originalPreviewItem)
        RequestWeaponPreview(window, picker.originalPreviewItem);
    picker.draft = stock;
    picker.choices.clear();
    picker.families.clear();
    picker.openFamily = stock;
    UpdateMenu(picker.player, Appearance(picker.player));
    const auto row = AppearanceRow(window);
    Refresh(window, row + 1, row);
    HideGearDetails(window);
}

void BackFromAppearance(void* window) {
    if (picker.openFamily == stock) {
        BackToWeapons(window);
        return;
    }
    const auto parent = std::exchange(picker.openFamily, stock);
    picker.draft = picker.choices[parent];
    Refresh(window, static_cast<int>(picker.choices.size()), static_cast<int>(parent));
}

void Open(void* window) {
    RestorePreview();
    std::vector<std::size_t> available;
    for (std::size_t i = 0; i < weaponSkins.size(); ++i) {
        const auto& skin = weaponSkins[i];
        if (weapon_looks::ForPlayer(weaponSkins, i, picker.player) == i && !skin.loadFailed && OwnsLook(window, skin))
            available.push_back(i);
    }
    const auto equipped = EquippedSkin(picker.player);
    picker.openFamily = stock;
    picker.choices = {stock};
    picker.families = outfit_effects::GroupWeaponVariants(weaponSkins, available);
    picker.families.insert(picker.families.begin(), outfit_effects::WeaponFamily{}); // Match
    for (std::size_t i=1; i<picker.families.size(); ++i) {
        const auto& variants = picker.families[i].variants;
        const auto active = std::find(variants.begin(), variants.end(), equipped);
        picker.choices.push_back(active != variants.end() ? equipped : variants.front());
    }
    Log(("Weapon Appearance: " + std::to_string(available.size()) + " unlocked looks in " +
         std::to_string(picker.choices.size()-1) + " rows\r\n").c_str());
    const auto match = std::find(picker.choices.begin(), picker.choices.end(), equipped);
    const auto selected = match == picker.choices.end() ? 0 : static_cast<int>(match - picker.choices.begin());
    picker.originalPreviewItem = Field<std::uint64_t>(window, 0x420);
    picker.nativePreview = {};
    SetAppearanceMode(window, true);
    picker.draft = picker.choices[selected];
    HideGearDetails(window);
    Refresh(window, static_cast<int>(picker.choices.size()), selected);
}

bool SetupRow(void* window, void* row, int index) {
    if (!IsOpen(window) || !row) return false;
    picker.rows.erase(std::remove_if(picker.rows.begin(), picker.rows.end(), [&](auto& entry) {
        auto* previous = TrackedWeakObject(entry.widget);
        if (previous == row) RestoreVisibility(entry.visibility);
        return !previous || previous == row;
    }), picker.rows.end());
    if (!CustomRow(window, index)) return false;
    if (picker.nested && (index < 0 || static_cast<std::size_t>(index) >= picker.Rows().size())) return true;

    auto& state = picker.rows.emplace_back();
    SetTrackedWeakObject(state.widget, row);
    for (const auto* name : kStockGearRowWidgets) {
        SetPickerVisibility(state.visibility, FindWidget(row, name), kCollapsed);
    }
    auto* icon = FindWidget(row, "Icon_Item");
    const bool sword = !picker.nested && GuestSwordRow(window, index);
    if (picker.nested || sword) {
        // The native weapon list indexes these icons by party member.
        SetPickerItemIcon(state.visibility, icon, kWeaponIconLayer, picker.player);
    } else {
        SetPickerItemIcon(state.visibility, icon, kSettingsIconLayer, kSettingsIcon);
    }
    if (auto* badge = Field<void*>(row, 0x3F0)) {
        if (sword) At<void(*)(void*, std::uint8_t, bool, bool)>(Binding::setPickerMemberBadge)(
            badge, picker.player, false, false);
        SetPickerVisibility(state.visibility, badge, sword ? kChildrenHitTestVisible : kCollapsed);
    }
    auto* title = FindWidget(row, "Txt_Title");
    if (sword) {
        const auto name = guest_equipment::WeaponName(picker.player, title);
        const int length = static_cast<int>(name.size() + 1);
        SetText(title, {name.c_str(), length, length});
        picker.highlight.Bind(row, index);
        return true;
    }
    const auto selection = picker.nested ? picker.Rows()[index] : EquippedSkin(picker.player);
    std::wstring localized;
    if (selection != stock && weaponSkins[selection].vanilla)
        localized = ResolveGameText(weaponSkins[selection].vanilla->label, nullptr);
    const auto* label = selection == stock ? stockLabel :
        localized.empty() ? weaponSkins[selection].name.c_str() : localized.c_str();
    std::wstring text = picker.nested ? label : std::wstring(rowLabel) + L"  \u203A  " + label;
    if (picker.nested && picker.openFamily == stock && picker.families[index].variants.size() > 1)
        text = weaponSkins[selection].family + L"  \u203A";
    const auto length = static_cast<int>(text.size() + 1);
    SetText(title, {text.c_str(), length, length});
    picker.highlight.Bind(row, index);
    return true;
}

bool SelectRow(void* window, int index) {
    if (!IsOpen(window)) return false;
    if (picker.refreshing) return true;
    if (CustomRow(window, index)) picker.highlight.Select(EquipmentPickerList(window), index);
    else picker.highlight.Clear();
    if (picker.nested) {
        if (index >= 0 && static_cast<std::size_t>(index) < picker.Rows().size()) {
            picker.draft = picker.Rows()[index];
        }
        return true;
    }
    if (picker.draft != stock) RestorePreview();
    picker.draft = stock;
    if (CustomRow(window, index)) {
        if (GuestSwordRow(window, index)) ShowGuestSwordDetails(window);
        else HideGearDetails(window);
        return true;
    }
    RestoreSwordPanel();
    RestoreVisibility(picker.visibility);
    const auto items = Inventory(window);
    if (index < 0 || index >= items.count) return true;
    picker.draft = NativeSelection(picker.player, items.data[index]);
    return false;
}

bool PressRow(void* window, int index) {
    if (!IsOpen(window)) return false;
    if (picker.refreshing) return true;
    if (!picker.nested) {
        if (CustomRow(window, index)) {
            if (Field<std::uint8_t>(window, 0x590) == weaponPickerReady) Open(window);
            return true;
        }
        RestorePreview();
        picker.draft = stock;
        return index < 0 || index >= Inventory(window).count;
    }
    if (index >= 0 && static_cast<std::size_t>(index) < picker.Rows().size()) {
        const auto selection = picker.Rows()[index];
        if (picker.openFamily == stock && picker.families[index].variants.size() > 1) {
            picker.openFamily = static_cast<std::size_t>(index);
            const auto& variants = picker.Rows();
            const auto selected = std::find(variants.begin(), variants.end(), selection);
            picker.draft = selection;
            Log(("Opened weapon family with " + std::to_string(variants.size()) + " finishes\r\n").c_str());
            Refresh(window, static_cast<int>(variants.size()), static_cast<int>(selected - variants.begin()));
            return true;
        }
        if (selection == stock || (OwnsLook(window, weaponSkins[selection]) && UpdateMenu(picker.player, selection))) {
            equippedWeaponSkins[picker.player] = selection == stock ? std::string{} : weaponSkins[selection].saveKey;
            Log(selection == stock ? "Matching equipped weapon\r\n" : "Confirmed weapon appearance\r\n");
            BackToWeapons(window);
        }
    }
    return true;
}

}

// The saved choice has a fixed-size label. Resolve the original catalog
// name for display so the ticker can reach the end of long variant names.
std::wstring PickerChoiceName(const OutfitChoice& choice, void* label) {
    if (choice.custom && choice.custom <= importedOutfits.size() &&
        lstrlenW(choice.label) == ARRAYSIZE(choice.label) - 1) {
        return CustomLabel(importedOutfits[choice.custom - 1]);
    }
    return ResolveGameText(choice.label, label);
}

void BindPickerName(void* row, int index, void* label, std::wstring text) {
    if (!label) return;
    auto& names = outfitList.names;
    auto it = std::find_if(names.begin(), names.end(), [row](auto& item) {
        return TrackedWeakObject(item.row) == row;
    });
    if (it == names.end()) {
        it = names.emplace(names.end());
    } else {
        it->Stop();
        *it = {};
    }
    SetTrackedWeakObject(it->row, row);
    SetTrackedWeakObject(it->label, label);
    it->index = index;
    it->full = std::move(text);
    SetLabelText(label, it->full);
}

void SetupEquipmentPickerRow(void* window, void* row, int index) {
    if (weapon_appearance::SetupRow(window, row, index)) return;
    if (!IsOutfitList(window)) {
        ResolveNamedCall<void(*)(void*, void*, int), kNamedSetupPicker>()(window, row, index);
        return;
    }
    const int choosing = outfitList.modularChoiceRow;
    const int setting = choosing < 0 ? modular_outfit::Row(index) : -1;
    const int count = choosing >= 0 ? modular_outfit::ChoiceCount(choosing) :
        static_cast<int>(outfitList.options.choices.size());
    if (!row || index < 0 || (setting < 0 && index >= count)) {
        return;
    }

    auto* label = FindWidget(row, "Txt_Title");
    auto* icon = FindWidget(row, "Icon_Item");
    if (choosing >= 0 || setting >= 0) {
        const auto text = choosing >= 0
            ? std::wstring(modular_outfit::ValueLabel(choosing, index))
            : modular_outfit::MenuOptions()[setting].label + L": " +
                modular_outfit::ValueLabel(setting, modular_outfit::MenuValue(setting)) +
                (modular_outfit::MenuOptions()[setting].materials.empty() ? L"" : L"  \u203A");
        BindPickerName(row, index, label, text);
        if (setting >= 0) {
            SetPickerItemIcon(outfitList.visibility, icon, kSettingsIconLayer, kSettingsIcon);
        } else {
            SetOutfitVisibility(icon, kCollapsed);
        }
    } else if (!outfitList.appearance && !outfitList.options.choices[index].Selected()) {
        const auto& look = wardrobe.looks[outfitList.options.player];
        std::wstring text = std::wstring(kOutfitAppearance) + L"  \u203A  ";
        if (!look.Selected()) text += kMatchOutfit;
        else if (look.custom) text += PickerChoiceName(look, label);
        else text += ResolveGameText(EquippedOutfitText(look).data, label);
        BindPickerName(row, index, label, std::move(text));
        SetPickerItemIcon(outfitList.visibility, icon, kSettingsIconLayer, kSettingsIcon);
    } else {
        const auto& choice = outfitList.options.choices[index];
        const auto* rowLabel = PickerRowLabel(index);
        auto text = rowLabel ? ResolveGameText(rowLabel, label) : PickerChoiceName(choice, label);
        if (text.empty()) text = PickerOutfitText(index).data;
        else if (outfitList.openFamily < 0 && OutfitFavorite(FavoriteKey(choice))) text.insert(0, L"\u2605 ");
        BindPickerName(row, index, label, std::move(text));
        SetCostumeIcon(icon);
        SetOutfitVisibility(icon ? FindWidget(icon, kSettingsIconLayer) : nullptr, kCollapsed);
    }
    for (const auto* name : kStockGearRowWidgets) {
        SetOutfitVisibility(FindWidget(row, name), kCollapsed);
    }

    const auto player = outfitList.options.player;
    const bool equippedRow = choosing < 0 && setting < 0 && IsEquippedPickerRow(window, index);
    // Both stock row callbacks populate this badge directly.
    if (auto* badge = Field<void*>(row, 0x3F0)) {
        if (equippedRow) {
            const auto setBadge = Binding::setPickerMemberBadge;
            At<void(*)(void*, std::uint8_t, bool, bool)>(setBadge)(badge, player, false, false);
        }
        SetOutfitVisibility(badge, equippedRow ? kChildrenHitTestVisible : kCollapsed);
    }
    outfitList.highlight.Bind(row, index);
}

void SelectEquipmentPickerRow(void* window, int index) {
    if (weapon_appearance::SelectRow(window, index)) return;
    if (!IsOutfitList(window)) {
        ResolveNamedCall<void(*)(void*, int), kNamedSelectPicker>()(window, index);
        return;
    }
    if (outfitList.refreshing) return;
    // Settings and palette rows have focus too, even though they do not
    // change the outfit displayed in FITS Info.
    outfitList.highlight.Select(EquipmentPickerList(window), index);
    outfitList.hintsDirty = true;
    const int choosing = outfitList.modularChoiceRow;
    if (choosing >= 0) {
        if (index >= 0 && index < modular_outfit::ChoiceCount(choosing))
            modular_outfit::PreviewPaletteValue(choosing, index);
        return;
    }
    if (modular_outfit::Row(index) >= 0) return;
    UpdateOutfitEffectsPanel(window, index);
    if (index < 0 || static_cast<std::size_t>(index) >= outfitList.options.choices.size()) return;
    const auto& choice = PickerPreviewChoice(window, index);
    if (outfitList.appearance) {
        const auto player = outfitList.options.player;
        if (wardrobe.PreviewLook(player, choice)) QueueMenuPreview(player, EquippedSpec(player));
    }
    if (outfitList.openFamily < 0) return;
    modular_outfit::DiscoverForPicker(choice);
    const auto settings = modular_outfit::IsChoice(choice) && modular_outfit::Available() ? choice : OutfitChoice{};
    if (!settings.Same(outfitList.modularFit)) {
        const bool updateRows = modular_outfit::OptionCount() || modular_outfit::OptionCount(settings);
        outfitList.modularFit = settings;
        if (!outfitList.appearance) {
            if (settings.Selected()) modular_outfit::Preview(settings);
            else modular_outfit::EndPreview();
        }
        if (updateRows) {
            auto* picker = Field<void*>(window, 0x540);
            if (auto* list = picker ? Field<void*>(picker, 0x3D0) : nullptr) {
                RefreshOutfitList(window, list, index);
            }
        }
    } else if (settings.Selected() && !outfitList.appearance) {
        modular_outfit::Preview(settings);
    }
}

const outfit_effects::Effects* StockEffects(const char* spec) {
    enum StatIndex { strength = 4, magic, vitality, spirit, luck, speed };
    const auto make = [](int rarity, std::initializer_list<std::pair<StatIndex, int>> stats,
                         std::initializer_list<outfit_effects::Materia> materia) {
        outfit_effects::Effects effects;
        effects.rarity = rarity;
        for (const auto& [stat, percent] : stats) {
            effects.modifiers[stat].percent = percent;
        }
        effects.materia.assign(materia);
        outfit_effects::ApplyDefaultProgression(effects);
        return effects;
    };
    struct BuiltIn {
        const char* spec;
        outfit_effects::Effects effects;
    };
    const auto mastered = [](int rarity) {
        outfit_effects::Effects effects;
        effects.rarity = rarity;
        effects.familyStartingRank = outfit_effects::maxFitRank;
        return effects;
    };
    static const BuiltIn presets[] = {
        {kCloudFlashback, mastered(4)},
        {"PC0009_00_Zack_Standard", mastered(4)},
        {"PC0010_00_Sephiroth_Standard", mastered(5)},
        {kExSoldier.spec, [&] {
            auto effects = make(1, {}, {{L"M_COM_002", 1}});
            effects.progression = {
                {500, std::vector<outfit_effects::Materia>{{L"M_COM_002", 2}}},
                {1500, std::vector<outfit_effects::Materia>{{L"M_IND_108", 1}}},
                {3500, std::vector<outfit_effects::Materia>{{L"M_IND_108", 2}}},
                {7500, std::vector<outfit_effects::Materia>{{L"M_IND_108", 3}}},
            };
            return effects;
        }()},
        {"PC0000_09_Cloud_CostaClothing", make(2, {{luck, 15}, {vitality, -10}, {spirit, -10}},
            {{L"M_IND_014", 1}})},
        {"PC0000_10_Cloud_CostaClothing2", make(2, {{strength, 10}, {speed, 10}, {vitality, -15}},
            {{L"M_COM_105", 1}})},
        {"PC0000_08_Cloud_SoldierNoHelmet", make(2, {{vitality, 15}, {spirit, 10}, {speed, -10}},
            {{L"M_IND_009", 1}, {L"M_IND_007", 1}})},
        {"PC0000_11_Cloud_Loveless", make(4, {{vitality, 5}, {spirit, 5}, {speed, 5}, {magic, -20}},
            {{L"M_IND_011", 2}, {L"M_IND_008", 2}})},
        {"PC0003_00_Aerith_Standard", make(1, {},
            {{L"M_COM_005", 1}})},
        {"PC0003_07_Aerith_CostaClothing", make(2, {{luck, 15}, {vitality, -10}, {spirit, -10}},
            {{L"M_IND_014", 1}})},
        {"PC0003_08_Aerith_CostaClothing2", make(2, {{strength, 10}, {speed, 10}, {vitality, -15}},
            {{L"M_IND_008", 2}})},
        {"PC0003_06_Aerith_SoldierNoHelmet", make(2, {{vitality, 15}, {spirit, 10}, {speed, -10}},
            {{L"M_IND_009", 1}, {L"M_IND_007", 1}})},
        {"PC0003_09_Aerith_Loveless", make(4, {{magic, 15}, {strength, -10}, {vitality, -15}, {spirit, 10}},
            {{L"M_SUP_103", 2, 1}, {L"M_MAG_109", 2, 1}})},
        {"PC0002_00_Tifa_Standard", make(1, {},
            {{L"M_COM_004", 1}})},
        {"PC0002_08_Tifa_CostaClothing", make(2, {{luck, 15}, {vitality, -10}, {spirit, -10}},
            {{L"M_IND_014", 1}})},
        {"PC0002_09_Tifa_CostaClothing2", make(2, {{strength, 10}, {speed, 10}, {vitality, -15}},
            {{L"M_IND_008", 2}})},
        {"PC0002_06_Tifa_SoldierNoHelmet", make(2, {{vitality, 15}, {spirit, 10}, {speed, -10}},
            {{L"M_IND_009", 1}, {L"M_IND_007", 1}})},
        {"PC0002_10_Tifa_Loveless", make(4, {{magic, 15}, {strength, -10}, {vitality, -15}, {spirit, 10}},
            {{L"M_SUP_004", 2, 1}, {L"M_MAG_103", 2, 1}})},
        {"PC0001_00_Barret_Standard", make(1, {},
            {{L"M_IND_016", 1}})},
        {"PC0001_03_Barret_Sailor", make(2, {{vitality, -10}, {spirit, -10}, {speed, 10}},
            {{L"M_MAG_010", 2}})},
        {"PC0001_04_Barret_Loveless", make(4, {{vitality, 15}, {spirit, 15}, {magic, 5}, {speed, -20}},
            {{L"M_SUP_001", 2, 1}, {L"M_MAG_004", 2, 1}})},
        {"PC0004_00_RedXIII_Standard", make(1, {},
            {{L"M_IND_010", 1}})},
        {"PC0004_02_RedXIII_Loveless", make(4, {{luck, -20}, {speed, 10}},
            {{L"M_SUP_002", 1, 1, true}, {L"M_MAG_004", 2, 1}})},
        {"PC0005_00_Yuffie_Standard", make(1, {},
            {{L"M_COM_001", 1}})},
        {"PC0005_01_Yuffie_Moogle", make(2, {{strength, -5}, {luck, 10}},
            {})},
        {"PC0005_03_Yuffie_CostaClothing", make(1, {},
            {{L"M_COM_101", 1}})},
        {"PC0005_08_Yuffie_Loveless", make(4, {{magic, 15}, {strength, -10}, {vitality, -15}, {spirit, 10}},
            {{L"M_SUP_101", 2, 1}, {L"M_MAG_110", 2, 1}})},
        {"PC0005_04_Yuffie_WelcomeDance", make(2, {{speed, 15}, {vitality, -10}, {spirit, -10}},
            {{L"M_COM_107", 1}, {L"M_COM_103", 1}})},
        {"PC0007_00_CaitSith_Standard", make(1, {},
            {{L"M_MAG_104", 1}})},
        {"PC0007_01_CaitSith_Loveless", make(4, {{strength, -5}, {vitality, -10}, {luck, 15}},
            {{L"M_MAG_107", 2}})},
    };
    for (const auto& entry:presets)
        if (!std::strcmp(entry.spec,spec)) return &entry.effects;
    return nullptr;
}

#include "OutfitEditor.inl"

const outfit_effects::Effects* OutfitEffects(const OutfitChoice& choice) {
    if (choice.custom) {
        if (choice.custom > importedEffects.size()) return nullptr;
        const auto i = choice.custom - 1;
        const auto* base = &importedEffects[i];
        if (!fitPages::enabled || !base->equippable || base->hidden) return base;
        try { return fitPages::Resolve(base,importedOutfits[i].player,outfitPurchaseKeys[i]); }
        catch (...) { return base; }
    }
    struct StockFit {
        std::uint64_t spec;
        const CostumeLabel* costume;
        const outfit_effects::Effects* base;
    };
    static const auto stock=[] {
        std::array<StockFit,std::size(kCostumeLabels)> result{};
        for (size_t i=0;i<result.size();++i) {
            const auto& c=kCostumeLabels[i];
            result[i]={CostumeSpec(c.spec),&c,StockEffects(c.spec)};
        }
        return result;
    }();
    auto spec=OutfitDefinitionSpec(choice.spec);
    for (const auto& entry:stock) {
        if (entry.spec!=spec || !entry.base) continue;
        if (!fitPages::enabled) return entry.base;
        try { return fitPages::Resolve(entry.base,entry.costume->player,entry.costume->spec); }
        catch (...) { return entry.base; }
    }
    static const auto fallback=[] {
        outfit_effects::Effects effects;
        effects.rarity=1;
        outfit_effects::ApplyDefaultProgression(effects);
        return effects;
    }();
    return FindCostume(choice.spec) ? &fallback : nullptr;
}

bool OutfitModifiersEnabled(std::uint8_t player) {
    return player < kPlayerCount && !fits_shop::ModifiersDisabled(player);
}

const outfit_effects::Effects* WornOutfitEffects(void* window) {
    const auto player = SelectedPlayer(window);
    if (player >= kPlayerCount) {
        return nullptr;
    }
    if (const auto* pending = PendingOutfit(window, player)) {
        return OutfitEffects(*pending);
    }
    if (UsesModelOverride(customOutfits[player])) {
        return OutfitEffects(customOutfits[player]);
    }
    return OutfitEffects(OutfitChoice{EquippedSpec(player), 0, 0, {}});
}

void SetModifierPromptLabel(void* prompt, const GameArray<wchar_t>& label) {
    if (prompt) {
        SetText(FindWidget(prompt, "Txt_Btn"), label);
    }
}

void UpdateModifierPrompt(void* prompt, std::uint8_t player) {
    if (!prompt) {
        return;
    }
    if (player >= kPlayerCount) {
        SetModifierPromptLabel(prompt, GameText(L"$menu_mainmenu_0011_0000"));
        SetVisibility(prompt, kCollapsed);
        return;
    }
    SetModifierPromptLabel(prompt, OutfitModifiersEnabled(player) ?
        GameText(L"Disable Modifiers") : GameText(L"Enable Modifiers"));
    // The stock category handler also hides the Remove prompt's inner widget
    // when there is no accessory to remove. FITS needs both widgets visible.
    SetVisibility(Field<void*>(prompt, 0x3C8), kHitTestInvisible);
    SetVisibility(prompt, kHitTestInvisible);
}

const materia_catalog::Entry* FindMateria(const std::wstring& id) {
    const std::wstring_view key = _wcsicmp(id.c_str(), L"Fire") == 0 ? L"M_MAG_004" : std::wstring_view(id);
    const auto found = std::find_if(std::begin(materia_catalog::entries), std::end(materia_catalog::entries),
        [&](const auto& entry) { return entry.id == key; });
    return found == std::end(materia_catalog::entries) ? nullptr : found;
}

std::wstring DescribeOutfit(const OutfitChoice& choice, void* widget) {
    if (choice.custom) {
        const auto* effects = OutfitEffects(choice);
        return effects ? effects->description : std::wstring{};
    }
    const auto* costume = FindCostume(OutfitDefinitionSpec(choice.spec));
    return costume ? ResolveGameText(costume->description, widget) : std::wstring{};
}

std::wstring DescribeAttributes(const outfit_effects::Effects& effects) {
    std::wstring text;
    constexpr std::size_t order[] = {10, 11, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    constexpr const wchar_t* abbreviations[] = {
        L"ATK ", L"MAT ", L"DEF ", L"MDF ",
        L"STR ", L"MAG ", L"VIT ", L"SPR ",
        L"LCK ", L"SPD ", L"HP ", L"MP ",
    };
    static_assert(std::size(abbreviations) == std::size(outfit_effects::stats));
    for (const auto i : order) {
        const auto percent = effects.modifiers[i].percent;
        if (!percent) {
            continue;
        }
        if (!text.empty()) {
            text += L"   ";
        }
        text += L"\u2022\u00A0";
        text += abbreviations[i];
        if (percent > 0) {
            text += L"+";
        }
        text += std::to_wstring(percent) + L"%";
    }
    return text;
}

const std::string& OutfitProgressionKey(const OutfitChoice& choice) {
    if (choice.custom) {
        const auto index = choice.custom - 1;
        return outfitPurchaseKeys[importedEffects[index].familyBase.value_or(index)];
    }
    const auto* costume = FindCostume(OutfitDefinitionSpec(choice.spec));
    static const std::string empty;
    if (!costume) return empty;
    // Cache by canonical costume so helmet variants share AP and the
    // flashback outfit stays separate from the present-day default.
    static const auto keys = [] {
        std::array<std::string, std::size(kCostumeLabels)> result;
        for (std::size_t i = 0; i < result.size(); ++i) {
            result[i] = fits_shop::OutfitKey(std::string("vanilla:") + kCostumeLabels[i].spec);
        }
        return result;
    }();
    return keys[costume - kCostumeLabels];
}

struct InfoDescriptionRange {
    std::size_t start;
    std::size_t length;
};

std::wstring OutfitEffectText(const OutfitChoice& choice, std::uint8_t player, void* widget = nullptr,
                              std::vector<InfoDescriptionRange>* descriptions = nullptr) {
    const auto* definition = OutfitEffects(choice);
    auto text = DescribeOutfit(choice, widget);
    if (!definition) {
        text = text.empty() ? L"AP MAX" : L"AP MAX\n" + text;
        return OutfitModifiersEnabled(player) ? text :
            text + L"\n\nModifiers disabled.";
    }
    const auto& effects = *definition;
    const auto ap = effects.progression.empty() ? 0 : fits_shop::OutfitAp(OutfitProgressionKey(choice));
    const auto progression = outfit_effects::ResolveProgression(effects, ap);
    {
        constexpr const wchar_t* rarityLabels[] = {
            L"<color=white>Common</color>",
            L"<color=green>Uncommon</color>",
            L"<color=cyan>Rare</color>",
            L"<color=purple>Epic</color>",
            L"<color=orange>Legendary</color>"
        };
        std::wstring heading;
        if (effects.rarity) {
            heading = rarityLabels[*effects.rarity - 1];
            heading += L"\n";
        }
        heading += L"<color=orange>";
        heading.append(progression.rank, L'\u2605');
        heading += L"</color><color=white>";
        heading.append(outfit_effects::maxFitRank - progression.rank, L'\u2606');
        heading += L"</color>";
        heading += L"  AP ";
        if (!progression.nextRankAp) {
            heading += L"MAX";
        } else {
            const auto apText = std::to_wstring(ap) + L"/" + std::to_wstring(*progression.nextRankAp);
            heading += apText;
            // Match the visual width of the stars, AP label, and current AP text.
            const auto barWidth = 10 + apText.size() / 2;
            const auto filled = static_cast<std::size_t>(static_cast<std::uint64_t>(ap) * barWidth /
                                                         *progression.nextRankAp);
            heading += L"\n<color=orange>";
            heading.append(filled, L'\u2501');
            heading += L"</color><color=white>";
            heading.append(barWidth - filled, L'\u2500');
            heading += L"</color>";
        }
        text = text.empty() ? std::move(heading) : heading + L"\n" + text;
    }
    if (!OutfitModifiersEnabled(player)) {
        return text.empty() ? L"Modifiers disabled." : text + L"\n\nModifiers disabled.";
    }
    const auto appendDescription = [&](std::wstring_view description) {
        text += L'\n';
        if (descriptions) descriptions->push_back({text.size(), description.size()});
        text += description;
    };
    const auto stats = DescribeAttributes(effects);
    if (!stats.empty()) {
        if (!text.empty()) {
            text += L"\n\n";
        }
        text += L"<color=orange>Attributes</color>\n" + stats;
    }
    const auto& passives = effects.passives;
    if (passives.regenOnBattleStart || passives.autoLife || !passives.effects.empty()) {
        text += L"\n\n<color=orange>Passives</color>";
        if (passives.regenOnBattleStart) {
            text += L"\n\u2022 Auto-Regen";
            appendDescription(L"Gain Regen at battle start to recover HP over time.");
        }
        if (passives.autoLife) {
            text += L"\n\u2022 Auto-Life";
            appendDescription(L"Revive automatically after the first KO each battle.");
        }
        for (const auto& effect : outfit_effects::passiveDefinitions) {
            if (std::find(passives.effects.begin(), passives.effects.end(), effect.id) ==
                passives.effects.end()) continue;
            text += L"\n\u2022 ";
            text += effect.name;
            if (!effect.openingStatus && !effect.accessory) text += L" (pending)";
            appendDescription(effect.description);
        }
    }
    if (!progression.materia.empty()) {
        text += L"\n\n<color=orange>Materia</color>";
        for (const auto& materia : progression.materia) {
            const auto* found = FindMateria(materia.id);
            const bool known = found != nullptr;
            const int level = known ? std::min<int>(materia.level, found->maxLevel) : materia.level;
            auto name = known ? ResolveGameText(found->name, widget) : std::wstring{};
            text += L"\n\u2022 " + (name.empty() ? materia.id : name) + L"  ";
            text.append(level, L'\u2605');
            if (known) {
                text.append(found->maxLevel - level, L'\u2606');
            }
            if (materia.id == outfit_effects::elementalId) {
                text += materia.armorVariant ? L"  (Armor)" : L"  (Weapon)";
            }
            if (materia.link) {
                text += L"  [Link " + std::to_wstring(materia.link) + L"]";
            }
            if (known) {
                const auto help = ResolveGameText(found->description, widget);
                if (!help.empty()) {
                    appendDescription(help);
                }
            }
        }
    }
    return text;
}

void* LoadMenuObject(const wchar_t* name) {
    const auto classPointer = Binding::skeletalMeshClassPointer;
    auto* type = *At<void**>(classPointer);
    if (!type) {
        return nullptr;
    }
    while (auto* base = Field<void*>(type, 0x40)) {
        type = base;
    }
    const auto load = ResolveNamedCall<custom_model_import::LoadObjectFunction, kNamedLoadGameObject>();
    return load(type, nullptr, name, nullptr, 0x20, nullptr, true, nullptr);
}

void* LoadInfoWidgetClass(void* canvas, const wchar_t* path, const char* name, Binding fallback) {
    auto* canvasClass = Field<void*>(canvas, 0x10);
    auto* classType = canvasClass ? Field<void*>(canvasClass, 0x10) : nullptr;
    if (classType) {
        const auto load = ResolveNamedCall<custom_model_import::LoadObjectFunction, kNamedLoadGameObject>();
        auto* type = load(classType, nullptr, path, nullptr, 0x20, nullptr, true, nullptr);
        if (type && Field<void*>(type, 0x10) == classType &&
            Field<std::uint64_t>(type, 0x18) == CostumeSpec(name)) {
            char message[100]{};
            std::snprintf(message, sizeof(message), "retroFITS UMG class %s: resolved by name\r\n", name);
            Log(message);
            return type;
        }
    }
    return At<void*(*)()>(fallback)();
}

void* LoadOutfitArtwork(const std::string& path) {
    EnsurePortraitMounted(path);
    if (path.rfind("/RetroFITSNative/", 0) == 0) {
        const auto png = NativePortraitPng(path);
        if (png.empty() || !modular_outfit::Available()) return nullptr;
        return native_portrait::LoadTexture(png.c_str(), png.native().size(), modular_outfit::ProcessEvent, Log);
    }
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, nullptr, 0);
    if (!length) {
        return nullptr;
    }
    std::wstring name(length, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, name.data(), length);
    return LoadMenuObject(name.c_str());
}

Size OutfitArtworkSize(void* asset) {
    if (!asset) {
        return {};
    }
    for (auto* assetType = Field<void*>(asset, 0x10); assetType; assetType = Field<void*>(assetType, 0x40)) {
        const auto assetClass = Field<std::uint64_t>(assetType, 0x18);
        if (assetClass == CostumeSpec("PaperSprite")) {
            return Field<Size>(asset, 0x50); // BakedSourceDimension
        }
        if (assetClass == CostumeSpec("Texture2D")) {
            auto* platform = Field<void*>(asset, 0x138);
            return platform ? Size{static_cast<float>(Field<int>(platform, 0)),
                                   static_cast<float>(Field<int>(platform, 4))} : Size{};
        }
    }
    return {};
}

Size OutfitArtworkSize(const std::string& path) {
    return OutfitArtworkSize(LoadOutfitArtwork(path));
}

struct SoftObjectPath {
    std::uint64_t asset;
    GameArray<wchar_t> subPath;
};

void SetBillboardImage(void* billboard, const char* path) {
    SetShopBillboardPath(billboard, path ? CostumeSpec(path) : 0);
}

void SetShopBillboardPath(void* billboard, std::uint64_t asset) {
    const SoftObjectPath image{asset, {}};
    ResolveNamedCall<void(*)(void*, const SoftObjectPath*, bool, bool), kNamedSetBillboardSoftImage>()(billboard, &image, true, true);
}

// FSlateColor with explicitly specified RGBA and no linked color.
struct SlateColor {
    float rgba[4];
    std::uint8_t colorRule;
    std::byte padding[7];
    std::uintptr_t linkedColor[2];
};
static_assert(sizeof(SlateColor) == 40);
constexpr SlateColor kSlateWhite{{1.0f, 1.0f, 1.0f, 1.0f}, 0, {}, {}};

// Use the billboard's existing brush and Slate invalidation routines.
bool SetBillboardTexture(void* billboard, void* asset, Size dimensions, bool useWhiteTint = false) {
    if (!asset) {
        return false;
    }
    const auto textureClass = CostumeSpec("Texture2D");
    auto* type = Field<void*>(asset, 0x10);
    while (type && Field<std::uint64_t>(type, 0x18) != textureClass) {
        type = Field<void*>(type, 0x40);
    }
    if (!type) {
        return false;
    }

    SetBillboardImage(billboard, nullptr);
    auto* widget = static_cast<std::byte*>(billboard);
    auto* brush = widget + 0x200;
    ResolveNamedCall<void(*)(void*, void*), kNamedSetSlateBrushResource>()(brush, asset); // FSlateBrush::SetResourceObject
    if (dimensions.width > 0 && dimensions.height > 0) {
        std::memcpy(brush + 0x08, &dimensions, sizeof(dimensions));
    } else {
        std::memcpy(brush + 0x08, widget + 0x120, sizeof(dimensions));
    }
    const void* tint = useWhiteTint ? static_cast<const void*>(&kSlateWhite) : widget + 0x128;
    ResolveNamedCall<void(*)(void*, const void*), kNamedSetSlateBrushTint>()(brush + 0x20, tint);
    if (auto* slate = Field<void*>(billboard, 0x188)) {
        const auto refresh = Field<std::uint8_t>(billboard, 0x1FC)
            ? ResolveNamedCall<void(*)(void*), kNamedRefreshSlateBillboard>()
            : ResolveNamedCall<void(*)(void*), kNamedRefreshWidgetBillboard>();
        refresh(slate);
    }
    return true;
}

SoftObjectPath* IdentifyPickupArtwork(SoftObjectPath* output, const GameArray<wchar_t>* path) {
    if (path->data && path->count > 1) {
        const std::wstring_view nativePath(path->data, path->count - 1);
        const auto entry = std::find_if(pickupArtwork.begin(), pickupArtwork.end(),
            [&](const auto& candidate) { return candidate.nativePath == nativePath; });
        if (entry != pickupArtwork.end()) {
            *output = {entry->marker, {}};
            return output;
        }
    }
    return ResolveNamedCall<SoftObjectPath*(*)(SoftObjectPath*, const GameArray<wchar_t>*), kNamedMakeSoftObjectPath>()(output, path);
}

void SetPickupArtwork(void* billboard, const SoftObjectPath* stock, bool load, bool refresh) {
    struct AppliedScale {
        std::uint64_t widget;
        Size original;
    };
    static std::vector<AppliedScale> scaledBillboards;
    for (auto it = scaledBillboards.begin(); it != scaledBillboards.end();) {
        auto* widget = ResolveResolveWeakObject()(&it->widget);
        if (widget == billboard) {
            SetWidgetScale(billboard, it->original);
            it = scaledBillboards.erase(it);
        } else if (!widget) {
            it = scaledBillboards.erase(it);
        } else {
            ++it;
        }
    }

    const auto entry = std::find_if(pickupArtwork.begin(), pickupArtwork.end(),
        [&](const auto& candidate) { return candidate.marker == stock->asset; });
    const auto set = ResolveNamedCall<void(*)(void*, const SoftObjectPath*, bool, bool), kNamedSetBillboardSoftImage>();
    if (entry == pickupArtwork.end() || entry->outfitIndex >= importedOutfits.size()) {
        set(billboard, stock, load, refresh);
        return;
    }

    const auto& portrait = importedOutfits[entry->outfitIndex].portraitPath;
    const char* path = portrait.c_str();
    Size art{};
    if (!portrait.empty() && portrait.compare(0, 8, "/FF7RML/") != 0 &&
        portrait.find(':') == std::string::npos) {
        art = OutfitArtworkSize(portrait);
    }
    if (art.width <= 0 || art.height <= 0) {
        path = "/Game/Menu/Resident/Texture/U_Icon_Costume.U_Icon_Costume";
        art = OutfitArtworkSize(path);
    }
    const int pathLength = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, nullptr, 0);
    if (!pathLength) {
        set(billboard, stock, load, refresh);
        return;
    }
    std::wstring widePath(pathLength, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, widePath.data(), pathLength);
    const GameArray<wchar_t> assetName{widePath.c_str(), pathLength, pathLength};
    SoftObjectPath icon{};
    ResolveNamedCall<SoftObjectPath*(*)(SoftObjectPath*, const GameArray<wchar_t>*), kNamedMakeSoftObjectPath>()(&icon, &assetName);
    set(billboard, &icon, load, refresh);
    Log(path == portrait.c_str() ? "FITS pickup used portrait\r\n" : "FITS pickup used shirt icon\r\n");
    if (art.width <= 0 || art.height <= 0) {
        return;
    }

    // Fit the artwork within the existing billboard frame.
    float frameAspect = 16.0f / 9.0f;
    auto* slot = Field<void*>(billboard, 0x28);
    if (IsCanvasSlot(slot)) {
        const auto bounds = Field<CanvasOffsets>(slot, 0x38);
        const auto minimumAnchor = Field<Size>(slot, 0x48);
        const auto maximumAnchor = Field<Size>(slot, 0x50);
        if (minimumAnchor.width == maximumAnchor.width && minimumAnchor.height == maximumAnchor.height &&
            bounds.right > 0 && bounds.bottom > 0) {
            frameAspect = bounds.right / bounds.bottom;
        }
    }
    const auto original = Field<Size>(billboard, 0x98);
    auto& applied = scaledBillboards.emplace_back(AppliedScale{0, original});
    ResolveSetWeakObject()(&applied.widget, billboard);
    const float ratio = art.width / art.height / frameAspect;
    SetWidgetScale(billboard, {original.width * std::min(ratio, 1.0f),
                               original.height * std::min(1.0f / ratio, 1.0f)});
}

void DeletePanelChild(void* widget) {
    const auto* vtable = Field<void**>(widget, 0);
    const auto slot = legacyRuntime
        ? steam104::widgetRemoveFromParentSlot : steam105::widgetRemoveFromParentSlot;
    reinterpret_cast<void(*)(void*)>(vtable[slot / sizeof(void*)])(widget);
}

void* AddPanelChild(void* parent, void* child) {
    // UPanelWidget::AddChild expects an object argument followed by the end token.
    std::uint8_t argument[10]{0x20};
    std::memcpy(argument + 1, &child, sizeof(child));
    argument[9] = 0x16;
    alignas(16) std::byte frame[144]{};
    *reinterpret_cast<void**>(frame + 0x18) = parent;
    *reinterpret_cast<void**>(frame + 0x20) = argument;
    void* slot{};
    ResolveNamedCall<void(*)(void*, void*, void**), kNamedAddCanvasChild>()(parent, frame, &slot);
    return slot;
}

void SynchronizeCanvasSlot(void* slot) {
    if (!IsCanvasSlot(slot)) return;
    const auto* vtable = Field<void**>(slot, 0);
    const auto offset = legacyRuntime
        ? steam104::canvasSlotSynchronizePropertiesSlot : steam105::canvasSlotSynchronizePropertiesSlot;
    reinterpret_cast<void(*)(void*)>(vtable[offset / sizeof(void*)])(slot);
}

bool AttachCanvasChild(void* parent, void* child, void* referenceSlot, const CanvasOffsets& bounds) {
    auto* slot = AddPanelChild(parent, child);
    if (!slot) {
        return false;
    }
    if (!IsCanvasSlot(slot)) {
        DeletePanelChild(child);
        return false;
    }
    // Use the reference slot's anchors and alignment on the canvas.
    auto* layout = static_cast<std::byte*>(slot);
    std::memcpy(layout + 0x38, &bounds, sizeof(bounds));
    std::memcpy(layout + 0x48, static_cast<const std::byte*>(referenceSlot) + 0x48, 24);
    SynchronizeCanvasSlot(slot);
    return true;
}

void* CreateEquipmentWidget(void* window, void* model) {
    auto* world = ResolveNamedCall<void*(*)(void*, void*, int), kNamedGetWorldFromObject>()(nullptr, window, 0);
    if (!world) {
        world = ResolveNamedCall<void*(*)(), kNamedGetFieldWorld>()();
    }
    return world ? ResolveNamedCall<void*(*)(void*, void*, std::uint64_t), kNamedCreateWidgetInWorld>()(
        world, Field<void*>(model, 0x10), 0) : nullptr;
}

// UE4.26 FGeometry. Tick-space render transforms include the desktop origin,
// menu scale, and row movement. The equipment list and titles are axis aligned.
struct PickerGeometry {
    Size size;
    float layoutScale;
    Size absolute, position;
    float scaleX, skewX, skewY, scaleY;
    float x, y;
    std::uint32_t flags;

    bool Ready() const {
        return size.width > 0 && size.height > 0 && scaleX > 0 && scaleY > 0;
    }
};
static_assert(sizeof(PickerGeometry) == 56);

struct PickerLayout {
    void* geometry;
    void* prepass;
    void* desired;
    void* clipping;
    void* setPivot;
    void* translate;
    void* setShrink;
    void* setWrap;
    void* setMinimum;
    void* setColor;
    void* setBottomColor;
    int shrink, wrap, minimum;

    explicit PickerLayout(void* label)
        : geometry(modular_outfit::FindNativeFunction(label, "GetTickSpaceGeometry", sizeof(PickerGeometry))),
          prepass(modular_outfit::FindNativeFunction(label, "ForceLayoutPrepass", 0)),
          desired(modular_outfit::FindNativeFunction(label, "GetDesiredSize", sizeof(Size))),
          clipping(modular_outfit::FindNativeFunction(label, "SetClipping", 1)),
          setPivot(modular_outfit::FindNativeFunction(label, "SetRenderTransformPivot", sizeof(Size))),
          translate(modular_outfit::FindNativeFunction(label, "SetRenderTranslation", sizeof(Size))),
          setShrink(modular_outfit::FindNativeFunction(label, "SetAutoShrinkText", 1)),
          setWrap(modular_outfit::FindNativeFunction(label, "SetAutoWrapText", 1)),
          setMinimum(modular_outfit::FindNativeFunction(label, "SetMinDesiredWidth", sizeof(float))),
          setColor(modular_outfit::FindNativeFunction(label, "SetColorAndOpacity", sizeof(SlateColor))),
          setBottomColor(modular_outfit::FindNativeFunction(label, "SetBottomColorAndOpacity", sizeof(SlateColor))) {
        auto* type = Field<void*>(label, 0x10);
        shrink = unreal::Offset(unreal::Property(type, "AutoShrinkText", true), 1);
        wrap = unreal::Offset(unreal::Property(type, "AutoWrapText", true), 1);
        minimum = unreal::Offset(unreal::Property(type, "MinDesiredWidth", true), sizeof(float));
    }

    bool Ready() const {
        return geometry && prepass && desired && clipping && setPivot && translate && setShrink && setWrap && setMinimum &&
               shrink >= 0 && wrap >= 0 && minimum >= 0;
    }

    PickerGeometry Bounds(void* widget) const {
        PickerGeometry result{};
        modular_outfit::ProcessEvent(widget, geometry, &result);
        return result;
    }

    void SetLimits(void* label, std::uint8_t autoShrink, std::uint8_t autoWrap, float minWidth) const {
        if (Field<std::uint8_t>(label, shrink) != autoShrink)
            modular_outfit::ProcessEvent(label, setShrink, &autoShrink);
        if (Field<std::uint8_t>(label, wrap) != autoWrap)
            modular_outfit::ProcessEvent(label, setWrap, &autoWrap);
        if (Field<float>(label, minimum) != minWidth)
            modular_outfit::ProcessEvent(label, setMinimum, &minWidth);
    }

    void Fit(PickerName& name, void* label, float available) const {
        // EndTextBlock clamps its desired size when AutoShrinkText is on.
        // Restore all three settings before the cell can be painted or reused.
        const auto autoShrink = Field<std::uint8_t>(label, shrink);
        const auto autoWrap = Field<std::uint8_t>(label, wrap);
        const auto minWidth = Field<float>(label, minimum);
        SetLimits(label, 0, 0, 0);
        const auto measure = [&](const std::wstring& text) {
            SetLabelText(label, text);
            modular_outfit::ProcessEvent(label, prepass, nullptr);
            Size result{};
            modular_outfit::ProcessEvent(label, desired, &result);
            return result.width;
        };
        name.width = measure(name.full);
        const auto idle = outfit_ticker::Shorten(name.full, name.width, available, measure);
        SetLimits(label, autoShrink, autoWrap, minWidth);
        SetLabelText(label, idle);
        name.available = name.width > 0 ? available : 0;
    }
};

void PickerName::Stop() {
    motion = {};
    if (!clip) return;
    if (auto* text = TrackedWeakObject(label))
        ResolveNamedCall<void(*)(void*, float), kNamedSetRenderOpacity>()(text, opacity);
    if (auto* panel = TrackedWeakObject(clip)) DeletePanelChild(panel);
    clip = moving = 0;
}

void ClearPickerNames() {
    for (auto& name : outfitList.names) name.Stop();
    outfitList.names.clear();
}

// Keep the original title in place for layout. Only the full-width copy
// moves, inside a non-interactive clip on the same cell.
bool StartPickerTicker(void* window, PickerName& name, void* label, const PickerGeometry& box,
                       const PickerLayout& layout) {
    auto* row = TrackedWeakObject(name.row);
    void* canvas = nullptr;
    auto* widget = label;
    for (int depth = 0; widget && depth < 8; ++depth) {
        auto* slot = Field<void*>(widget, 0x28);
        widget = slot ? Field<void*>(slot, 0x28) : nullptr;
        if (IsCanvasSlot(slot)) {
            canvas = widget;
            break;
        }
    }
    if (!canvas || !row) return false;
    const auto parent = layout.Bounds(canvas);
    if (!parent.Ready()) return false;
    auto* copy = CreateEquipmentWidget(window, row);
    auto* title = copy ? FindWidget(copy, "Txt_Title") : nullptr;
    if (!title) return false;
    auto* clip = ResolveNamedCall<void*(*)(void*, void*, std::uint64_t, unsigned), kNamedCreateWidgetObject>()(
        canvas, Field<void*>(canvas, 0x10), 0, 0x01000000);
    if (!clip) return false;
    // New CanvasPanel slots default to top-left anchors and zero alignment.
    const auto attach = [](void* panel, void* child, CanvasOffsets bounds) {
        auto* slot = AddPanelChild(panel, child);
        if (!IsCanvasSlot(slot)) {
            if (slot) DeletePanelChild(child);
            return false;
        }
        ResolveNamedCall<void(*)(void*, const CanvasOffsets*), kNamedSetCanvasOffsets>()(slot, &bounds);
        return true;
    };
    if (!attach(canvas, clip, {(box.x - parent.x) / parent.scaleX, (box.y - parent.y) / parent.scaleY,
                               name.available, box.size.height})) return false;
    Size origin{};
    modular_outfit::ProcessEvent(clip, layout.setPivot, &origin);
    SetWidgetScale(clip, {box.scaleY / parent.scaleX, box.scaleY / parent.scaleY});
    std::uint8_t clipToBounds = 1;
    modular_outfit::ProcessEvent(clip, layout.clipping, &clipToBounds);
    SetVisibility(clip, kHitTestInvisible);
    DeletePanelChild(title);
    if (!attach(clip, title, {0, 0, name.width + 1, box.size.height})) {
        DeletePanelChild(clip);
        return false;
    }
    layout.SetLimits(title, 0, 0, 0);
    SetWidgetScale(title, {1, 1});
    SetLabelText(title, name.full);
    // The detached title misses the row's selection animation. Match the
    // white highlight on both ends of the text gradient, only on this copy.
    auto white = kSlateWhite;
    modular_outfit::ProcessEvent(title, layout.setColor, &white);
    if (layout.setBottomColor) modular_outfit::ProcessEvent(title, layout.setBottomColor, &white);
    SetVisibility(title, kHitTestInvisible);
    SetTrackedWeakObject(name.clip, clip);
    SetTrackedWeakObject(name.moving, title);
    name.opacity = Field<float>(label, 0xC4);
    ResolveNamedCall<void(*)(void*, float), kNamedSetRenderOpacity>()(label, 0.0f);
    return true;
}

void TickPickerNames(void* window) {
    if (!window) {
        ClearPickerNames();
        return;
    }
    auto* list = EquipmentPickerList(window);
    if (!list || Field<std::uint8_t>(window, 0x590) != 0x23 || outfitList.refreshing) {
        for (auto& name : outfitList.names) name.Stop();
        return;
    }
    if (!modular_outfit::Available()) return;
    DWORD process{};
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    // Follow the same native selection as the blue highlight, including
    // settings and palette rows that leave the FITS Info selection unchanged.
    const int selected = process == GetCurrentProcessId() ? outfitList.highlight.selected : -1;
    const auto now = GetTickCount64();
    for (auto& name : outfitList.names) {
        auto* label = TrackedWeakObject(name.label);
        if (!label) {
            name.Stop();
            continue;
        }
        static const PickerLayout layout(label);
        if (!layout.Ready()) return;
        const auto box = layout.Bounds(label);
        if (!box.Ready()) {
            name.Stop();
            continue;
        }
        float available = box.size.width * box.scaleX / box.scaleY;
        const float limit = Field<float>(label, layout.minimum);
        if (Field<std::uint8_t>(label, layout.shrink) && limit > 0)
            available = std::min(available, limit);
        if (std::abs(name.available - available) > 0.5f) {
            name.Stop();
            layout.Fit(name, label, available);
        }
        if (name.width <= name.available) continue;
        // A recycled cell can retain its old index until the next setup callback.
        auto* row = name.index == selected ? TrackedWeakObject(name.row) : nullptr;
        const bool highlighted = row && layout.setColor &&
            row == ResolveNamedCall<void*(*)(void*, int), kNamedGetListRow>()(list, selected);
        const auto offset = name.motion.Offset(highlighted, name.width - name.available, now);
        if (!offset) {
            if (name.clip) name.Stop();
            continue;
        }
        if (!name.clip && !StartPickerTicker(window, name, label, box, layout)) {
            name.Stop();
            continue;
        }
        if (auto* title = TrackedWeakObject(name.moving)) {
            Size translation{-*offset, 0};
            modular_outfit::ProcessEvent(title, layout.translate, &translation);
        } else name.Stop();
    }
}

void UpdateOutfitOrbit(void* window) {
    auto* orbit = Field<void*>(window, 0x510); // MemberEquipList
    auto* accessory = orbit ? FindWidget(orbit, "Equip_03") : nullptr;
    const auto player = SelectedPlayer(window);
    if (orbit && player == player_roster::zack) {
        if (auto* armor = FindWidget(orbit, "Equip_02"))
            SetText(FindWidget(armor, "Txt_Title"), guest_equipment::LockedGearName(player, kArmor));
        if (accessory)
            SetText(FindWidget(accessory, "Txt_Title"), guest_equipment::LockedGearName(player, kAccessories));
    }
    auto* slot = accessory ? Field<void*>(accessory, 0x28) : nullptr;
    if (!IsCanvasSlot(slot)) {
        return;
    }
    auto* canvas = Field<void*>(slot, 0x28);
    if (!canvas) {
        return;
    }

    static std::uint64_t owner{};
    static std::uint64_t rowHandle{};
    static std::uint64_t effectHandle{};
    auto* row = ResolveResolveWeakObject()(&rowHandle);
    if (ResolveResolveWeakObject()(&owner) != canvas || !row) {
        // Construct the stock MemberEquipList_Cell class through CreateWidget so
        // Unreal initializes its widget tree, materials, and native text style.
        row = CreateEquipmentWidget(window, accessory);
        if (!row) {
            return;
        }

        auto bounds = Field<CanvasOffsets>(slot, 0x38);
        bounds.left += 67.0f;
        bounds.top += 76.0f;
        if (!AttachCanvasChild(canvas, row, slot, bounds)) {
            return;
        }
        for (const auto* name : {"AbilityName", "Materia_ListNew2", "Line1", "SelectRing1", "SelectRing2"}) {
            SetVisibility(FindWidget(row, name), kCollapsed);
        }
        SetCostumeIcon(FindWidget(row, "Icon_Item"));
        SetVisibility(row, kHitTestInvisible);
        ResolveSetWeakObject()(&owner, canvas);
        ResolveSetWeakObject()(&rowHandle, row);
        Log("FITS row added to the native equipment orbit\r\n");

        orbitFlashPlayer = kNoPlayer;
        orbitFlashStarted = 0;
        effectHandle = 0;
        // The blue streak is a separate image in the Accessory effect panel.
        auto* effectPanel = FindWidget(orbit, "Pnl_Effect3");
        auto* effectSlot = effectPanel ? Field<void*>(effectPanel, 0x28) : nullptr;
        if (IsCanvasSlot(effectSlot)) {
            if (auto* copy = CreateEquipmentWidget(window, orbit)) {
                auto* panel = FindWidget(copy, "Pnl_Effect3");
                auto* image = FindWidget(copy, "Effect_2");
                if (panel && image) {
                    DeletePanelChild(panel);
                    auto effectBounds = Field<CanvasOffsets>(effectSlot, 0x38);
                    effectBounds.left += 67.0f;
                    effectBounds.top += 76.0f;
                    if (AttachCanvasChild(canvas, panel, effectSlot, effectBounds)) {
                        SetVisibility(panel, kHitTestInvisible);
                        SetVisibility(image, kHitTestInvisible);
                        ResolveNamedCall<void(*)(void*, float), kNamedSetRenderOpacity>()(image, 0.0f);
                        ResolveSetWeakObject()(&effectHandle, image);
                    }
                }
            }
        }
    }
    // Follow the Accessory cell's native translation and color tracks.
    const auto translation = Field<Size>(accessory, 0x90);
    auto* rowTranslation = reinterpret_cast<Size*>(static_cast<std::byte*>(row) + 0x90);
    if (rowTranslation->width != translation.width || rowTranslation->height != translation.height) {
        *rowTranslation = translation;
        ResolveNamedCall<void(*)(void*), kNamedInvalidateWidget>()(row);
    }
    using LinearColor = std::array<float, 4>;
    constexpr std::size_t kColorAndOpacity = 0x110;
    const bool locked = IsMainMenuFitChangeLocked();
    auto color = Field<LinearColor>(accessory, kColorAndOpacity);
    if (locked) {
        color[3] *= 0.45f;
    }
    if (Field<LinearColor>(row, kColorAndOpacity) != color) {
        ResolveNamedCall<void(*)(void*, const LinearColor*), kNamedSetPickerRowColor>()(row, &color);
    }
    if (auto* effect = ResolveResolveWeakObject()(&effectHandle)) {
        // The cloned brush uses the stock streak. Give the FIT row its own
        // finite fade because the accessory animation does not own this widget.
        const auto now = GetTickCount64();
        if (player != orbitFlashPlayer) {
            orbitFlashStarted = orbitFlashPlayer < kPlayerCount && player < kPlayerCount ? now : 0;
            orbitFlashPlayer = player;
        }
        // The FIT row is fourth in the top-to-bottom equipment sequence.
        constexpr ULONGLONG kFitsFlashDelayMs = 165;
        constexpr float kFlashRiseMs = 45.0f;
        constexpr float kFlashFadeMs = 210.0f;
        constexpr float kFlashPeakOpacity = 0.5f;
        float opacity = 0.0f;
        if (!locked && orbitFlashStarted && now - orbitFlashStarted >= kFitsFlashDelayMs) {
            const auto elapsed = static_cast<float>(now - orbitFlashStarted - kFitsFlashDelayMs);
            const float rise = elapsed / kFlashRiseMs;
            const float fade = 1.0f - (elapsed - kFlashRiseMs) / kFlashFadeMs;
            opacity = kFlashPeakOpacity * std::clamp(std::min(rise, fade), 0.0f, 1.0f);
        }
        if (Field<float>(effect, 0xC4) != opacity) {
            ResolveNamedCall<void(*)(void*, float), kNamedSetRenderOpacity>()(effect, opacity);
        }
    }
    SetOutfitName(window, FindWidget(row, "Txt_Title"));
}

void RefreshOutfitOrbit() {
    const auto resolve = ResolveResolveWeakObject();
    auto* window = resolve(&equipmentOrbitWindow);
    if (!window || resolve(&fitsFocusWindow) != window) {
        fitsFocusWindow = 0;
        restoreFitsFocus = false;
        if (window) {
            ResolveSetWeakObject()(&fitsFocusWindow, window);
        }
    }
    if (window) {
        const auto state = Field<std::uint8_t>(window, 0x590);
        auto& categoryIndex = *reinterpret_cast<int*>(static_cast<std::byte*>(window) + 0x7B4);
        if (state == 4) {
            restoreFitsFocus = resolve(&outfitCategoryWindow) == window;
            if (restoreFitsFocus && categoryIndex == kOutfits) {
                categoryIndex = kAccessories;
            }
        } else if ((state == 15 || state == 16) && restoreFitsFocus &&
                   categoryIndex == kAccessories) {
            // The closing transition reads this index before notifying the
            // category handler. Keep the stock index during Materia editing.
            categoryIndex = kOutfits;
        } else if (state < 9 || state > 16) {
            if (restoreFitsFocus && categoryIndex == kOutfits) {
                categoryIndex = kAccessories;
            }
            restoreFitsFocus = false;
        }
        // Both the party overview and the selected member's equipment categories show the orbit.
        if (state == 2 || state == 4) {
            UpdateOutfitOrbit(window);
            return;
        }
    }
    orbitFlashPlayer = kNoPlayer;
    orbitFlashStarted = 0;
}

std::string NormalizePortraitPath(std::string path) {
    if (path.compare(0, 8, "/FF7RML/") == 0 || path.find(':') != std::string::npos) {
        return {};
    }
    // Older registrations can supply a package path without the object name.
    const auto leaf = path.find_last_of('/');
    if (leaf != std::string::npos && leaf + 1 < path.size() &&
        path.find('.', leaf + 1) == std::string::npos) {
        path += "." + path.substr(leaf + 1);
    }
    return path;
}

std::string CustomPortraitPath(std::size_t custom) {
    if (!custom || custom > importedOutfits.size()) {
        return {};
    }
    return NormalizePortraitPath(importedOutfits[custom - 1].portraitPath);
}

void SetFitShopPortrait(void* panel, std::size_t outfitIndex) {
    if (!panel || outfitIndex >= importedOutfits.size()) {
        return;
    }
    const auto& outfit = importedOutfits[outfitIndex];
    const auto path = NormalizePortraitPath(ignoreIncludedPortraits ? outfit.portraitPath : outfit.shopPortraitPath);
    // Shop_ItemInfo uses Billboard_Item for its item artwork.
    auto* billboard = FindWidget(panel, "Billboard_Item");
    if (!billboard) {
        Log("FITS shop portrait: billboard unavailable\r\n");
        return;
    }
    auto* artwork = path.empty() ? nullptr : LoadOutfitArtwork(path);
    // The details panel refreshes every frame. Keep the current brush intact
    // so the billboard's fade can finish after the selection changes.
    constexpr std::size_t kBrushResource = 0x200 + 0x48;
    if (artwork && (Field<void*>(billboard, kBrushResource) == artwork ||
                    SetBillboardTexture(billboard, artwork, {512.0f, 512.0f}, true))) {
        ResolveNamedCall<void(*)(void*, float), kNamedSetRenderOpacity>()(billboard, 1.0f);
        SetVisibility(billboard, kHitTestInvisible);
        return;
    }
    // The native item backing a FIT is a Companion Card. Its outfit
    // illustration would identify a different product.
    SetVisibility(billboard, kCollapsed);
}

bool IsEmbeddedPortrait(std::string_view name) {
    return name == "SHINRAS_HERO" || name == "ZACK_FIRST_CLASS" || name.rfind("LOVELESS_", 0) == 0;
}

std::string OutfitPortraitPath(const OutfitChoice& choice) {
    if (choice.custom) {
        return CustomPortraitPath(choice.custom);
    }
    const auto* costume = FindCostume(CloudFitSpec(choice.spec));
    if (costume && !vanillaPortraitPaths[costume - kCostumeLabels].empty()) {
        return vanillaPortraitPaths[costume - kCostumeLabels];
    }
    if (!costume || !costume->portrait[0]) {
        return {};
    }
    if (IsEmbeddedPortrait(costume->portrait)) return costume->portrait;
    const auto sprite = std::string("U_Com_ChangeClothes_") + costume->portrait + "_Sprite";
    return "/Game/Menu/Billboard/Common/" + sprite + "." + sprite;
}

void* LoadOutfitPortrait(const OutfitChoice& choice, const std::string& path, void* worldContext = nullptr) {
    // Honor VanillaPortraits.json, even for LOVELESS. A missing override pack
    // can still fall back to the PNG supplied by the DLL.
    if (!IsEmbeddedPortrait(path)) {
        auto* artwork = LoadOutfitArtwork(path);
        if (artwork || choice.custom) return artwork;
    }
    const auto* costume = FindCostume(choice.spec);
    if (!costume || !IsEmbeddedPortrait(costume->portrait) || !modular_outfit::Available()) return nullptr;

    // A brush holds the texture while visible. Re-import it if Unreal collected it.
    static std::array<std::uint64_t, std::size(kCostumeLabels)> textures{};
    auto& handle = textures[costume - kCostumeLabels];
    if (handle) {
        if (auto* texture = TrackedWeakObject(handle)) return texture;
    }
    const auto png = ResourceBytes(FindResourceA(retrofitsModule, costume->portrait, MAKEINTRESOURCEA(10)));
    auto* texture = native_portrait::LoadEmbeddedTexture(png, modular_outfit::ProcessEvent, Log, worldContext);
    if (texture) SetTrackedWeakObject(handle, texture);
    else Log((std::string("Could not load embedded portrait: ") + costume->portrait + "\r\n").c_str());
    return texture;
}

// A Slate brush doesn't give the level streamer a mesh or a screen size.
// Request the full mip chain only while this portrait is on screen. Sprites
// still use the native billboard loader so their atlas coordinates survive.
void* PortraitStreaming::Texture(void* artwork, const std::string& path) {
    // A transient PNG import already has a single full-size level.
    if (!artwork || IsEmbeddedPortrait(path) || path.rfind("/RetroFITSNative/", 0) == 0) return nullptr;
    auto* type = Field<void*>(artwork, 0x10);
    if (unreal::Named(type, 0x18, "PaperSprite")) {
        artwork = weapon_appearance::ObjectProperty(artwork, "BakedSourceTexture");
        if (!artwork) return nullptr;
        type = Field<void*>(artwork, 0x10);
    }
    return unreal::Named(type, 0x18, "Texture2D") ? artwork : nullptr;
}

void PortraitStreaming::Request(void* artwork) {
    Release();
    if (!artwork) return;
    auto* type = Field<void*>(artwork, 0x10);
    auto* property = modular_outfit::FindProperty(type, "bForceMiplevelsToBeResident", "BoolProperty");
    resident = ReflectedBit::From(property);
    if (!resident.mask) return;
    auto& flags = static_cast<std::uint8_t*>(artwork)[resident.offset];
    if (flags & resident.mask) return; // Leave pre-existing residency requests alone.
    SetTrackedWeakObject(texture, artwork);
    flags |= resident.mask;
}

void SetOutfitPortrait(void* panel, const OutfitChoice& choice) {
    auto* billboard = FindWidget(panel, "MovieBillboard");
    if (!billboard) {
        return;
    }
    const auto path = OutfitPortraitPath(choice);
    if (path.empty()) {
        outfitList.streaming.Release();
        outfitList.portraitAsset = 0;
        SetBillboardImage(billboard, nullptr);
        SetOutfitVisibility(billboard, kCollapsed);
        return;
    }
    if (ResolveResolveWeakObject()(&outfitList.portraitWidget) != billboard) {
        ResolveSetWeakObject()(&outfitList.portraitWidget, billboard);
        outfitList.portraitScale = Field<Size>(billboard, 0x98);
        outfitList.portraitAsset = 0;
    }
    const auto asset = CostumeSpec(path.c_str());
    if (asset != outfitList.portraitAsset) {
        auto* artwork = LoadOutfitPortrait(choice, path);
        outfitList.streaming.Request(PortraitStreaming::Texture(artwork, path));
        const auto dimensions = OutfitArtworkSize(artwork);
        auto scale = outfitList.portraitScale;
        if (dimensions.width > 0 && dimensions.height > 0) {
            constexpr float frameAspect = 16.0f / 9.0f;
            const float aspect = dimensions.width / dimensions.height / frameAspect;
            scale.width *= std::min(aspect, 1.0f);
            scale.height *= std::min(1.0f / aspect, 1.0f);
        }
        SetWidgetScale(billboard, scale);
        if (SetBillboardTexture(billboard, artwork, dimensions)) {
            const auto detail = outfitList.streaming.texture ? " (requested full mips)" : "";
            Log(("FITS Info assigned portrait texture: " + path + detail + "\r\n").c_str());
        } else if (IsEmbeddedPortrait(path)) {
            SetOutfitVisibility(billboard, kCollapsed);
            return;
        } else {
            SetBillboardImage(billboard, path.c_str());
            if (choice.custom) {
                Log(("FITS Info used native artwork loader: " + path + "\r\n").c_str());
            }
        }
        outfitList.portraitAsset = asset;
    }
    SetOutfitVisibility(billboard, kHitTestInvisible);
}

void SetInfoScrollOffset(void* scroll, float offset) {
    *reinterpret_cast<float*>(static_cast<std::byte*>(scroll) + 0x868) = offset;
    if (auto* slate = Field<void*>(scroll, 0x870)) {
        ResolveNamedCall<void(*)(void*, float), kNamedSetSlateScrollOffset>()(slate, offset);
    }
}

auto GamepadStateReader() {
    static const auto getState = [] {
        const auto library = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return library ? reinterpret_cast<decltype(&XInputGetState)>(
            GetProcAddress(library, "XInputGetState")) : nullptr;
    }();
    return getState;
}

// Rebirth expands this into I/K keycaps on keyboard and a vertical
// right-stick glyph on a controller. The booth keeps its own bindings.
constexpr auto equipmentScrollHint = GameText(L"<button=RS-vert> Scroll");

void TickOutfitInfoScroll(FitInfoScroll& info, InfoPanel panel) {
    auto* scroll = ResolveResolveWeakObject()(&info.infoScroll);
    auto* slate = scroll ? Field<void*>(scroll, 0x870) : nullptr;
    const auto now = GetTickCount64();
    const auto elapsed = std::min(now - info.infoScrollTick, 50ULL);
    info.infoScrollTick = now;
    if (!slate || !elapsed) {
        return;
    }
    const float end = ResolveNamedCall<float(*)(void*), kNamedGetSlateScrollEnd>()(slate);
    const auto visibility = end > 0.0f ? kHitTestInvisible : kCollapsed;
    for (auto* handle : {&info.infoScrollTrack, &info.infoScrollThumb, &info.infoScrollPrompt}) {
        if (auto* widget = ResolveResolveWeakObject()(handle)) {
            if (ResolveNamedCall<std::uint8_t(*)(void*), kNamedGetWidgetVisibility>()(widget) != visibility) {
                SetVisibility(widget, visibility);
            }
        }
    }
    auto* track = ResolveResolveWeakObject()(&info.infoScrollTrack);
    auto* thumb = ResolveResolveWeakObject()(&info.infoScrollThumb);
    auto* trackSlot = track ? Field<void*>(track, 0x28) : nullptr;
    auto* slot = thumb ? Field<void*>(thumb, 0x28) : nullptr;
    if (end > 0.0f && trackSlot && slot) {
        const auto trackBounds = Field<CanvasOffsets>(trackSlot, 0x38);
        auto bounds = trackBounds;
        bounds.bottom = std::max(24.0f, bounds.bottom * bounds.bottom / (bounds.bottom + end));
        bounds.top += (trackBounds.bottom - bounds.bottom) *
            std::clamp(Field<float>(slate, 0x398) / end, 0.0f, 1.0f);
        const auto current = Field<CanvasOffsets>(slot, 0x38);
        if (std::abs(current.top - bounds.top) > 0.1f ||
            std::abs(current.bottom - bounds.bottom) > 0.1f) {
            ResolveNamedCall<void(*)(void*, const CanvasOffsets*), kNamedSetCanvasOffsets>()(slot, &bounds);
        }
    }
    DWORD foregroundProcess{};
    GetWindowThreadProcessId(GetForegroundWindow(), &foregroundProcess);
    if (foregroundProcess != GetCurrentProcessId()) {
        return;
    }
    const auto getState = GamepadStateReader();
    bool gamepadPrompt = info.infoScrollUsesGamepad;
    const bool equipment = panel == InfoPanel::Equipment;
    const int up = equipment ? 'I' : VK_PRIOR;
    const int down = equipment ? 'K' : VK_NEXT;
    float direction = (GetAsyncKeyState(down) < 0 ? 1.0f : 0.0f) -
                      (GetAsyncKeyState(up) < 0 ? 1.0f : 0.0f);
    if (direction != 0.0f) gamepadPrompt = false;
    if (direction == 0.0f && getState) {
        for (DWORD controller = 0; controller < XUSER_MAX_COUNT; ++controller) {
            XINPUT_STATE state{};
            if (getState(controller, &state) == ERROR_SUCCESS) {
                const auto& pad = state.Gamepad;
                auto& packet = info.infoScrollGamepadPackets[controller];
                const bool changed = packet != state.dwPacketNumber;
                packet = state.dwPacketNumber;
                const int axis = pad.sThumbRY;
                const int magnitude = std::abs(axis);
                if (changed &&
                    (pad.wButtons || pad.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD ||
                     pad.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD ||
                     std::abs(static_cast<int>(pad.sThumbLX)) > XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE ||
                     std::abs(static_cast<int>(pad.sThumbLY)) > XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE ||
                     std::abs(static_cast<int>(pad.sThumbRX)) > XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE ||
                     magnitude > XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE)) {
                    gamepadPrompt = true;
                }
                if (magnitude > XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE) {
                    gamepadPrompt = true;
                    direction = static_cast<float>(magnitude - XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE) /
                        (32768 - XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE) * (axis > 0 ? -1.0f : 1.0f);
                    break;
                }
            }
        }
    }
    if (gamepadPrompt != info.infoScrollUsesGamepad) {
        info.infoScrollUsesGamepad = gamepadPrompt;
        if (auto* prompt = ResolveResolveWeakObject()(&info.infoScrollPrompt)) {
            SetText(prompt, equipment ? equipmentScrollHint :
                gamepadPrompt ? GameText(L"<button=RS> Scroll") : GameText(L"[PgUp] [PgDn] Scroll"));
        }
    }
    if (end > 0.0f && direction != 0.0f) {
        const float offset = Field<float>(slate, 0x398);
        SetInfoScrollOffset(scroll, std::clamp(offset + direction * 0.65f * static_cast<float>(elapsed),
                                              0.0f, end));
    }
}

void* AttachInfoScroll(void* canvas, void* referenceSlot, const CanvasOffsets& viewport,
                       FitInfoScroll& info) {
    const auto getClass = Binding::getScrollBoxClass;
    auto* scrollClass = LoadInfoWidgetClass(canvas, L"/Script/UMG.ScrollBox", "ScrollBox",
                                          getClass);
    auto* scroll = scrollClass ? ResolveNamedCall<void*(*)(void*, void*, std::uint64_t, unsigned), kNamedCreateWidgetObject>()(
        canvas, scrollClass, 0, 0x01000000) : nullptr;
    if (!scroll || !AttachCanvasChild(canvas, scroll, referenceSlot, viewport)) {
        return nullptr;
    }
    // Use the same text scrolling and canvas indicator in both menus.
    static_cast<std::uint8_t*>(scroll)[0x829] = kCollapsed;
    SetVisibility(scroll, 0);
    ResolveSetWeakObject()(&info.infoScroll, scroll);
    return scroll;
}

void AttachInfoScrollIndicator(void* canvas, void* referenceSlot, const CanvasOffsets& bounds,
                               FitInfoScroll& info) {
    const auto getClass = Binding::getImageWidgetClass;
    if (auto* imageClass = LoadInfoWidgetClass(canvas, L"/Script/UMG.Image", "Image",
                                               getClass)) {
        for (auto* handle : {&info.infoScrollTrack, &info.infoScrollThumb}) {
            auto* image = ResolveNamedCall<void*(*)(void*, void*, std::uint64_t, unsigned), kNamedCreateWidgetObject>()(
                canvas, imageClass, 0, 0x01000000);
            if (image && AttachCanvasChild(canvas, image, referenceSlot, bounds)) {
                const bool isTrack = handle == &info.infoScrollTrack;
                ResolveNamedCall<void(*)(void*, int), kNamedSetCanvasLayer>()(Field<void*>(image, 0x28), isTrack ? 10 : 11);
                ResolveNamedCall<void(*)(void*, float), kNamedSetRenderOpacity>()(image, isTrack ? 0.20f : 0.85f);
                SetVisibility(image, kCollapsed);
                ResolveSetWeakObject()(handle, image);
            }
        }
    }
}

void* CreateOutfitInfoScroll(void* window, void* panel, void* body) {
    auto* bodySlot = Field<void*>(body, 0x28);
    auto* textGroup = bodySlot ? Field<void*>(bodySlot, 0x28) : nullptr;
    auto* groupSlot = textGroup ? Field<void*>(textGroup, 0x28) : nullptr;
    if (!IsCanvasSlot(groupSlot)) {
        return nullptr;
    }
    auto* canvas = Field<void*>(groupSlot, 0x28);
    auto* canvasSlot = canvas ? Field<void*>(canvas, 0x28) : nullptr;
    if (!IsCanvasSlot(canvasSlot)) {
        return nullptr;
    }
    const auto group = Field<CanvasOffsets>(groupSlot, 0x38);
    const auto frame = Field<CanvasOffsets>(canvasSlot, 0x38);
    constexpr float titleHeight = 40.0f;
    constexpr float inset = 16.0f;
    constexpr float footerHeight = 36.0f;
    const float top = group.top + titleHeight;
    if (frame.right <= group.left + inset + 8.0f ||
        frame.bottom <= top + inset + footerHeight + 24.0f) {
        return nullptr;
    }

    auto* copy = CreateEquipmentWidget(window, panel);
    auto* text = copy ? Field<void*>(copy, 0x3D8) : nullptr;
    if (!text) {
        return nullptr;
    }
    const CanvasOffsets viewport{group.left, top, frame.right - group.left - inset - 8.0f,
                                 frame.bottom - top - inset - footerHeight};
    auto* scroll = AttachInfoScroll(canvas, groupSlot, viewport, outfitList);
    if (!scroll) {
        return nullptr;
    }
    DeletePanelChild(text);
    if (!AddPanelChild(scroll, text)) {
        DeletePanelChild(scroll);
        outfitList.infoScroll = 0;
        return nullptr;
    }
    SetVisibility(text, kHitTestInvisible);
    ResolveSetWeakObject()(&outfitList.infoText, text);
    if (auto* prompt = Field<void*>(copy, 0x3D0)) {
        // Give the hint its own fixed row below the clipped description.
        DeletePanelChild(prompt);
        const CanvasOffsets promptBounds{group.left, top + viewport.bottom + 6.0f,
                                         viewport.right, 26.0f};
        if (AttachCanvasChild(canvas, prompt, groupSlot, promptBounds)) {
            ResolveNamedCall<void(*)(void*, int), kNamedSetCanvasLayer>()(Field<void*>(prompt, 0x28), 10);
            SetText(prompt, equipmentScrollHint);
            SetWidgetScale(prompt, {0.78f, 0.78f});
            SetVisibility(prompt, kHitTestInvisible);
            ResolveSetWeakObject()(&outfitList.infoScrollPrompt, prompt);
        }
    }
    const CanvasOffsets barBounds{frame.right - inset - 5.0f, top, 5.0f, viewport.bottom};
    AttachInfoScrollIndicator(canvas, groupSlot, barBounds, outfitList);
    return text;
}

template<class CloneText>
void SetFitInfoText(void* body, FitInfoScroll& info, const std::wstring& text,
                    const std::vector<InfoDescriptionRange>& descriptions, CloneText cloneText) {
    if (!body) return;
    const auto resolve = ResolveResolveWeakObject();
    auto* scroll = resolve(&info.infoScroll);
    const auto fullScale = Field<Size>(body, 0x98);
    const auto set = [&](void* widget, std::wstring_view part, bool small) {
        const std::wstring value(part);
        const int count = static_cast<int>(value.size() + 1);
        SetText(widget, {value.c_str(), count, count});
        if (widget != body) {
            SetWidgetScale(widget, small ? Size{fullScale.width * 0.8f, fullScale.height * 0.8f} : fullScale);
            ResolveNamedCall<void(*)(void*, Size), kNamedSetWidgetPivot>()(widget, {0.0f, 0.0f});
        }
        SetVisibility(widget, kHitTestInvisible);
    };
    const auto collapseRemaining = [&](std::size_t used) {
        for (; used < info.infoTextRuns.size(); ++used) {
            SetVisibility(resolve(&info.infoTextRuns[used]), kCollapsed);
        }
    };
    if (!scroll || descriptions.empty()) {
        collapseRemaining(0);
        set(body, text, false);
        return;
    }
    std::size_t used = 0;
    const auto add = [&](std::wstring_view part, bool small) {
        if (part.empty()) return true;
        auto* widget = used < info.infoTextRuns.size() ? resolve(&info.infoTextRuns[used]) : nullptr;
        if (!widget) {
            widget = cloneText();
            if (!widget) return false;
            DeletePanelChild(widget);
            if (!AddPanelChild(scroll, widget)) return false;
            if (used == info.infoTextRuns.size()) info.infoTextRuns.push_back(0);
            ResolveSetWeakObject()(&info.infoTextRuns[used], widget);
        }
        ++used;
        set(widget, part, small);
        return true;
    };
    std::wstring_view content = text;
    set(body, content.substr(0, descriptions.front().start - 1), false);
    auto end = descriptions.front().start;
    bool complete = true;
    for (const auto& range : descriptions) {
        if (end < range.start) complete = add(content.substr(end + 1, range.start - end - 2), false);
        if (!complete || !add(content.substr(range.start, range.length), true)) {
            complete = false;
            break;
        }
        end = range.start + range.length;
    }
    if (complete && end < content.size()) complete = add(content.substr(end + 1), false);
    collapseRemaining(complete ? used : 0);
    if (!complete) set(body, text, false);
}

bool UpdateOutfitEffectsPanel(void* window, int index) {
    const auto& choices = outfitList.options.choices;
    const bool valid = index >= 0 && static_cast<std::size_t>(index) < choices.size();
    if (!valid) {
        return true;
    }
    const bool cosmetic = outfitList.appearance || !choices[index].Selected();
    const auto* effects = cosmetic ? nullptr : OutfitEffects(choices[index]);
    const bool changed = outfitList.highlighted != index;
    outfitList.highlighted = index;
    UpdateOutfitListModifierPrompt(window);
    SetOutfitComparison(window, OutfitModifiersEnabled(outfitList.options.player) ? effects : nullptr,
                        cosmetic ? nullptr : &choices[index]);
    auto* panel = Field<void*>(window, 0x558); // EquipInfoDetail_Ability
    auto* title = panel ? Field<void*>(panel, 0x3D0) : nullptr;
    auto* body = panel ? Field<void*>(panel, 0x3D8) : nullptr;
    if (!title || !body) return false;
    auto* scrollText = ResolveResolveWeakObject()(&outfitList.infoText);
    if (!scrollText) {
        scrollText = CreateOutfitInfoScroll(window, panel, body);
    }
    SetOutfitVisibility(body, scrollText ? kCollapsed : kHitTestInvisible);
    if (changed) {
        if (auto* scroll = ResolveResolveWeakObject()(&outfitList.infoScroll)) {
            SetInfoScrollOffset(scroll, 0.0f);
        }
    }
    std::vector<InfoDescriptionRange> descriptions;
    const auto player = outfitList.options.player;
    auto portrait = PickerPreviewChoice(window, index);
    std::wstring description;
    if (cosmetic) {
        auto equipped = ActiveFit(player);
        if (!equipped.custom && !UsesModelOverride(equipped)) {
            if (const auto* pending = PendingOutfit(window, player)) equipped = *pending;
        }
        const auto name = ResolveGameText(EquippedOutfitText(equipped).data, body);
        if (!outfitList.appearance) {
            portrait = wardrobe.looks[player];
            description = L"Choose an unlocked outfit or variant to change your look.";
        } else if (portrait.Selected()) {
            description = L"Use this appearance even when you equip another outfit.";
        } else {
            description = L"Return to the equipped outfit's appearance.";
        }
        if (!portrait.Selected()) portrait = equipped;
        description += L"\n\nStats, Materia, and AP stay with the equipped FIT";
        if (!name.empty()) description += L" (" + name + L")";
        description += L".";
    } else {
        description = OutfitEffectText(choices[index], player, body, &descriptions);
    }
    if (description.empty()) {
        description = L"No outfit effects.";
    }

    const auto label = PickerOutfitText(index);
    constexpr std::size_t titleLimit = 32;
    const std::wstring_view fullLabel = label.data && label.count > 0 ?
        std::wstring_view(label.data, label.count - 1) : std::wstring_view{};
    if (fullLabel.size() > titleLimit) {
        const auto shortLabel = std::wstring(fullLabel.substr(0, titleLimit - 1)) + L"\u2026";
        const auto length = static_cast<int>(shortLabel.size() + 1);
        SetText(title, {shortLabel.c_str(), length, length});
        const auto prefix = std::wstring(fullLabel) + L"\n\n";
        description.insert(0, prefix);
        for (auto& range : descriptions) range.start += prefix.size();
    } else {
        SetText(title, label);
    }
    if (!scrollText || changed || description != outfitList.displayedInfo) {
        SetFitInfoText(scrollText ? scrollText : body, outfitList, description, descriptions, [&] {
            auto* copy = CreateEquipmentWidget(window, panel);
            return copy ? Field<void*>(copy, 0x3D8) : nullptr;
        });
        outfitList.displayedInfo = scrollText ? std::move(description) : std::wstring{};
    }
    SetText(FindWidget(panel, "Txt_Title"), cosmetic ? GameText(kOutfitAppearance) : GameText(L"FITS Info"));
    SetOutfitVisibility(Field<void*>(panel, 0x3C8), kCollapsed);
    SetOutfitVisibility(FindWidget(panel, "BonusTitleBox"), kCollapsed);
    SetOutfitPortrait(panel, portrait);
    SetOutfitVisibility(panel, scrollText ? kChildrenHitTestVisible : kHitTestInvisible);
    SetOutfitOpacity(panel, 1.0f);
    return true;
}

bool ShowOutfitDetails(void* window, std::uint8_t player, const OutfitChoice& choice) {
    auto description = OutfitEffectText(choice, player);
    if (description.empty()) {
        return false;
    }
    if (outfitDetails.panel && ResolveResolveWeakObject()(&outfitDetails.panel)) {
        return true;
    }
    std::wstring text = choice.label;
    text += L"\n\n";
    text += description;
    const auto count = static_cast<int>(text.size() + 1);
    const GameArray<wchar_t> message{text.data(), count, count};
    constexpr wchar_t equip[] = L"Equip";
    GameArray<wchar_t> labels[] = {GameText(equip), GameText(kCancel)};
    const GameArray<GameArray<wchar_t>> buttons{labels, 2, 2};
    auto* world = ResolveNamedCall<void*(*)(void*, void*, int), kNamedGetWorldFromObject>()(nullptr, window, 0);
    if (!world) {
        return false;
    }
    const auto show = ResolveNamedCall<void*(*)(void*, void*, const GameArray<wchar_t>*,
                               const GameArray<GameArray<wchar_t>>*, std::uint8_t), kNamedShowOptionDialog>();
    if (auto* panel = show(ResolveNamedCall<void*(*)(), kNamedGetDialogManager>()(), world, &message, &buttons, 2)) {
        ResolveSetWeakObject()(&outfitDetails.panel, panel);
        ResolveSetWeakObject()(&outfitDetails.window, window);
        outfitDetails.player = player;
        outfitDetails.choice = choice;
        Log("Opened FITS effects preview\r\n");
        return true;
    }
    return false;
}

bool StageOutfitAppearance(std::uint8_t player, const OutfitChoice& choice) {
    if (IsMainMenuFitChangeLocked() || !CanWearLook(player, choice)) return false;
    if (choice.Same(wardrobe.looks[player])) return true;
    if (choice.Selected()) {
        const auto appearance = LoadOutfitAppearance(choice);
        if (!appearance.mesh) {
            Log("Outfit appearance could not load. Keeping the previous look.\r\n");
            return false;
        }
        if (auto* actor = TrackedWeakObject(fitActors[player][0].actor)) {
            auto* body = Field<void*>(actor, 0x288);
            auto* mesh = body ? Field<void*>(body, legacyRuntime ? 0x518 : 0x508) : nullptr;
            if (mesh && Field<void*>(mesh, 0x88) != Field<void*>(appearance.mesh, 0x88)) {
                Log("Outfit appearance has an incompatible skeleton.\r\n");
                return false;
            }
        }
    }
    wardrobe.Confirm(player, choice);
    validateLoadedLook[player] = false;
    return true;
}

bool ConfirmOutfitAppearance(std::uint8_t player, const OutfitChoice& choice) {
    const bool changed = player < kPlayerCount && !choice.Same(wardrobe.looks[player]);
    if (!StageOutfitAppearance(player, choice)) return false;
    if (!changed) return true;
    // Rebuild both actors using the current costume slot. The FIT, its
    // progression, and any native story costume remain equipped.
    RefreshOutfitModel(player);
    Log(choice.Selected() ? "Confirmed outfit appearance\r\n" : "Matching equipped outfit\r\n");
    return true;
}

void PressEquipmentPickerRow(void* window, int index) {
    if (weapon_appearance::PressRow(window, index)) return;
    if (!IsOutfitList(window)) {
        guest_equipment::CategoryScope scope(Field<int>(window, 0x7B4));
        ResolveNamedCall<void(*)(void*, int), kNamedPressPicker>()(window, index);
        return;
    }
    if (const int choosing = outfitList.modularChoiceRow; choosing >= 0) {
        auto* picker = Field<void*>(window, 0x540);
        auto* list = picker ? Field<void*>(picker, 0x3D0) : nullptr;
        if (list && index >= 0 && index < modular_outfit::ChoiceCount(choosing) &&
            modular_outfit::ConfirmChoice(choosing, index)) {
            outfitList.modularChoiceRow = -1;
            ReturnToModularSetting(window, list, choosing);
        }
        return;
    }
    if (const int setting = modular_outfit::Row(index); setting >= 0) {
        auto* picker = Field<void*>(window, 0x540);
        if (auto* list = picker ? Field<void*>(picker, 0x3D0) : nullptr) {
            if (modular_outfit::MenuOptions()[setting].materials.empty()) {
                const int next = modular_outfit::MenuValue(setting) ? 0 : 1;
                if (modular_outfit::ConfirmChoice(setting, next)) {
                    ReturnToModularSetting(window, list, setting);
                    Log(next ? "Modular option hidden\r\n" : "Modular option shown\r\n");
                }
                return;
            }
            outfitList.modularChoiceRow = setting;
            outfitList.modularChoiceValue = modular_outfit::MenuValue(setting);
            RefreshOutfitList(window, list, outfitList.modularChoiceValue);
        }
        return;
    }
    if (index >= 0 && static_cast<std::size_t>(index) < outfitList.options.choices.size()) {
        if (const auto* family = PickerFamily(index); family && family->variants.size() == 1) {
            const auto& choice = outfitList.options.choices[index];
            modular_outfit::DiscoverForPicker(choice);
            if (!modular_outfit::IsChoice(choice)) outfitList.families[index].family.clear();
        }
        if (const auto* family = PickerFamily(index)) {
            auto* picker = Field<void*>(window, 0x540);
            auto* list = picker ? Field<void*>(picker, 0x3D0) : nullptr;
            if (list) {
                OutfitDialog variants{};
                variants.player = outfitList.options.player;
                if (family->variants.empty() && modular_outfit::IsChoice(outfitList.options.choices[index])) {
                    variants.choices.push_back(outfitList.options.choices[index]);
                } else if (family->variants.empty()) {
                    const auto& bare = outfitList.options.choices[index];
                    const auto* infantry = FindInfantryOutfit(bare.spec);
                    if (!infantry) return;
                    const auto helmet = CostumeSpec(infantry->helmet);
                    const auto slot = ResolveNamedCall<int(*)(std::uint8_t, std::uint64_t), kNamedFindCostumeVariant>()(variants.player, helmet);
                    AddOutfit(variants, bare.spec, bare.variant, L"Helmet Off");
                    const bool useNativeSlot = variants.player != 0 && slot > 0 && slot != bare.variant;
                    AddOutfit(variants, helmet, useNativeSlot ? slot : -1, L"Helmet On");
                } else {
                    for (const auto variant : family->variants) {
                        AddOutfit(variants, 0, 0, CustomLabel(importedOutfits[variant]).c_str(), variant + 1);
                    }
                }
                SortOutfitChoices(variants, Field<void*>(window, 0x520));
                outfitList.rootChoices = std::move(outfitList.options.choices);
                outfitList.options.choices = std::move(variants.choices);
                outfitList.openFamily = index;
                outfitList.highlighted = -1;
                RefreshOutfitList(window, list);
            }
            return;
        }
        const auto player = outfitList.options.player;
        const auto choice = outfitList.options.choices[index];
        if (outfitList.appearance) {
            if (!ConfirmOutfitAppearance(player, choice)) return;
            if (outfitList.openFamily >= 0) RefreshEquippedOutfitRow(window, index);
            else SwitchOutfitListMode(window, false);
            return;
        }
        if (!choice.Selected()) {
            SwitchOutfitListMode(window, true);
            return;
        }
        if (UpdateOutfitEffectsPanel(window, index) || !ShowOutfitDetails(window, player, choice)) {
            modular_outfit::EndPreview();
            QueueOutfitChange(window, player, choice);
            RefreshEquippedOutfitRow(window, index);
        }
    }
}

void ShowOutfitPicker(void* window, void* panel, void* picker, void* list);

template<const NamedNativeCall& StockSwitch>
void SwitchOutfitMember(void* window, int member) {
    if (!IsOutfitList(window)) {
        const bool weaponPicker = weapon_appearance::IsOpen(window);
        if (weaponPicker) weapon_appearance::ResetPicker();
        ResolveNamedCall<void(*)(void*, int), StockSwitch>()(window, member);
        if (weaponPicker) weapon_appearance::Attach(window);
        return;
    }

    // The category switch updates the party scene and attributes. The gear
    // picker switch also rebuilds an item inventory and changes picker state.
    SetOutfitComparison(window, nullptr);
    ResolveNamedCall<void(*)(void*, int), kNamedSwitchPickerMember>()(window, member);
    *reinterpret_cast<int*>(static_cast<std::byte*>(window) + 0x7B4) = kAccessories;
    SetOutfitListOptions(window, GetOutfitOptions(window, outfitList.appearance));
    outfitList.highlighted = -1;
    auto* picker = Field<void*>(window, 0x540);
    if (auto* list = picker ? Field<void*>(picker, 0x3D0) : nullptr) {
        ShowOutfitPicker(window, FindWidget(window, "Pnl_WeaponSelect"), picker, list);
        RefreshOutfitList(window, list);
    }
    Log("Outfit list refreshed for another party member\r\n");
}

template<class Refresh>
bool HandleOutfitShortcut(void* reply, void* event, const OutfitChoice& choice, Refresh refresh) {
    // Both menus receive remapped actions, including keyboard input. Ignore
    // repeats so holding a button never reverses a preference.
    const auto key = Field<std::uint64_t>(event, 0x18);
    const bool sort = key == CostumeSpec("Gamepad_FaceButton_Top");
    if (!sort && key != CostumeSpec("Gamepad_RightShoulder")) return false;
    if (!Field<std::uint8_t>(event, 0xA)) {
        if (sort) ToggleOutfitSort();
        if (sort || ToggleOutfitFavorite(choice)) refresh();
    }
    ResolveNamedCall<void(*)(void*), kNamedSetInputHandled>()(reply);
    return true;
}

void* EquipmentKeyDown(void* window, void* reply, void* geometry, void* event) {
    const auto key = Field<std::uint64_t>(event, 0x18);
    if (IsOutfitList(window) && Field<std::uint8_t>(window, 0x590) == 0x23 && CanReorderOutfits() &&
        HandleOutfitShortcut(reply, event, outfitList.options.choices[outfitList.highlight.selected],
                             [window] { ReorderOutfits(window); })) return reply;
    constexpr auto removeKey = Binding::removeInputKey;
    if ((!legacyRuntime && key == *At<const std::uint64_t*>(removeKey)) || key == CostumeSpec("G") ||
        key == CostumeSpec("Gamepad_FaceButton_Left")) {
        const bool inList = IsOutfitList(window);
        const bool onCategory = Field<std::uint8_t>(window, 0x590) == 4 &&
            ResolveResolveWeakObject()(&outfitCategoryWindow) == window;
        if (inList && outfitList.appearance) {
            ResolveNamedCall<void(*)(void*), kNamedSetInputHandled>()(reply);
            return reply;
        }
        if (inList || onCategory) {
            const auto player = inList ? outfitList.options.player : SelectedPlayer(window);
            if (player < kPlayerCount && !Field<std::uint8_t>(event, 0xA)) {
                fits_shop::ToggleModifiers(player);
                if (inList) {
                    UpdateOutfitEffectsPanel(window, outfitList.highlighted);
                } else {
                    if (auto* category = Field<void*>(window, 0x538)) {
                        UpdateModifierPrompt(Field<void*>(category, 0x3E8), player);
                    }
                    // The stats are recalculated after this key press. Previewing the worn FIT
                    // now would add its modifiers on top of the recalculated ones.
                    SetOutfitComparison(window, nullptr);
                }
            }
            ResolveNamedCall<void(*)(void*), kNamedSetInputHandled>()(reply);
            return reply;
        }
    }
    return ResolveNamedCall<void*(*)(void*, void*, void*, void*), kNamedEquipmentKeyDown>()(
        window, reply, geometry, event);
}

void UpdateOutfitListModifierPrompt(void* window) {
    auto* category = Field<void*>(window, 0x538);
    auto* prompt = category ? Field<void*>(category, 0x3E8) : nullptr;
    if (!prompt) return;
    if (outfitList.appearance) {
        if (ResolveNamedCall<std::uint8_t(*)(void*), kNamedGetWidgetVisibility>()(prompt) != kCollapsed)
            SetOutfitVisibility(prompt, kCollapsed);
        return;
    }
    if (ResolveNamedCall<std::uint8_t(*)(void*), kNamedGetWidgetVisibility>()(category) != kChildrenHitTestVisible) {
        SetOutfitVisibility(category, kChildrenHitTestVisible);
    }
    if (ResolveNamedCall<std::uint8_t(*)(void*), kNamedGetWidgetVisibility>()(prompt) != kHitTestInvisible) {
        SetOutfitVisibility(prompt, kHitTestInvisible);
    }
    if (Field<float>(category, 0xC4) != 1.0f) SetOutfitOpacity(category, 1.0f);
    if (Field<float>(prompt, 0xC4) != 1.0f) SetOutfitOpacity(prompt, 1.0f);
    const auto enabled = OutfitModifiersEnabled(outfitList.options.player);
    if (outfitList.displayedModifierState != enabled) {
        UpdateModifierPrompt(prompt, outfitList.options.player);
        outfitList.displayedModifierState = enabled;
    }
}

void ShowOutfitPickerLayout(void* window, void* panel, void* picker, void* list,
                            std::vector<VisibilityChange>& visibility,
                            std::vector<OutfitList::OpacityChange>& opacity) {
    const auto show = [&](void* widget, std::uint8_t value) { SetPickerVisibility(visibility, widget, value); };
    if (auto* category = Field<void*>(window, 0x538)) {
        show(Field<void*>(category, 0x3D0), kCollapsed);
        show(Field<void*>(category, 0x3E0), kCollapsed);
        show(Field<void*>(category, 0x3E8), kHitTestInvisible);
        show(category, kChildrenHitTestVisible);
    }
    show(FindWidget(window, "Pnl_MateriaSelect"), kCollapsed);
    show(panel, kChildrenHitTestVisible);
    show(picker, kChildrenHitTestVisible);
    for (const auto* name : {"Equip_RemoveBtn", "Txt_Title", "Txt_TitleValue", "ListBg2"}) {
        show(FindWidget(picker, name), kCollapsed);
    }
    show(list, 0);
    for (const auto* name : kStockGearDetailWidgets) {
        auto* detail = FindWidget(window, name);
        show(detail, kCollapsed);
        SetPickerOpacity(opacity, detail, 0.0f);
    }

    // The gear picker closes by fading these widgets. Outfit reuses the
    // same instances and keeps the party scene's camera.
    for (auto* widget : {panel, picker, list}) SetPickerOpacity(opacity, widget, 1.0f);
}

void ShowOutfitPicker(void* window, void* panel, void* picker, void* list) {
    ShowOutfitPickerLayout(window, panel, picker, list, outfitList.visibility, outfitList.opacity);
    UpdateOutfitListModifierPrompt(window);
    SetText(Field<void*>(window, 0x520), outfitList.appearance ? GameText(kOutfitAppearance) : GameText(kLabel));
}

void EnterOutfitList(void* window) {
    outfitList.highlighted = -1;
    outfitList.previousState = Field<std::uint8_t>(window, 0x590);
    outfitList.previousCategory = Field<int>(window, 0x7B4);
    ResolveSetWeakObject()(&outfitList.window, window);

    // Enter the picker input state while preserving the party scene.
    auto* bytes = static_cast<std::byte*>(window);
    *reinterpret_cast<std::uint8_t*>(bytes + 0x590) = 0x23;
    *reinterpret_cast<int*>(bytes + 0x7B4) = kAccessories;
    PlayEquipmentPickerAnimation(window, false);
}

bool OpenOutfitList(void* window, const OutfitDialog& options) {
    auto* picker = Field<void*>(window, 0x540);
    auto* list = picker ? Field<void*>(picker, 0x3D0) : nullptr;
    auto* panel = FindWidget(window, "Pnl_WeaponSelect");
    if (!list || !panel || options.choices.empty()) {
        return false;
    }

    outfitList.streaming.Release();
    ClearPickerNames();
    outfitList = {};
    SetOutfitListOptions(window, options);
    EnterOutfitList(window);
    FindOutfitFooter();
    ShowOutfitPicker(window, panel, picker, list);
    RefreshOutfitList(window, list);
    Log("Outfit list opened in the party scene\r\n");
    return true;
}

void PressCategory(void* window, int index) {
    if (IsOutfitList(window)) {
        return;
    }
    if (index != kOutfits) {
        if (weapon_appearance::IsOpen(window)) return;
        {
            guest_equipment::CategoryScope scope(index);
            ResolveNamedCall<void(*)(void*, int), kNamedPressCategory>()(window, index);
        }
        if (index == kWeapon) weapon_appearance::Attach(window);
        return;
    }
    if (IsMainMenuFitChangeLocked()) {
        return;
    }

    // Match the stock category handler's busy-state and member checks.
    const auto state = Field<std::uint8_t>(window, 0x590);
    constexpr std::uint64_t blockedStates = 0x71C700180;
    const int member = Field<int>(window, 0x7A0);
    const bool busy = legacyRuntime ? state != 4
        : state == 6 || (state <= 0x22 && ((blockedStates >> state) & 1));
    if (busy ||
        Field<std::uint8_t>(window, 0x7D7) || member < 0 ||
        member >= Field<int>(window, 0x5A8)) {
        return;
    }

    auto world = ResolveNamedCall<void*(*)(void*, void*, int), kNamedGetWorldFromObject>()(nullptr, window, 0);
    if (!world) {
        Log("Outfits panel could not resolve the game world\r\n");
        return;
    }

    auto manager = ResolveNamedCall<void*(*)(), kNamedGetDialogManager>()();
#ifdef REBIRTH_NATIVE_PICKER
    if (OpenCostumePicker(manager, world)) {
        return;
    }
#endif

    auto next = GetOutfitOptions(window);
    if (OpenOutfitList(window, next)) {
        return;
    }
    SortOutfitChoices(next, Field<void*>(window, 0x520));
    if (next.choices.size() > kMaxOutfitChoices) {
        next.choices.resize(kMaxOutfitChoices);
    }
    const int choices = static_cast<int>(next.choices.size());
    GameArray<wchar_t> labels[kMaxOutfitChoices + 1]{};
    for (int i = 0; i < choices; ++i) {
        labels[i] = OutfitText(next.choices[i]);
    }
    const bool hasAlternates = choices > 1;
    const auto message = hasAlternates ? GameText(kChooseOutfit) : GameText(kNoOutfits);
    const int buttonCount = hasAlternates ? choices + 1 : 1;
    labels[buttonCount - 1] = hasAlternates ? GameText(kCancel) : GameText(kOkay);
    const GameArray<GameArray<wchar_t>> buttons{labels, buttonCount, buttonCount};
    const auto show = ResolveNamedCall<void*(*)(void*, void*, const GameArray<wchar_t>*,
                                 const GameArray<GameArray<wchar_t>>*, std::uint8_t), kNamedShowOptionDialog>();
    constexpr std::uint8_t pauseMenu = 2;
    const auto panel = show(manager, world, &message, &buttons, pauseMenu);
    if (!panel) {
        Log("Native message window returned no panel\r\n");
        return;
    }
    if (hasAlternates) {
        ResolveSetWeakObject()(&next.panel, panel);
        ResolveSetWeakObject()(&next.window, window);
        outfitDialog = next;
        Log("Outfit selection opened\r\n");
    }
}

// UEndCostumeMenu uses stock item IDs for both its gallery and its story
// callbacks. Appended rows keep their custom identity by index, and carry
// the corresponding stock item through the native confirmation.
struct ChangingRoomList {
    std::uint64_t menu{};
    std::uint64_t list{};
    std::uint64_t guide{};
    int guideTextOffset{-1};
    int guideIndex{-1};
    std::wstring originalGuide;
    std::wstring displayedGuide;
    std::uint8_t player{kNoPlayer};
    bool allowLooks{};
    std::vector<changing_room::Row> rows;
    std::vector<std::uint64_t> visibleTextures;
    std::unordered_map<std::uint64_t, PortraitStreaming> streaming;

    void ReleasePortraits() {
        for (auto& entry : streaming) entry.second.Release();
        streaming.clear();
        visibleTextures.clear();
    }
};

ChangingRoomList changingRoom;
int changingRoomBuildPlayer = -1;

struct ChangingRoomInfo : FitInfoScroll {
    std::uint64_t menu{};
    std::uint64_t backdropSlot{};
    CanvasOffsets backdropBounds{};
    CanvasOffsets expandedBounds{};
    std::array<std::byte, 24> backdropAnchors{};
    std::uint64_t panelSlot{};
    int index{-1};
    bool expanded{};
};
ChangingRoomInfo changingRoomInfo;

const std::uint64_t* WidgetName(const char* label) {
    // The lookup helpers use the name only for the duration of the native call.
    static thread_local std::uint64_t name;
    name = CostumeSpec(label);
    return &name;
}

void RunBoothCommand(void* menu, int index, const changing_room::Command& command);
void UpdateBoothGuide(void* menu);

void TickBoothPortraits(void* menu) {
    auto& room = changingRoom;
    if (!menu || Field<int>(menu, 0x418) != 4) {
        if (!room.streaming.empty()) room.ReleasePortraits();
        return;
    }
    auto* list = TrackedWeakObject(room.list);
    // UEndScrollBox::SetDesiredCount stores the viewport count at 0x83C
    // on both supported layouts, beside the full item count at 0x838.
    const int visible = list ? Field<int>(list, 0x83C) : 0;
    auto& needed = room.visibleTextures;
    changing_room::CollectPortraits(room.rows, Field<int>(menu, 0x454), visible,
        [](std::uint64_t widget) { return TrackedWeakObject(widget) != nullptr; }, needed);
    for (auto it = room.streaming.begin(); it != room.streaming.end();) {
        if (std::find(needed.begin(), needed.end(), it->first) == needed.end()) {
            it->second.Release();
            it = room.streaming.erase(it);
        } else ++it;
    }
    for (auto handle : needed) {
        const auto [it, added] = room.streaming.try_emplace(handle);
        if (!added) continue;
        it->second.Request(TrackedWeakObject(handle));
        if (it->second.texture) {
            const auto row = std::find_if(room.rows.begin(), room.rows.end(),
                [handle](const auto& entry) { return entry.portraitTexture == handle; });
            if (row != room.rows.end())
                Log(("Changing booth requested full mips: " + OutfitPortraitPath(row->choice) + "\r\n").c_str());
        }
    }
}

void TickChangingRoomInfo() {
    auto* roomMenu = TrackedWeakObject(changingRoom.menu);
    TickBoothPortraits(roomMenu);
    if (roomMenu) UpdateBoothGuide(roomMenu);
    if (boothDialog.pending) {
        auto dialog = std::exchange(boothDialog, {});
        if (auto* owner = TrackedWeakObject(dialog.menu)) {
            RunBoothCommand(owner, dialog.row, *dialog.pending);
        }
    }
    if (boothDialog.panel) {
        auto* panel = TrackedWeakObject(boothDialog.panel);
        // Back can dismiss a message without the confirmation callback.
        if (panel && Field<int>(panel, 0x3C8) != 3) return;
        boothDialog = {};
    }
    auto* menu = ResolveResolveWeakObject()(&changingRoomInfo.menu);
    if (menu && changingRoomInfo.expanded && Field<int>(menu, 0x418) == 4) {
        TickOutfitInfoScroll(changingRoomInfo, InfoPanel::ChangingBooth);
    }
}

void SetChangingRoomInfoExpanded(bool expanded) {
    auto& info = changingRoomInfo;
    if (info.expanded == expanded) {
        return;
    }
    info.expanded = expanded;
    if (auto* slot = ResolveResolveWeakObject()(&info.backdropSlot)) {
        auto bounds = info.backdropBounds;
        auto* anchors = static_cast<std::byte*>(slot) + 0x48;
        std::memcpy(anchors, info.backdropAnchors.data(), info.backdropAnchors.size());
        if (expanded) {
            if (auto* panel = ResolveResolveWeakObject()(&info.panelSlot)) {
                bounds = info.expandedBounds;
                std::memcpy(anchors, static_cast<const std::byte*>(panel) + 0x48, info.backdropAnchors.size());
            }
        }
        std::memcpy(static_cast<std::byte*>(slot) + 0x38, &bounds, sizeof(bounds));
        SynchronizeCanvasSlot(slot);
    }
    if (!expanded) {
        for (auto* handle : {&info.infoScrollTrack, &info.infoScrollThumb, &info.infoScrollPrompt}) {
            SetVisibility(ResolveResolveWeakObject()(handle), kCollapsed);
        }
    }
}

void* CreateChangingRoomInfoScroll(void* menu, void* body) {
    auto& info = changingRoomInfo;
    const auto weak = ResolveSetWeakObject();
    const auto resolve = ResolveResolveWeakObject();
    if (resolve(&info.menu) == menu) {
        if (auto* scroll = resolve(&info.infoScroll)) {
            return scroll;
        }
    } else {
        info = {};
        weak(&info.menu, menu);
    }
    auto* slot = body ? Field<void*>(body, 0x28) : nullptr;
    if (!IsCanvasSlot(slot)) {
        return nullptr;
    }
    auto* canvas = Field<void*>(slot, 0x28);
    const auto original = Field<CanvasOffsets>(slot, 0x38);
    if (!canvas || original.right <= 20.0f || original.bottom <= 0.0f) {
        return nullptr;
    }
    auto* parentSlot = Field<void*>(canvas, 0x28);
    const bool hasPanel = IsCanvasSlot(parentSlot);
    auto panel = hasPanel ? Field<CanvasOffsets>(parentSlot, 0x38) : CanvasOffsets{};
    const float alignY = hasPanel ? Field<Size>(parentSlot, 0x58).height : 0.f;
    CanvasOffsets viewport{}, bar{}, footer{};
    if (FrameworkOwnsLayout()) {
        const RF_RoomRect text{original.left, original.top, original.right, original.bottom};
        const RF_RoomRect frame{panel.left, panel.top, panel.right, panel.bottom};
        RF_RoomLayout plan{};
        if (!layoutRoom(&text, &frame, alignY, &plan)) return nullptr;
        auto offsets = [](RF_RoomRect r) { return CanvasOffsets{r.x, r.y, r.width, r.height}; };
        viewport = offsets(plan.viewport);
        bar = offsets(plan.bar);
        footer = offsets(plan.footer);
        info.expandedBounds = offsets(plan.backdrop);
    } else
    {
        viewport = {original.left, original.top, original.right - 14.f, 340.f};
        bar = {viewport.left + viewport.right + 7.f, viewport.top, 5.f, viewport.bottom};
        footer = {viewport.left, viewport.top + viewport.bottom + 6.f, viewport.right, 28.f};
        info.expandedBounds = {panel.left - 24.f, panel.top + (432.f - panel.bottom) * alignY - 10.f,
                               panel.right + 48.f, 432.f};
    }
    auto* scroll = AttachInfoScroll(canvas, slot, viewport, info);
    if (!scroll) {
        return nullptr;
    }
    auto* scrollSlot = Field<void*>(scroll, 0x28);
    const int layer = Field<int>(slot, 0x64);
    ResolveNamedCall<void(*)(void*, int), kNamedSetCanvasLayer>()(scrollSlot, layer);
    DeletePanelChild(body);
    if (!AddPanelChild(scroll, body)) {
        AttachCanvasChild(canvas, body, scrollSlot, original);
        DeletePanelChild(scroll);
        info.infoScroll = 0;
        return nullptr;
    }
    AttachInfoScrollIndicator(canvas, scrollSlot, bar, info);
    auto* summary = ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedFindNamedPanel>()(
        menu, WidgetName("Member_Selected"));
    auto* copy = summary ? CreateEquipmentWidget(menu, summary) : nullptr;
    auto* prompt = copy ? ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedFindNamedTextWidget>()(
        copy, WidgetName("Txt_ClothesName")) : nullptr;
    if (prompt) {
        DeletePanelChild(prompt);
        if (AttachCanvasChild(canvas, prompt, scrollSlot, footer)) {
            ResolveNamedCall<void(*)(void*, int), kNamedSetCanvasLayer>()(Field<void*>(prompt, 0x28), 10);
            SetWidgetScale(prompt, {0.78f, 0.78f});
            SetText(prompt, GameText(L"[PgUp] [PgDn] Scroll"));
            SetVisibility(prompt, kCollapsed);
            weak(&info.infoScrollPrompt, prompt);
        }
    }

    auto* root = hasPanel
        ? Field<void*>(parentSlot, 0x28) : nullptr;
    if (root) {
        weak(&info.panelSlot, parentSlot);
        const auto slots = Field<GameArray<void*>>(root, 0x108);
        for (int i = 0; slots.data && i < slots.count && slots.count < 64; ++i) {
            auto* sibling = slots.data[i];
            auto* image = IsCanvasSlot(sibling)
                ? Field<void*>(sibling, 0x30) : nullptr;
            const auto sizeSlot = Binding::sizeBoxSlotVtable;
            if (!image || Field<void*>(image, 0) != At<void*>(sizeSlot)) {
                continue;
            }
            const auto min = Field<Size>(sibling, 0x48);
            const auto max = Field<Size>(sibling, 0x50);
            const auto alignment = Field<Size>(sibling, 0x58);
            if (min.width == 0 && min.height == 0 && max.width == 0 && max.height == 1 &&
                alignment.height == 0.5f) {
                weak(&info.backdropSlot, sibling);
                info.backdropBounds = Field<CanvasOffsets>(sibling, 0x38);
                std::memcpy(info.backdropAnchors.data(), static_cast<const std::byte*>(sibling) + 0x48,
                            info.backdropAnchors.size());
                break;
            }
        }
    }
    return scroll;
}

template<class T>
T& ChangingRoomField(void* menu, std::size_t offset) {
    return *reinterpret_cast<T*>(static_cast<std::byte*>(menu) + offset);
}

void SetChangingRoomSpec(void* menu, std::uint64_t spec) {
    std::memcpy(static_cast<std::byte*>(menu) + 0x45C, &spec, sizeof(spec));
}

bool IsBeachwearRoom(void* menu) {
    // The stock widget reads stfStory2100_Ch06_Amor into this field.
    return Field<bool>(menu, 0x46F);
}

changing_room::Row* BoothRowAt(void* menu, int index) {
    if (!changingRoom.menu || ResolveResolveWeakObject()(&changingRoom.menu) != menu ||
        index < 0 || static_cast<std::size_t>(index) >= changingRoom.rows.size()) {
        return nullptr;
    }
    return &changingRoom.rows[index];
}

// The changing room owns Txt_Guide. It rebuilds Confirm, Back, and the
// Beachwear prompts as it moves between character and outfit selection.
void UpdateBoothGuide(void* menu) {
    auto& room = changingRoom;
    const int index = Field<int>(menu, 0x454);
    const auto* row = Field<int>(menu, 0x418) == 4 && !boothDialog.panel && !boothDialog.pending
        ? BoothRowAt(menu, index) : nullptr;
    auto* label = room.guide ? TrackedWeakObject(room.guide) : nullptr;
    if (!row) {
        if (label && !room.displayedGuide.empty() &&
            FooterText(label, room.guideTextOffset) == room.displayedGuide)
            SetLabelText(label, room.originalGuide);
        room.guideIndex = -1;
        room.displayedGuide.clear();
        return;
    }
    if (!label) {
        label = ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedFindNamedTextWidget>()(
            menu, WidgetName("Txt_Guide"));
        if (!label) return;
        auto* text = modular_outfit::FindProperty(Field<void*>(label, 0x10), "Text", "StrProperty");
        room.guideTextOffset = unreal::Offset(text, sizeof(GameArray<wchar_t>));
        if (room.guideTextOffset < 0) return;
        SetTrackedWeakObject(room.guide, label);
        room.displayedGuide.clear();
    }
    const auto current = FooterText(label, room.guideTextOffset);
    if (current.empty()) return;
    if (current != room.displayedGuide) room.originalGuide = current;
    else if (room.guideIndex == index) return;
    const auto stock = ResolveGameText(room.originalGuide.c_str(), label);
    if (stock.empty()) return;
    room.guideIndex = index;
    room.displayedGuide = OutfitShortcutHints(row->choice) + stock;
    if (room.displayedGuide != current) SetLabelText(label, room.displayedGuide);
}

std::uint64_t NativeChangingRoomSpec(void* menu, std::uint64_t item) {
    // The stock booth resolves its item through a sparse map whose value
    // starts with the costume spec. The menu owns these records.
    auto* records = Field<std::byte*>(menu, 0x3C8);
    const auto count = Field<int>(menu, 0x3D0);
    for (int i = 0; item && records && i < count && count <= 4096; ++i) {
        auto* row = records + i * 0x58;
        if (Field<std::uint64_t>(row, 0) == item) {
            const auto spec = Field<std::uint64_t>(row, 8);
            if (FindCostume(spec)) {
                return spec;
            }
        }
    }
    return 0;
}

void BuildChangingRoom(void* menu, int characterIndex) {
    if (Field<int>(menu, 0x418) != 2) {
        ResolveNamedCall<void(*)(void*, int), kNamedBuildChangingRoom>()(menu, characterIndex);
        return;
    }
    if (legacyRuntime) RegisterMountedOutfits104();
    changingRoom.ReleasePortraits();
    changingRoom = {};
    boothDialog = {};
    changingRoomInfo.index = -1;
    const int previous = changingRoomBuildPlayer;
    changingRoomBuildPlayer = characterIndex;
    ResolveNamedCall<void(*)(void*, int), kNamedBuildChangingRoom>()(menu, characterIndex);
    changingRoomBuildPlayer = previous;
}

void SortBoothRows(void* menu) {
    auto* title = ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedFindNamedTextWidget>()(
        menu, WidgetName("Txt_Title"));
    SortOutfitRows(changingRoom.rows, [title](const auto& row) {
        auto base = row.choice;
        if (!row.family.variants.empty()) base.custom = row.family.variants.front() + 1;
        return OutfitOrder(base, title, &row.family);
    });
}

void* AppendChangingRoomOutfits(void* menu, const std::uint64_t* name) {
    auto* panel = ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedFindNamedPanel>()(menu, name);
    const auto players = Field<GameArray<std::uint8_t>>(menu, 0x420);
    const int characterIndex = changingRoomBuildPlayer;
    if (!panel || !players.data || characterIndex < 0 || characterIndex >= players.count) {
        return panel;
    }
    const auto player = players.data[characterIndex];
    if (player >= kPlayerCount || player_roster::IsGuest(player)) {
        return panel;
    }

    auto& items = ChangingRoomField<GameArray<std::uint64_t>>(menu, 0x440);
    auto& equipped = ChangingRoomField<int>(menu, 0x458);
    const auto currentItem = equipped >= 0 && equipped < items.count
        ? items.data[equipped] : (items.count > 0 ? items.data[0] : 0);
    const bool beachwear = IsBeachwearRoom(menu);
    ResolveRestoredFit(player);
    const auto& active = customOutfits[player];
    changingRoom.player = player;
    changingRoom.allowLooks = !beachwear && !IsMainMenuFitChangeLocked();
    ResolveSetWeakObject()(&changingRoom.menu, menu);
    auto& rows = changingRoom.rows;
    for (int i = 0; i < items.count; ++i) {
        const auto item = items.data[i];
        const auto nativeSpec = NativeChangingRoomSpec(menu, item);
        const auto costume = std::find_if(std::begin(kCostumeLabels), std::end(kCostumeLabels),
            [&](const auto& entry) {
                return entry.player == player && (CostumeSpec(entry.spec) == nativeSpec ||
                    CostumeSpec(entry.spec) == item ||
                    (entry.unlockId && CostumeSpec(entry.unlockId) == item));
            });
        const auto* match = costume;
        if (match == std::end(kCostumeLabels) && i == 0) {
            match = std::find_if(std::begin(kCostumeLabels), std::end(kCostumeLabels),
                [player](const auto& entry) { return entry.player == player && entry.isDefault; });
        }
        OutfitChoice choice{};
        if (match != std::end(kCostumeLabels)) {
            choice.spec = CostumeSpec(match->spec);
            lstrcpynW(choice.label, match->text.data, ARRAYSIZE(choice.label));
        }
        if (!beachwear && FindInfantryOutfit(choice.spec) && active.variant < 0 &&
            SharedInfantrySpec(active.spec) == SharedInfantrySpec(choice.spec)) {
            choice.spec = active.spec;
            choice.variant = active.variant;
        }
        rows.push_back({item, choice, {}, i == equipped});
    }
    bool customEquipped = false;
    if (!beachwear) {
        for (auto choice : VanillaOutfitOptions(player).choices) {
            if (std::any_of(rows.begin(), rows.end(), [&](const auto& row) {
                return SharedInfantrySpec(row.choice.spec) == choice.spec;
            })) continue;
            const auto* costume = FindCostume(choice.spec);
            const bool loveless = costume && costume->unlock == OutfitRequirement::Loveless;
            if (!loveless && !changingRoom.allowLooks) continue;
            // A missing native item may be worn cosmetically, but must never
            // equip the placeholder item used to render its portrait.
            choice.variant = -1;
            const bool worn = loveless && active.variant < 0 && active.spec == choice.spec;
            rows.push_back({currentItem, choice, {}, worn, false, !loveless});
            customEquipped |= worn;
        }
    }
    std::vector<std::size_t> candidates;
    for (std::size_t i = 0; i < importedOutfits.size(); ++i) {
        const auto& outfit = importedOutfits[i];
        const auto& effects = importedEffects[i];
        if (outfit.player != player || !changing_room::IncludeImport(effects, changingRoom.allowLooks,
            beachwear, beachwear && effects.beachwear && BeachwearCostume(player, *effects.beachwear)) ||
            (!(changingRoom.allowLooks && !beachwear && UnlockAppearances()) && !IsCustomOutfitUnlocked(i))) continue;
        candidates.push_back(i);
    }
    for (auto& family : outfit_effects::GroupVariants(importedOutfits, importedEffects, candidates, CustomLabel)) {
        const auto activeVariant = std::find_if(family.variants.begin(), family.variants.end(),
            [&](std::size_t i) { return active.custom == i + 1; });
        const auto look = wardrobe.looks[player].custom;
        const auto visible = std::find_if(family.variants.begin(), family.variants.end(),
            [&](std::size_t i) { return look == i + 1; });
        const auto i = activeVariant != family.variants.end() ? *activeVariant :
            visible != family.variants.end() ? *visible : family.variants.front();
        const auto& effects = importedEffects[i];
        const auto item = beachwear ? CostumeSpec(BeachwearCostume(player, *effects.beachwear)->unlockId)
                                   : currentItem;
        OutfitChoice choice{0, 0, i + 1, {}};
        lstrcpynW(choice.label, CustomLabel(importedOutfits[i]).c_str(), ARRAYSIZE(choice.label));
        const bool worn = activeVariant != family.variants.end();
        customEquipped |= worn;
        rows.push_back({item, choice, std::move(family), worn});
    }
    SortBoothRows(menu);
    while (items.count < static_cast<int>(rows.size())) {
        const int index = items.count++;
        if (items.count > items.capacity) {
            using GrowItems = void(*)(void*, int);
            const auto grow = legacyRuntime
                ? At<GrowItems>(Binding::growChangingRoomItems)
                : ResolveNamedCall<GrowItems, kNamedGrowNativeArray>();
            grow(&items, index);
        }
    }
    if (customEquipped) {
        for (auto& row : rows) row.equipped = row.equipped && row.choice.Same(active);
    }
    changing_room::PublishOrder(rows, const_cast<std::uint64_t*>(items.data), equipped);
    return panel;
}

void FocusChangingRoomOutfit(void* list, int axis, int index, std::uint8_t inputMode,
                             bool initial, bool animate, void* delegate) {
    if (auto* menu = ResolveResolveWeakObject()(&changingRoom.menu)) {
        SetTrackedWeakObject(changingRoom.list, list);
        const int equipped = Field<int>(menu, 0x458);
        if (BoothRowAt(menu, equipped)) {
            index = equipped;
        }
    }
    ResolveNamedCall<void(*)(void*, int, int, std::uint8_t, bool, bool, void*), kNamedSelectListItem>()(
        list, axis, index, inputMode, initial, animate, delegate);
}

void* CreateBoothFavoriteStar(void* menu, void* row, void* billboard) {
    // Attach to the portrait's canvas, outside the billboard. Image scaling,
    // missing artwork, and the equipped badge must not move or hide the star.
    auto canvasFor = [](void* widget) -> void* {
        for (int depth = 0; widget && depth < 6; ++depth) {
            auto* slot = Field<void*>(widget, 0x28);
            if (!slot) break;
            widget = Field<void*>(slot, 0x28);
            if (IsCanvasSlot(slot)) return widget;
        }
        return nullptr;
    };
    auto* canvas = canvasFor(billboard);
    if (!canvas) canvas = canvasFor(FindWidget(row, "Pnl_SettingIcon"));
    if (!canvas) return nullptr;
    const auto panel = ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedFindNamedPanel>();
    auto* summary = panel(menu, WidgetName("Member_Selected"));
    auto* copy = summary ? CreateEquipmentWidget(menu, summary) : nullptr;
    auto* star = copy ? ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedFindNamedTextWidget>()(
        copy, WidgetName("Txt_Information")) : nullptr;
    if (!star) return nullptr;
    DeletePanelChild(star);
    auto* slot = AddPanelChild(canvas, star);
    if (!IsCanvasSlot(slot)) {
        if (slot) DeletePanelChild(star);
        return nullptr;
    }
    ChangingRoomField<CanvasOffsets>(slot, 0x38) = {-5.0f, 6.0f, 34.0f, 38.0f};
    ChangingRoomField<Size>(slot, 0x48) = {1.0f, 0.0f};
    ChangingRoomField<Size>(slot, 0x50) = {1.0f, 0.0f};
    ChangingRoomField<Size>(slot, 0x58) = {1.0f, 0.0f};
    SynchronizeCanvasSlot(slot);
    ResolveNamedCall<void(*)(void*, int), kNamedSetCanvasLayer>()(slot, 20);
    SetText(star, GameText(L"<color=orange>\u2605</color>"));
    return star;
}

void UpdateBoothFavoriteStar(void* menu, void* row, void* billboard, bool favorite) {
    if (!row) return;
    // Rows are recycled on scroll, reorder, and character changes. Reuse a
    // single hit-test-invisible label per live row, never one per outfit.
    struct Badge { std::uint64_t row{}, star{}; };
    static std::vector<Badge> badges;
    for (auto it = badges.begin(); it != badges.end();) {
        auto* owner = TrackedWeakObject(it->row);
        auto* star = TrackedWeakObject(it->star);
        if (!owner || !star) {
            it = badges.erase(it);
            continue;
        }
        if (owner == row) {
            SetVisibility(star, favorite ? kHitTestInvisible : kCollapsed);
            return;
        }
        ++it;
    }
    if (!favorite) return;
    if (auto* star = CreateBoothFavoriteStar(menu, row, billboard)) {
        auto& badge = badges.emplace_back();
        SetTrackedWeakObject(badge.row, row);
        SetTrackedWeakObject(badge.star, star);
        SetVisibility(star, kHitTestInvisible);
    }
}

void SetupChangingRoomOutfit(void* menu, void* row, int index) {
    struct ScaledPortrait { std::uint64_t widget; Size original; };
    static std::vector<ScaledPortrait> scaled;
    auto* billboard = row ? ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedFindChangingRoomBillboard>()(
        row, WidgetName("Billboard_Clothes")) : nullptr; // Billboard_Clothes
    for (auto it = scaled.begin(); it != scaled.end();) {
        auto* widget = ResolveResolveWeakObject()(&it->widget);
        if (widget && widget == billboard) {
            SetWidgetScale(widget, it->original);
        }
        if (!widget || widget == billboard) {
            it = scaled.erase(it);
        } else {
            ++it;
        }
    }
    ResolveNamedCall<void(*)(void*, void*, int), kNamedSetupChangingRoomRow>()(menu, row, index);
    const auto* entry = BoothRowAt(menu, index);
    UpdateBoothFavoriteStar(menu, row, billboard, entry && OutfitFavorite(FavoriteKey(entry->choice)));
    const auto* choice = entry && UsesModelOverride(entry->choice) ? &entry->choice : nullptr;
    const auto portrait = billboard && choice ? OutfitPortraitPath(*choice) : std::string{};
    auto* image = portrait.empty() ? nullptr : LoadOutfitPortrait(*choice, portrait, menu);
    if (entry || (billboard && TrackedWeakObject(changingRoom.menu) == menu)) {
        std::uint64_t widget{}, texture{};
        if (billboard) SetTrackedWeakObject(widget, billboard);
        if (auto* source = PortraitStreaming::Texture(image, portrait)) SetTrackedWeakObject(texture, source);
        changing_room::BindPortrait(changingRoom.rows, index, widget, texture);
    }
    if (!billboard) return;
    SetVisibility(billboard, choice && portrait.empty() ? kCollapsed : kHitTestInvisible);
    if (!portrait.empty()) {
        const auto dimensions = OutfitArtworkSize(image);
        if (!SetBillboardTexture(billboard, image, dimensions)) {
            if (IsEmbeddedPortrait(portrait)) {
                SetVisibility(billboard, kCollapsed);
                return;
            }
            SetBillboardImage(billboard, portrait.c_str());
        }
        if (dimensions.width > 0 && dimensions.height > 0) {
            const auto frame = Field<Size>(billboard, 0x120);
            const float frameAspect = frame.width > 0 && frame.height > 0 ? frame.width / frame.height : 1.0f;
            const float aspect = dimensions.width / dimensions.height / frameAspect;
            const auto original = Field<Size>(billboard, 0x98);
            auto& saved = scaled.emplace_back(ScaledPortrait{0, original});
            ResolveSetWeakObject()(&saved.widget, billboard);
            SetWidgetScale(billboard, {original.width * std::min(aspect, 1.0f),
                                       original.height * std::min(1.0f / aspect, 1.0f)});
        }
    }
}

void HighlightChangingRoomOutfit(void* menu, int index) {
    ResolveNamedCall<void(*)(void*, int), kNamedHighlightChangingRoomRow>()(menu, index);
    const auto textWidget = ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedFindNamedTextWidget>();
    auto* body = textWidget(menu, WidgetName("Txt_Information"));
    auto* scroll = CreateChangingRoomInfoScroll(menu, body);
    SetChangingRoomInfoExpanded(scroll != nullptr);
    if (scroll && changingRoomInfo.index != index) {
        SetInfoScrollOffset(scroll, 0.0f);
        changingRoomInfo.index = index;
    }
    const auto* row = BoothRowAt(menu, index);
    if (!row) return;
    const auto& choice = row->choice;
    if (UsesModelOverride(choice)) {
        const auto& family = row->family.Label();
        const int labelSize = static_cast<int>(family.size() + 1);
        const auto label = family.empty() ? OutfitText(choice)
                                          : GameArray<wchar_t>{family.c_str(), labelSize, labelSize};
        if (auto* summary = ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedFindNamedPanel>()(
                menu, WidgetName("Member_Selected"))) {
            SetText(textWidget(summary, WidgetName("Txt_ClothesName")), label);
        }
        SetText(textWidget(menu, WidgetName("Txt_Title")), label);
    } else if (!choice.spec) {
        return;
    }
    std::vector<InfoDescriptionRange> descriptions;
    const auto player = changingRoom.player;
    const auto& look = wardrobe.looks[player];
    std::wstring details;
    if (row->family.variants.size() > 1 && !BoothCanEquip(*row, choice) &&
        std::any_of(row->family.variants.begin(), row->family.variants.end(),
                    [](auto i) { return importedEffects[i].equippable && IsCustomOutfitUnlocked(i); })) {
        details = L"Choose a variant to equip a FIT or change only your appearance.";
    } else if (!BoothCanEquip(*row, choice)) {
        details = L"Appearance only. Stats, Materia, and AP stay with your equipped FIT.";
        const auto description = DescribeOutfit(choice, body);
        if (!description.empty()) details += L"\n\n" + description;
    } else {
        details = OutfitEffectText(choice, player, body, &descriptions);
    }
    if (look.Selected() && changingRoom.allowLooks) {
        auto prefix = std::wstring(L"Appearance: ") + ResolveGameText(OutfitText(look).data, body) + L"\n";
        for (auto& range : descriptions) range.start += prefix.size();
        details.insert(0, prefix);
    }
    SetFitInfoText(body, changingRoomInfo, details, descriptions, [&] {
        auto* summary = ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedFindNamedPanel>()(
            menu, WidgetName("Member_Selected"));
        auto* copy = summary ? CreateEquipmentWidget(menu, summary) : nullptr;
        return copy ? textWidget(copy, WidgetName("Txt_Information")) : nullptr;
    });
}

struct ChangingRoomPress {
    void* menu;
    std::uint8_t player;
    bool custom;
    bool changedAppearance;
    bool appearanceOnly{};
    bool committed{};
};

ChangingRoomPress* changingRoomPress{};

bool CanPressChangingRoomOutfit(std::uint64_t item) {
    return (changingRoomPress && changingRoomPress->custom) ||
        ResolveNamedCall<bool(*)(std::uint64_t), kNamedTestChangingRoomOutfit>()(item);
}

void CommitChangingRoomVariant(std::uint8_t player, int variant) {
    if (changingRoomPress && changingRoomPress->player == player) {
        auto& press = *changingRoomPress;
        if (press.appearanceOnly) {
            // The booth still owns the transition, but a look must preserve
            // both the native variant and the equipped custom FIT.
            SetChangingRoomSpec(press.menu, EquippedSpec(player));
            variant = ResolveNamedCall<int(*)(std::uint8_t), kNamedGetCostumeVariant>()(player);
        } else if (!press.custom) {
            StageChangingRoomOutfit(player, nullptr);
        } else if (!IsBeachwearRoom(press.menu)) {
            // A normal custom FIT only overrides appearance. The Beachwear
            // path forwards the stock outfit's variant and story identity.
            const auto equipped = EquippedSpec(player);
            const auto spec = ModelOverrideBaseSpec(player, customOutfits[player]);
            variant = spec == equipped ? ResolveNamedCall<int(*)(std::uint8_t), kNamedGetCostumeVariant>()(player)
                : ResolveNamedCall<int(*)(std::uint8_t, std::uint64_t), kNamedFindCostumeVariant>()(player, spec);
            SetChangingRoomSpec(press.menu, spec);
        }
        if (press.changedAppearance) {
            boothOutfitRebuildPending[player] = true;
            if (player == player_roster::caitSith) RefreshMoogle(false);
        }
        press.committed = true;
    }
    ResolveNamedCall<void(*)(std::uint8_t, int), kNamedSetCostumeVariant>()(player, variant);
}

// A cosmetic change replays the equipped row, never the placeholder item
// behind an appearance-only portrait. Stage before stock spawns its preview.
void ApplyChangingRoomOutfit(void* menu, int index, const OutfitChoice& choice, bool cosmetic) {
    const auto player = changingRoom.player;
    auto& equipped = ChangingRoomField<int>(menu, 0x458);
    const int previousIndex = equipped;
    if (cosmetic) index = equipped >= 0 ? equipped : 0;
    auto* row = BoothRowAt(menu, index);
    auto& items = ChangingRoomField<GameArray<std::uint64_t>>(menu, 0x440);
    if (!row || !items.data || index >= items.count) return;
    const auto previous = customOutfits[player];
    const auto previousLook = wardrobe.looks[player];
    const bool previousValidation = validateLoadedLook[player];
    const auto previousChoice = row->choice;
    const auto previousItem = row->item;
    auto* ids = const_cast<std::uint64_t*>(items.data);
    const bool custom = !cosmetic && UsesModelOverride(choice);
    if (cosmetic) {
        if (!changingRoom.allowLooks || IsBeachwearRoom(menu) || previousLook.Same(choice) ||
            !StageOutfitAppearance(player, choice)) return;
    } else {
        if (!BoothCanEquip(*row, choice)) return;
        if (equipped == index && previousChoice.Same(choice)) return;
        if (choice.custom) {
            if (!CanWearLook(player, choice, false)) return;
            if (IsBeachwearRoom(menu)) {
                const auto group = importedEffects[choice.custom - 1].beachwear;
                const auto* slot = group ? BeachwearCostume(player, *group) : nullptr;
                if (!slot) return;
                row->item = CostumeSpec(slot->unlockId);
            }
        }
        if (custom && !StageChangingRoomOutfit(player, &choice)) {
            row->item = previousItem;
            return;
        }
        row->choice = choice;
        ids[index] = row->item;
    }

    // Stock ignores an already-equipped row, even when its variant changed.
    if (equipped == index) equipped = -1;
    ChangingRoomPress press{menu, player, custom,
        cosmetic || !previous.Same(customOutfits[player]) || (!custom && UsesModelOverride(previous)), cosmetic};
    auto* outer = std::exchange(changingRoomPress, &press);
    ResolveNamedCall<void(*)(void*, int), kNamedPressChangingRoomOutfit>()(menu, index);
    if (!press.committed && !IsBeachwearRoom(menu) && equipped == index &&
        Field<int>(menu, 0x418) == 5 && (custom || cosmetic || !row->item)) {
        // Characters without native rows get an empty stock item. It has no
        // variant to commit, so finish the same transition explicitly.
        CommitChangingRoomVariant(player, ResolveNamedCall<int(*)(std::uint8_t), kNamedGetCostumeVariant>()(player));
        ResolveNamedCall<void(*)(void*, std::uint8_t), kNamedQueueChangingRoomRefresh>()(menu, 0);
    }
    changingRoomPress = outer;
    if (!press.committed) {
        customOutfits[player] = previous;
        if (cosmetic) {
            wardrobe.Confirm(player, previousLook);
            validateLoadedLook[player] = previousValidation;
        }
        row->choice = previousChoice;
        ids[index] = row->item = previousItem;
        equipped = previousIndex;
    } else if (cosmetic) {
        Log(choice.Selected() ? "Booth confirmed outfit appearance\r\n" : "Booth matching equipped outfit\r\n");
    }
}

void ReorderBooth(void* menu, int index) {
    auto* list = TrackedWeakObject(changingRoom.list);
    auto& items = ChangingRoomField<GameArray<std::uint64_t>>(menu, 0x440);
    auto& rows = changingRoom.rows;
    if (!list || !items.data || items.count != static_cast<int>(rows.size())) return;
    auto& equipped = ChangingRoomField<int>(menu, 0x458);
    for (int i = 0; i < items.count; ++i) {
        rows[i].equipped = i == equipped;
        rows[i].focused = i == index;
    }
    SortBoothRows(menu);
    index = changing_room::PublishOrder(rows, const_cast<std::uint64_t*>(items.data), equipped);
    changingRoomInfo.index = -1;
    changingRoom.guideIndex = -1;
    // Rebind visible portraits even when the favorite stays in the same
    // position. Match the native booth's count/refresh/focus sequence.
    ResolveNamedCall<void(*)(void*, int), kNamedSetItemCount>()(list, items.count);
    ResolveNamedCall<void(*)(void*), kNamedRefreshItems>()(list);
    FocusListRow(list, index);
    HighlightChangingRoomOutfit(menu, index);
    UpdateBoothGuide(menu);
}

void* ChangingRoomKeyDown(void* menu, void* reply, void* geometry, void* event) {
    if (Field<int>(menu, 0x418) == 4 && !boothDialog.panel && !boothDialog.pending) {
        const int index = Field<int>(menu, 0x454);
        const auto* row = BoothRowAt(menu, index);
        if (row && TrackedWeakObject(changingRoom.list) &&
            HandleOutfitShortcut(reply, event, row->choice, [=] { ReorderBooth(menu, index); }))
            return reply;
    }
    return At<void*(*)(void*, void*, void*, void*)>(Binding::changingRoomKeyDown)(menu, reply, geometry, event);
}

bool ShowBoothDialog(void* menu, int index, const std::wstring& title,
                     std::vector<changing_room::Button> buttons) {
    auto* world = ResolveNamedCall<void*(*)(void*, void*, int), kNamedGetWorldFromObject>()(nullptr, menu, 0);
    auto* manager = ResolveNamedCall<void*(*)(), kNamedGetDialogManager>()();
    if (!manager || !world || buttons.empty()) return false;
    const auto text = [](const std::wstring& value) {
        const int size = static_cast<int>(value.size() + 1);
        return GameArray<wchar_t>{value.c_str(), size, size};
    };
    std::vector<GameArray<wchar_t>> labels;
    for (const auto& button : buttons) labels.push_back(text(button.label));
    labels.push_back(GameText(kCancel));
    const int count = static_cast<int>(labels.size());
    const GameArray<GameArray<wchar_t>> options{labels.data(), count, count};
    const auto message = text(title);
    const auto show = ResolveNamedCall<void*(*)(void*, void*, const GameArray<wchar_t>*,
                                 const GameArray<GameArray<wchar_t>>*, std::uint8_t), kNamedShowOptionDialog>();
    auto* panel = show(manager, world, &message, &options, 2);
    if (!panel) return false;
    boothDialog = {};
    SetTrackedWeakObject(boothDialog.panel, panel);
    SetTrackedWeakObject(boothDialog.menu, menu);
    boothDialog.row = index;
    boothDialog.buttons = std::move(buttons);
    return true;
}

void RunBoothCommand(void* menu, int index, const changing_room::Command& command) {
    using changing_room::Action;
    const auto* row = BoothRowAt(menu, index);
    if (!row || Field<int>(menu, 0x418) != 4 || index >= Field<int>(menu, 0x448) ||
        Field<int>(menu, 0x454) != index) return;
    const auto player = changingRoom.player;
    const auto& choice = command.choice;
    const auto& look = wardrobe.looks[player];
    auto* title = ResolveNamedCall<void*(*)(void*, const std::uint64_t*), kNamedFindNamedTextWidget>()(
        menu, WidgetName("Txt_Title"));
    std::vector<changing_room::Button> buttons;
    auto message = ResolveGameText(choice.label, title);
    if (message.empty()) message = kLabel;
    switch (command.action) {
    case Action::Variants: {
        OutfitDialog variants{};
        for (const auto variant : row->family.variants)
            AddOutfit(variants, 0, 0, CustomLabel(importedOutfits[variant]).c_str(), variant + 1);
        SortOutfitChoices(variants, title);
        for (const auto& variant : variants.choices) {
            std::wstring label = variant.label;
            if (look.Same(variant)) label += L" (Appearance)";
            else if (customOutfits[player].Same(variant)) label += L" (Equipped)";
            else if (!BoothCanEquip(*row, variant)) label += L" (Appearance only)";
            buttons.push_back({std::move(label), {Action::Options, variant}});
        }
        if (const auto* infantry = FindInfantryOutfit(choice.spec)) {
            auto bare = choice;
            bare.spec = CostumeSpec(infantry->bare);
            bare.variant = 0;
            auto helmet = bare;
            helmet.spec = CostumeSpec(infantry->helmet);
            helmet.variant = -1;
            buttons.push_back({L"Helmet Off", {Action::Options, bare}});
            buttons.push_back({L"Helmet On", {Action::Options, helmet}});
        }
        const auto& label = row->family.Label();
        if (!label.empty()) message = label;
        break;
    }
    case Action::Options: {
        const bool equip = BoothCanEquip(*row, choice);
        const bool worn = Field<int>(menu, 0x458) == index && row->choice.Same(choice);
        if (equip && !worn) buttons.push_back({L"Equip FIT", {Action::Equip, choice}});
        if (changingRoom.allowLooks) {
            if (!look.Same(choice) && CanWearLook(player, choice))
                buttons.push_back({L"Use as Appearance", {Action::Appearance, choice}});
            if (look.Selected()) buttons.push_back({kMatchOutfit, {Action::Match}});
        }
        modular_outfit::DiscoverForPicker(choice);
        if (modular_outfit::OptionCount(choice) && modular_outfit::Available())
            buttons.push_back({L"Customize", {Action::Customize, choice}});
        buttons.push_back({OutfitModifiersEnabled(player) ? L"Disable Modifiers" : L"Enable Modifiers",
                           {Action::Modifiers}});
        if (!equip) message += L"\nAppearance only";
        else if (worn) message += L"\nEquipped FIT";
        if (look.Selected() && changingRoom.allowLooks)
            message += L"\nAppearance: " + ResolveGameText(look.label, title);
        break;
    }
    case Action::Customize:
    case Action::Palette: {
        const auto* profile = modular_outfit::Profile(choice);
        if (!profile) return;
        if (command.action == Action::Customize) {
            for (int i = 0; i < modular_outfit::OptionCount(choice); ++i) {
                const auto& option = profile->options[i];
                const int current = modular_outfit::Value(*profile, option);
                if (option.materials.empty()) {
                    buttons.push_back({option.label + (current ? L" \u00b7 Hidden" : L" \u00b7 Shown"),
                        {Action::SetValue, choice, i, 1 - current, command.page}});
                } else {
                    buttons.push_back({option.label + L" \u00b7 " + option.materials[current].label,
                        {Action::Palette, choice, i}});
                }
            }
        } else {
            const int i = command.setting;
            if (i < 0 || i >= modular_outfit::OptionCount(choice)) return;
            const auto& option = profile->options[i];
            const int current = modular_outfit::Value(*profile, option);
            message = option.label;
            for (int j = 0; j < static_cast<int>(option.materials.size()); ++j)
                buttons.push_back({option.materials[j].label + (current == j ? L" (Current)" : L""),
                    {Action::SetValue, choice, i, j, i / changing_room::perPage}});
        }
        break;
    }
    case Action::SetValue:
        if (modular_outfit::SaveChoice(choice, command.setting, command.value))
            RunBoothCommand(menu, index, {Action::Customize, choice, -1, 0, command.page});
        return;
    case Action::Equip:
    case Action::Appearance:
    case Action::Match:
        ApplyChangingRoomOutfit(menu, index, choice, command.action != Action::Equip);
        return;
    case Action::Modifiers:
        fits_shop::ToggleModifiers(player);
        HighlightChangingRoomOutfit(menu, index);
        return;
    }
    auto page = changing_room::Page(buttons, command);
    if (command.action == Action::Customize) {
        page.push_back({L"Back to Outfit", {Action::Options, choice}});
    } else if (command.action == Action::Palette) {
        page.push_back({L"Back to Customize",
            {Action::Customize, choice, -1, 0, command.setting / changing_room::perPage}});
    }
    if (!ShowBoothDialog(menu, index, message, std::move(page)))
        Log("FITS could not open changing room options\r\n");
}

void PressChangingRoomOutfit(void* menu, int index) {
    const auto* row = BoothRowAt(menu, index);
    if (!row) {
        ResolveNamedCall<void(*)(void*, int), kNamedPressChangingRoomOutfit>()(menu, index);
        return;
    }
    if (Field<int>(menu, 0x418) != 4 || boothDialog.pending || TrackedWeakObject(boothDialog.panel)) return;
    if (!row->choice.Selected()) {
        ApplyChangingRoomOutfit(menu, index, row->choice, false);
        return;
    }
    if (Field<int>(menu, 0x454) != index) HighlightChangingRoomOutfit(menu, index);
    using changing_room::Action;
    const bool variants = row->family.variants.size() > 1 ||
        (changingRoom.allowLooks && FindInfantryOutfit(row->choice.spec));
    RunBoothCommand(menu, index, {variants ? Action::Variants : Action::Options, row->choice});
}

void UpdateFieldAfterChangingRoom(std::uint8_t mode) {
    // The native booth transition has reached its own field update. Arm the
    // replacement here so the earlier booth preview cannot consume it.
    for (std::size_t player = 0; player < boothOutfitRebuildPending.size(); ++player) {
        if (std::exchange(boothOutfitRebuildPending[player], false)) {
            fieldOutfitRebuildPending[player] = true;
            Log("FITS handed a booth appearance change to the native field update\r\n");
        }
    }
    ResolveNamedCall<void(*)(std::uint8_t), kNamedRequestFieldUpdate>()(mode);
}

const std::vector<outfit_effects::Materia>* ActiveFitMateria(const OutfitChoice& choice,
                                                           std::uint8_t player) {
    if (!OutfitModifiersEnabled(player)) {
        return nullptr;
    }
    const auto* effects = OutfitEffects(choice);
    if (!effects) {
        return nullptr;
    }
    return &outfit_effects::ResolveProgression(
        *effects, fits_shop::OutfitAp(OutfitProgressionKey(choice))).materia;
}

OutfitChoice ActiveFit(std::uint8_t player) {
    return UsesModelOverride(customOutfits[player]) ? customOutfits[player] :
        OutfitChoice{EquippedSpec(player), 0, 0, {}};
}

struct FitStatComparison {
    const OutfitChoice* choice{};
    std::byte* character{};
    bool applied{};
};

thread_local FitStatComparison fitStatComparison;

const outfit_effects::Effects* DirectStatFit(const OutfitChoice& choice, std::uint8_t player) {
    if (player >= kPlayerCount || !OutfitModifiersEnabled(player)) return nullptr;
    const auto* effects = OutfitEffects(choice);
    if (effects && std::any_of(effects->modifiers.begin(), effects->modifiers.end(),
                              [](const auto& modifier) { return modifier.percent != 0; })) {
        return effects;
    }
    return nullptr;
}

const outfit_effects::Effects* DirectStatFitForCharacter(std::byte* character) {
    const auto player = Field<std::uint8_t>(character, 0xC);
    if (fitStatComparison.character == character) {
        return DirectStatFit(*fitStatComparison.choice, player);
    }
    return FitPreviewPlayerState(player) == character
        ? DirectStatFit(ActiveFit(player), player) : nullptr;
}

using FitStatValues = std::array<int, std::size(outfit_effects::stats)>;

bool RunFitPreview(std::uint8_t player,
                   FitStatComparison comparison, FitStatValues& baselineValues,
                   FitStatValues& candidateValues) {
    alignas(16) std::array<std::byte, 0x2300> scratch{};
    alignas(16) std::array<std::byte, 0x6C> baseline{}, candidate{};
    ResolveNamedCall<void(*)(void*), kNamedPreviewConstruct>()(scratch.data());
    ResolveNamedCall<void(*)(void*, std::uint8_t), kNamedPreviewCopy>()(scratch.data(), player);
    auto* character = scratch.data() + 8;
    bool calculated = false;
    if (Field<void*>(character, 0x58) && Field<std::uint8_t>(character, 0xC) == player) {
        ResolveNamedCall<void(*)(void*, std::uint8_t), kNamedPreviewBaseline>()(baseline.data(), player);
        comparison.character = character;
        fitStatComparison = comparison;
        alignas(16) std::array<std::byte, 0xD0> request{};
        request[0xBC] = std::byte{1};
        std::memcpy(request.data() + 0xC8, &character, sizeof(character));
        ResolveNamedCall<void(*)(void*), kNamedPreviewRecalculate>()(request.data());
        ResolveNamedCall<void(*)(void*), kNamedPreviewDestroyRequest>()(request.data());
        calculated = fitStatComparison.applied;
        fitStatComparison = {};
        if (calculated) {
            ResolveNamedCall<void(*)(void*, void*), kNamedPreviewExportStats>()(candidate.data(), character);
            constexpr std::size_t resourceOffsets[] = {0x08, 0x10};
            for (std::size_t i = 0; i < baselineValues.size(); ++i) {
                const auto offset = i < std::size(kStatusStatOffsets)
                    ? kStatusStatOffsets[i] - 0x410 : resourceOffsets[i - 10];
                baselineValues[i] = Field<int>(baseline.data(), offset);
                candidateValues[i] = Field<int>(candidate.data(), offset);
            }
        }
    }
    ResolveNamedCall<void(*)(void*), kNamedPreviewDestroy>()(scratch.data());
    return calculated;
}

FitStatValues FitPreviewDeltas(std::uint8_t player,
                              FitStatComparison comparison, std::array<int, 2>* resourceBase = nullptr) {
    FitStatValues baseline{}, candidate{}, deltas{};
    if (!RunFitPreview(player, comparison, baseline, candidate)) return deltas;
    if (resourceBase) *resourceBase = {baseline[10], baseline[11]};
    for (std::size_t i = 0; i < deltas.size(); ++i) {
        deltas[i] = candidate[i] - baseline[i];
    }
    return deltas;
}

std::array<int, std::size(outfit_effects::stats)> PreviewFitStatDeltas(
    std::uint8_t player, const OutfitChoice& choice, std::array<int, 2>* resourceBase) {
    std::array<int, std::size(outfit_effects::stats)> deltas{};
    if (!OutfitModifiersEnabled(player) || !FitPreviewPlayerState(player) ||
        fitStatComparison.character) {
        return deltas;
    }
    const auto candidateHasStats = [](const std::vector<outfit_effects::Materia>* entries) {
        return entries && std::any_of(entries->begin(), entries->end(), [](const auto& entry) {
            const auto* row = FindMateria(entry.id);
            return row && row->type == 3 && entry.level > 0;
        });
    };
    const auto worn = ActiveFit(player);
    if (!DirectStatFit(choice, player) && !DirectStatFit(worn, player) &&
        !candidateHasStats(ActiveFitMateria(choice, player)) &&
        !candidateHasStats(ActiveFitMateria(worn, player))) {
        return deltas;
    }

    return FitPreviewDeltas(player, {&choice}, resourceBase);
}

thread_local const outfit_effects::Effects* calculatingFitStats{};

void CalculateCharacterStatsWithFits(std::byte* character, std::uint8_t mode) {
    const auto* previous = calculatingFitStats;
    calculatingFitStats = DirectStatFitForCharacter(character);
    ResolveNamedCall<void(*)(void*, std::uint8_t), kNamedCalculateCharacterStats>()(character, mode);
    calculatingFitStats = previous;
}

void* MergeFitDerivedStats(void* source, void* output, const void* equipmentStats) {
    auto* result = ResolveNamedCall<void*(*)(void*, void*, const void*), kNamedMergeDerivedStats>()(source, output, equipmentStats);
    if (const auto* effects = calculatingFitStats) {
            auto* modifiers = static_cast<int*>(output);
            for (std::size_t i = 0; i < 4; ++i) {
                auto& percent = modifiers[i * 2 + 1];
                const auto requested = static_cast<long long>(percent) + effects->modifiers[i].percent;
                // Leave headroom for the native float-to-int damage stat calculation.
                constexpr long long conversionLimit = 1000000;
                percent = static_cast<int>(std::clamp(requested, -conversionLimit, conversionLimit));
            }
    }
    return result;
}

const outfit_effects::Effects* ActiveAccessoryFit(const OutfitChoice& choice, std::uint8_t player) {
    if (!OutfitModifiersEnabled(player)) return nullptr;
    const auto* fit = OutfitEffects(choice);
    if (!fit) return nullptr;
    const auto& ids = fit->passives.effects;
    const bool hasAccessory = std::any_of(std::begin(outfit_effects::passiveDefinitions),
        std::end(outfit_effects::passiveDefinitions), [&](const auto& effect) {
            return effect.accessory && std::find(ids.begin(), ids.end(), effect.id) != ids.end();
        });
    return hasAccessory ? fit : nullptr;
}

void CollectFitAccessoryEffects(void* combined, const outfit_effects::Effects* fit) {
    static std::array<std::uint64_t, std::size(outfit_effects::passiveDefinitions)> sources{};
    for (std::size_t i = 0; i < sources.size(); ++i) {
        const auto& effect = outfit_effects::passiveDefinitions[i];
        if (!effect.accessory) continue;
        auto& source = sources[i];
        if (source) {
            // Remove only the FIT's contribution. The equipped accessory keeps its native source.
            ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedRemoveAccessoryEffects>()(combined, source);
        }
        if (!fit || std::find(fit->passives.effects.begin(), fit->passives.effects.end(), effect.id) ==
            fit->passives.effects.end()) continue;
        if (!source) {
            source = CostumeSpec((std::string("retroFITS_Passive_") + effect.accessory).c_str());
        }
        alignas(8) std::array<std::byte, 0x20> accessor{};
        ResolveNamedCall<void*(*)(void*, std::uint64_t), kNamedLookupAccessoryEffects>()(accessor.data(), CostumeSpec(effect.accessory));
        if (Field<void*>(accessor.data(), 8)) {
            // The equipment merge only writes to an already registered source.
            // Use the same find-or-add routine as the native equipment constructor.
            ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedRegisterAccessorySource>()(combined, source);
            ResolveNamedCall<void(*)(void*, std::uint64_t, void*, bool), kNamedMergeAccessoryEffects>()(combined, source, accessor.data(), false);
        }
    }
}

void CollectStatsWithFitMateria(void* combined, void* armorStats) {
    auto* character = static_cast<std::byte*>(combined) - 0x2040;
    const auto player = Field<std::uint8_t>(character, 0xC);
    const bool legacy = legacyRuntime;
    const bool preview = fitStatComparison.character == character;
    if ((preview || (Field<std::uint8_t>(character, 0) == 0 &&
                    (!legacy || FitPreviewPlayerState(player) == character))) && player < kPlayerCount) {
        if (preview) fitStatComparison.applied = true;
        const auto fit = preview ? *fitStatComparison.choice : ActiveFit(player);
        CollectFitAccessoryEffects(combined, ActiveAccessoryFit(fit, player));
        const auto* materia = ActiveFitMateria(fit, player);
        if (materia) {
            for (const auto& entry : *materia) {
                const auto* row = FindMateria(entry.id);
                if (!row || row->type != 3 || entry.level <= 0) {
                    continue;
                }
                const std::wstring_view id(row->id);
                std::string asciiId(id.size(), '\0');
                std::transform(id.begin(), id.end(), asciiId.begin(),
                    [](wchar_t ch) { return static_cast<char>(ch); });
                alignas(16) std::array<std::byte, 0x140> record{};
                ResolveNamedCall<void*(*)(void*), kNamedConstructMateriaRecord>()(record.data());
                ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedLoadMateriaRecord>()(record.data(), CostumeSpec(asciiId.c_str()));
                if (Field<void*>(record.data(), 0x120)) {
                    const int rank = (std::min)(entry.level, static_cast<int>(row->maxLevel));
                    std::memcpy(record.data() + 0xE8, &rank, sizeof(rank));
                    // Use the same accumulators as equipped Materia before the game derives stats.
                    ResolveNamedCall<void(*)(void*, void*), kNamedAccumulateMateriaStats>()(armorStats, record.data());
                    ResolveNamedCall<void(*)(void*, void*), kNamedAccumulateMateriaSecondaryStats>()(character + 0x2178, record.data());
                    ResolveNamedCall<void(*)(void*, void*), kNamedAccumulateMateriaEffects>()(armorStats, record.data());
                }
            }
        }
    }
    ResolveNamedCall<void(*)(void*, void*), kNamedMergeArmorStats>()(combined, armorStats);
    if (const auto* effects = DirectStatFitForCharacter(character)) {
        // Native Stat Up percentage entries, in primary-stat sidecar order.
        constexpr std::uint8_t codes[] = {111, 103, 112, 113, 104, 114, 100, 101};
        constexpr std::size_t baseOffsets[] = {0x16, 0x10, 0x11, 0x12, 0x14, 0x13, 0x0C, 0x00};
        auto* base = Field<void*>(character, 0x58);
        for (std::size_t i = 0; i < std::size(codes); ++i) {
            const auto percent = effects->modifiers[4 + i].percent;
            if (!percent) continue;
            const auto code = codes[i];
            int index = -1;
            ResolveNamedCall<void*(*)(void*, int*, std::uint8_t), kNamedFindArmorStat>()(armorStats, &index, code);
            std::byte* record;
            if (index < 0) {
                StatEntrySlot slot{};
                ResolveNamedCall<void*(*)(void*, StatEntrySlot*), kNamedAllocateArmorStat>()(armorStats, &slot);
                record = slot.entry;
                std::memset(record, 0, 0x40);
                record[0] = std::byte{code};
                *reinterpret_cast<int*>(record + 0x38) = -1;
                ResolveNamedCall<void*(*)(void*, int*, int, std::byte*, int, void*), kNamedInsertArmorStat>()(
                    armorStats, &index, code, record, slot.index, nullptr);
            } else {
                record = Field<std::byte*>(armorStats, 0) + index * 0x40;
            }
            auto& total = *reinterpret_cast<float*>(record + 0x20);
            const auto baseValue = i < 6 ? Field<std::uint8_t>(base, baseOffsets[i]) :
                Field<int>(base, baseOffsets[i]);
            // Keep the native integer conversion and multiplication in range.
            const auto maxInput = static_cast<double>(INT_MAX / 2) / (std::max)(100, baseValue);
            total = static_cast<float>(std::clamp(static_cast<double>(total) + percent, -maxInput, maxInput));
        }
    }
}

bool LoadFitRecord(fit_elemental::Record& bytes, const outfit_effects::Materia& entry) {
    const auto* row = FindMateria(entry.id);
    if (!row || entry.level <= 0) return false;
    const std::wstring_view id(row->id);
    std::string asciiId(id.size(), '\0');
    std::transform(id.begin(), id.end(), asciiId.begin(),
        [](wchar_t ch) { return static_cast<char>(ch); });
    const auto name = CostumeSpec(asciiId.c_str());
    auto* record = bytes.data();
    ResolveNamedCall<void*(*)(void*), kNamedConstructMateriaRecord>()(record);
    // Elemental reads the Materia row's level data even during a FIT preview.
    // Let the game populate the complete record, including its typed accessor.
    ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedLoadMateriaRecord>()(record, name);
    if (!Field<void*>(record, 0x120)) return false;
    const auto rank = (std::min)(entry.level, static_cast<int>(row->maxLevel));
    std::memcpy(record + 0xE8, &rank, sizeof(rank));
    std::memset(record + 0xEC, 0, 8); // No level bonus or inherited support flags.
    return true;
}

void CollectFitAffinities(fit_elemental::Affinities* result) {
    const auto calculate = At<void(*)(fit_elemental::Affinities*)>(Binding::calculateAffinities);
    calculate(result);
    if (!result->weapon || result->armor != result->weapon + (0x12A0 - 0x638)) return;
    auto* character = result->weapon - 0x638;
    const auto player = Field<std::uint8_t>(character, 0xC);
    const bool preview = fitStatComparison.character == character;
    if (player >= kPlayerCount || (!preview && (Field<std::uint8_t>(character, 0) != 0 ||
        (legacyRuntime && FitPreviewPlayerState(player) != character)))) return;
    const auto fit = preview ? *fitStatComparison.choice : ActiveFit(player);
    if (const auto* slots = ActiveFitMateria(fit, player))
        fit_elemental::Apply(*result, *slots, LoadFitRecord, calculate);
}

bool ApplyLinkedFitMateria(void* context, const outfit_effects::Materia& left,
                           const outfit_effects::Materia& right) {
    alignas(16) std::array<fit_elemental::Record, 2> records{};
    const outfit_effects::Materia* entries[] = {&left, &right};
    for (std::size_t i = 0; i < records.size(); ++i) {
        if (!LoadFitRecord(records[i], *entries[i])) return false;
        auto* record = records[i].data();
        // Native Magnify marks the linked spell source with bit 5.
        const std::uint32_t flags = entries[1 - i]->id == L"M_SUP_001" ? 0x20 : 0;
        std::memcpy(record + 0xF0, &flags, sizeof(flags));
    }
    using Dispatch = void(*)(void*, void*, void*);
    const auto dispatch = ResolveNamedCall<Dispatch, kNamedDispatchLinkedMateria>();
    dispatch(context, records[0].data(), records[1].data());
    return true;
}

void* CollectAbilitiesWithFitMateria(void* context, void* abilities) {
    auto* character = static_cast<std::byte*>(context) - 0x2D8;
    const auto player = Field<std::uint8_t>(character, 0xC);
    if (Field<std::uint8_t>(character, 0) == 0 && player < kPlayerCount) {
        if (const auto* materia = ActiveFitMateria(ActiveFit(player), player)) {
            std::set<int> appliedLinks;
            for (auto it = materia->begin(); it != materia->end(); ++it) {
                const auto& entry = *it;
                if (entry.link) {
                    if (appliedLinks.count(entry.link)) {
                        continue;
                    }
                    const auto partner = std::find_if(it + 1, materia->end(),
                        [&](const auto& candidate) { return candidate.link == entry.link; });
                    if (partner != materia->end() && ApplyLinkedFitMateria(context, entry, *partner)) {
                        appliedLinks.insert(entry.link);
                        continue;
                    }
                }
                const auto* row = FindMateria(entry.id);
                if (!row || entry.level <= 0) {
                    continue;
                }
                const std::wstring_view id(row->id);
                std::string asciiId(id.size(), '\0');
                std::transform(id.begin(), id.end(), asciiId.begin(),
                    [](wchar_t ch) { return static_cast<char>(ch); });
                const auto name = CostumeSpec(asciiId.c_str());
                const auto level = (std::min)(entry.level, static_cast<int>(row->maxLevel));
                using Append = void(*)(void*, std::uint64_t, int, std::uint64_t, void*);
                const auto append = ResolveNamedCall<Append, kNamedAppendMateriaAbility>();
                append(context, name, level, 0, nullptr);
            }
        }
    }
    using Collect = void*(*)(void*, void*);
    const auto collect = ResolveNamedCall<Collect, kNamedCollectNativeAbilities>();
    return collect(context, abilities);
}

void RefreshFitMateria() {
    struct CachedMateria {
        const std::vector<outfit_effects::Materia>* entries{};
        const outfit_effects::Effects* accessoryFit{};
        const outfit_effects::Effects* directFit{};
        outfit_effects::RefreshInputs inputs{};
    };
    static std::array<CachedMateria, kPlayerCount> cached{};
    auto* manager = FitPlayerManager();
    if (!manager) {
        cached = {};
        return;
    }

    const auto revision = fits_shop::EffectRevision();
    for (std::uint8_t player = 0; player < kPlayerCount; ++player) {
        auto& previous = cached[player];
        // Guest defaults have no effects. Only visit their native state for
        // equipped mods or to remove a previously applied effect.
        if (player_roster::IsGuest(player) && !customOutfits[player].custom &&
            !previous.entries && !previous.accessoryFit && !previous.directFit) continue;
        const auto fit = ActiveFit(player);
        auto* state = static_cast<std::byte*>(manager) + 0x88 + player * 0x8BA0;
        // Cloud's story can change the definition without changing his equipped ID.
        const outfit_effects::RefreshInputs inputs{state, fitMateriaGeneration, revision,
            fit.spec, fit.custom, fit.custom ? 0 : CloudFitSpec(fit.spec),
            fitPages::Cache().revisions[player].load()};
        if (previous.inputs.Unchanged(inputs)) continue;

        const auto* entries = ActiveFitMateria(fit, player);
        const auto* accessoryFit = ActiveAccessoryFit(fit, player);
        const auto* directFit = DirectStatFit(fit, player);
        if (entries && entries->empty()) {
            entries = nullptr;
        }
        if (previous.entries == entries && previous.accessoryFit == accessoryFit &&
            previous.directFit == directFit && previous.inputs.SameCharacter(inputs)) {
            previous.inputs = inputs;
            continue;
        }
        const bool sameState = previous.inputs.playerState == state;
        const bool changedDirectStats = directFit || (sameState && previous.directFit);
        const bool refresh = entries || accessoryFit || changedDirectStats ||
            (sameState && (previous.entries || previous.accessoryFit));
        if (refresh && (Field<std::uint8_t>(state, 0) != 0 ||
            Field<std::uint8_t>(state, 0xC) != player)) {
            continue;
        }

        // A character awaiting native initialization must retry next tick.
        previous = {entries, accessoryFit, directFit, inputs};
        if (!refresh) {
            continue;
        }

        // Rebuild the same derived character data as the native player update.
        alignas(16) std::array<std::byte, 0xD0> request{};
        request[0xBC] = std::byte{1};
        std::memcpy(request.data() + 0xC8, &state, sizeof(state));
        ResolveNamedCall<void(*)(void*), kNamedPreviewRecalculate>()(request.data());
        ResolveNamedCall<void(*)(void*), kNamedPreviewDestroyRequest>()(request.data());
        if (auto* window = ResolveResolveWeakObject()(&equipmentWindow);
            window && SelectedPlayer(window) == player) {
            auto* status = Field<void*>(window, 0x4F0);
            if (status && changedDirectStats) {
                // Refresh the same base-stat snapshot the stock comparison panel uses.
                ResolveNamedCall<void(*)(void*, std::uint8_t), kNamedPreviewBaseline>()(
                    static_cast<std::byte*>(status) + 0x410, player);
                if (IsOutfitList(window) && outfitList.highlighted >= 0) {
                    SelectEquipmentPickerRow(window, outfitList.highlighted);
                }
                if (auto* list = Field<void*>(status, 0x400)) {
                    ResolveNamedCall<void(*)(void*), kNamedRefreshItems>()(list);
                }
            }
            const char* const totals[] = {"Txt_Hp_Total", "Txt_Mp_Total"};
            for (std::size_t i = 0; status && i < std::size(totals); ++i) {
                if (auto* label = FindWidget(status, totals[i])) {
                    const auto text = std::to_wstring(Field<int>(state, 0x94 + i * sizeof(int)));
                    const auto length = static_cast<int>(text.size() + 1);
                    SetText(label, {text.c_str(), length, length});
                }
            }
        }
    }
}

void BuildMainMenuSpellsWithFits(void* context, GameArray<std::uint64_t>* spells,
                                 std::uint8_t player, std::uint64_t nativeArgument,
                                 bool resolveAlternateAbilities) {
    using BuildSpells = void(*)(void*, GameArray<std::uint64_t>*, std::uint8_t, std::uint64_t, bool);
    const auto build = ResolveNamedCall<BuildSpells, kNamedBuildMainMenuSpells>();
    build(
        context, spells, player, nativeArgument, resolveAlternateAbilities);
    if (player != 2 || !OutfitModifiersEnabled(player)) {
        return;
    }

    const auto* materia = ActiveFitMateria(ActiveFit(player), player);
    if (!materia) {
        return;
    }
    const auto comet = std::find_if(materia->begin(), materia->end(),
        [](const auto& materia) { return materia.id == L"M_MAG_103"; });
    if (comet == materia->end()) {
        return;
    }

    const std::uint64_t spellIds[] = {
        CostumeSpec("M_MAG_103_atk001_01"), CostumeSpec("M_MAG_103_atk002_01"),
    };
    for (int level = 0; level < (std::min)(comet->level, 2); ++level) {
        const auto spell = spellIds[level];
        if (spells->count && std::find(spells->data, spells->data + spells->count, spell) !=
            spells->data + spells->count) {
            continue;
        }
        if (spells->count == spells->capacity) {
            ResolveNamedCall<void(*)(GameArray<std::uint64_t>*, int), kNamedGrowSpellList>()(spells, spells->count + 1);
        }
        const_cast<std::uint64_t*>(spells->data)[spells->count++] = spell;
    }
}

using BattleStartEffects = GameArray<const std::byte*>;

bool AppendBattleStartStatus(BattleStartEffects* list, std::uint64_t statusName,
                             std::array<std::byte, 0x20>& entry) {
    for (int i = 0; i < list->count; ++i) {
        const auto* existing = list->data[i];
        if (!existing) continue;
        const auto type = std::to_integer<std::uint8_t>(existing[8]);
        std::uint64_t status{};
        std::memcpy(&status, existing + 0x14, sizeof(status));
        if (type >= 0x80 && type <= 0x82 && status == statusName) {
            return false;
        }
    }

    // The native battle-start pass reads these fields and passes the status to
    // the actor. It owns the pointer array and only borrows its entries.
    entry[8] = std::byte{0x80};
    constexpr float tier = 1.0f;
    std::memcpy(entry.data() + 0x0C, &tier, sizeof(tier));
    std::memcpy(entry.data() + 0x14, &statusName, sizeof(statusName));
    const auto index = list->count++;
    if (list->count > list->capacity) {
        ResolveNamedCall<void(*)(BattleStartEffects*), kNamedGrowNativeArray>()(list);
    }
    const_cast<const std::byte**>(list->data)[index] = entry.data();
    return true;
}

BattleStartEffects* CollectBattleStartEffectsWithFits(BattleStartEffects* list, std::uint8_t player) {
    using CollectEffects = BattleStartEffects*(*)(BattleStartEffects*, std::uint8_t);
    const auto collect = ResolveNamedCall<CollectEffects, kNamedCollectBattleStartEffects>();
    auto* result = collect(list, player);
    if (player >= kPlayerCount || !OutfitModifiersEnabled(player)) {
        return result;
    }
    const auto choice = ActiveFit(player);
    if (!choice.custom && !choice.spec) return result;
    const auto* effects = OutfitEffects(choice);
    if (!effects) {
        return result;
    }
    // Each status needs its own record because the native list borrows pointers.
    alignas(8) static thread_local std::array<std::byte, 0x20> regen{}, reraise{};
    if (effects->passives.regenOnBattleStart &&
        AppendBattleStartStatus(list, CostumeSpec("BSC_Regeneration"), regen)) {
        Log("FITS queued Regen in the native battle-start status pass\r\n");
    }
    if (effects->passives.autoLife &&
        AppendBattleStartStatus(list, CostumeSpec("BSC_Reraise"), reraise)) {
        Log("FITS queued Auto-Life in the native battle-start status pass\r\n");
    }
    alignas(8) static thread_local std::array<std::array<std::byte, 0x20>,
        std::size(outfit_effects::passiveDefinitions)> openingRecords{};
    for (std::size_t i = 0; i < openingRecords.size(); ++i) {
        const auto& effect = outfit_effects::passiveDefinitions[i];
        if (effect.openingStatus && std::find(effects->passives.effects.begin(),
                effects->passives.effects.end(), effect.id) != effects->passives.effects.end() &&
            AppendBattleStartStatus(list, CostumeSpec(effect.openingStatus), openingRecords[i])) {
            Log("FITS queued opening status: ");
            Log(effect.openingStatus);
            Log("\r\n");
        }
    }
    return result;
}

using BattleApFunction = void(*)(void*, std::uint8_t, int);
BattleApFunction originalBattleAp{};

void ApplyBattleApWithFits(void* context, std::uint8_t player, int amount) {
    originalBattleAp(context, player, amount);
    if (amount <= 0 || player >= kPlayerCount) {
        return;
    }

    const auto choice = ActiveFit(player);
    if (!choice.custom && player_roster::IsGuest(player)) return;
    if (!choice.custom && player == 0) {
        // Even when the dirty model displays EX SOLDIER's stats, flashback
        // battles must never advance the present-day default.
        if (choice.spec == CostumeSpec(kCloudFlashback)) return;
        const auto* costume = FindCostume(choice.spec);
        if (costume && costume->isDefault && InNibelheimFlashback()) return;
    }
    const auto key = OutfitProgressionKey(choice);
    if (key.empty()) {
        return;
    }
    const auto* effects = OutfitEffects(choice);
    if (!effects || effects->progression.empty()) {
        fits_shop::AwardOutfitAp(key, amount);
        return;
    }
    const auto nextRankAp = outfit_effects::ResolveProgression(*effects, fits_shop::OutfitAp(key)).nextRankAp;
    if (!nextRankAp) {
        return;
    }
    fits_shop::AwardOutfitAp(key, amount);
    if (fits_shop::OutfitAp(key) < static_cast<std::uint64_t>(*nextRankAp)) {
        return;
    }
    auto name = choice.custom ? CustomLabel(importedOutfits[choice.custom - 1]) :
        ResolveGameText(FindCostume(choice.spec)->text.data, nullptr);
    if (name.empty()) {
        name = L"FIT";
    }
    const auto message = name + L" leveled up.";
    const auto size = static_cast<int>(message.size() + 1);
    const GameArray<wchar_t> text{message.c_str(), size, size};
    // Use the same notification category and style as Materia level-up.
    ResolveNamedCall<void(*)(std::uint8_t, const GameArray<wchar_t>*, std::uint8_t, bool, bool), kNamedShowRankUpNotice>()(0x0D, &text, 2, false, false);
}

struct Patch {
    void* site;
    std::uint8_t expected[5];
    std::uint8_t replacement[5];
    const void* handler;
};

std::uintptr_t DirectCallTarget(std::uintptr_t site) {
    std::int32_t displacement;
    std::memcpy(&displacement, reinterpret_cast<const void*>(site + 1), sizeof(displacement));
    return site + 5 + displacement;
}

Patch CheckedCallPatch(void* site, const void* target, const void* handler) {
    // Compare against the call to the resolved callee in this executable.
    const auto displacement = static_cast<std::int32_t>(
        reinterpret_cast<std::intptr_t>(target) - (reinterpret_cast<std::intptr_t>(site) + 5));
    Patch patch{site, {0xE8}, {}, handler};
    std::memcpy(patch.expected + 1, &displacement, sizeof(displacement));
    return patch;
}

Patch EquipmentPatch(EquipmentCall call, const void* handler) {
    return CheckedCallPatch(At<void*>(call.site), At<const void*>(call.target), handler);
}

bool VerifyEquipmentCalls(const EquipmentRuntime& runtime) {
    for (const auto call : {runtime.setupCategory, runtime.selectCategory, runtime.pressCategory,
                           runtime.refreshCategories, runtime.setupPicker, runtime.selectPicker,
                           runtime.pressPicker}) {
        const auto patch = EquipmentPatch(call, nullptr);
        if (std::memcmp(patch.site, patch.expected, sizeof(patch.expected)) != 0) {
            return false;
        }
    }
    return true;
}

bool WriteBytes(void* address, const void* bytes, std::size_t length) {
    DWORD protection;
    if (!VirtualProtect(address, length, PAGE_EXECUTE_READWRITE, &protection)) {
        return false;
    }
    std::memcpy(address, bytes, length);
    FlushInstructionCache(GetCurrentProcess(), address, length);
    DWORD unused;
    VirtualProtect(address, length, protection, &unused);
    return true;
}

bool WriteBytes(Binding binding, const void* bytes, std::size_t length) {
    return WriteBytes(At<void*>(binding), bytes, length);
}

std::byte* AllocateNearGame() {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    const auto granularity = info.dwAllocationGranularity;
    const auto origin = reinterpret_cast<std::uintptr_t>(game) & ~(granularity - 1ULL);
    // All call sites must be within a signed 32-bit displacement of the stubs.
    for (std::uintptr_t distance = 0x10000000; distance < 0x70000000; distance += granularity) {
        if (auto address = VirtualAlloc(reinterpret_cast<void*>(origin + distance), 4096,
                                       MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {
            return static_cast<std::byte*>(address);
        }
    }
    return nullptr;
}

template<mesh_compatibility::Target target>
bool InstallNativeOutfitMount() {
    constexpr auto site = Binding::nativeOutfitMountSite;
    constexpr std::uint8_t expected[] = {0x48, 0x8B, 0x01, 0xFF, 0x50, 0x48};
    if (std::memcmp(At<const void*>(site), expected, sizeof(expected)) != 0) {
        return false;
    }
    auto* stub = AllocateNearGame();
    if (!stub) {
        return false;
    }
    constexpr std::uint8_t jump[] = {0xFF, 0x25, 0, 0, 0, 0};
    const auto handler = &MountDiscoveredOutfit<target>;
    std::memcpy(stub, jump, sizeof(jump));
    std::memcpy(stub + sizeof(jump), &handler, sizeof(handler));
    DWORD protection;
    if (!VirtualProtect(stub, 4096, PAGE_EXECUTE_READ, &protection)) {
        VirtualFree(stub, 0, MEM_RELEASE);
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), stub, sizeof(jump) + sizeof(handler));
    const auto relative = static_cast<std::int32_t>(
        reinterpret_cast<std::intptr_t>(stub) - (At<std::intptr_t>(site) + 5));
    std::uint8_t replacement[] = {0xE8, 0, 0, 0, 0, 0x90};
    std::memcpy(replacement + 1, &relative, sizeof(relative));
    if (!WriteBytes(site, replacement, sizeof(replacement))) {
        VirtualFree(stub, 0, MEM_RELEASE);
        return false;
    }
    return true;
}

void SetPickerText104(void* label, const GameArray<wchar_t>& text) {
    if (!label) return;
    GameArray<wchar_t> owned{};
    using CopyString = GameArray<wchar_t>*(*)(GameArray<wchar_t>*, const GameArray<wchar_t>*);
    using SetOwnedText = void(*)(void*, GameArray<wchar_t>*);
    // The native setter consumes its FString.
    auto* copy = At<CopyString>(Binding::copyGameString)(&owned, &text);
    At<SetOwnedText>(Binding::setOwnedPickerText)(label, copy);
}

template<class Calls>
bool InstallCheckedCalls(Calls& patches);

struct CallbackPatch {
    Binding slot;
    const void* expected;
    const void* replacement;
};

template<class Calls, class Callbacks>
bool InstallCheckedCalls(Calls& patches, const Callbacks& callbacks) {
    const auto callbackCount = std::size(callbacks);
    for (const auto& patch : patches) {
        if (std::memcmp(patch.site, patch.expected, sizeof(patch.expected))) return false;
    }
    for (const auto& callback : callbacks) {
        if (*At<const void**>(callback.slot) != callback.expected) return false;
    }
    std::size_t installed = 0;
    for (; installed < callbackCount; ++installed) {
        const auto& callback = callbacks[installed];
        if (!WriteBytes(callback.slot, &callback.replacement, sizeof(callback.replacement))) break;
    }
    if (installed == callbackCount && InstallCheckedCalls(patches)) return true;
    while (installed) {
        const auto& callback = callbacks[--installed];
        WriteBytes(callback.slot, &callback.expected, sizeof(callback.expected));
    }
    return false;
}

bool InstallShopHooks104() {
    Patch patches[] = {
        EquipmentPatch({Binding::shopBuildSite, Binding::buildShopProducts}, reinterpret_cast<const void*>(BuildShopProducts)),
        EquipmentPatch({Binding::shopReserveNamesSite, Binding::reserveShopProductNames}, reinterpret_cast<const void*>(AppendFitsToShopProducts)),
        EquipmentPatch({Binding::shopSortSite, Binding::equipmentSetItemCount}, reinterpret_cast<const void*>(SortShopProductsForDisplay)),
        EquipmentPatch({Binding::shopIconSite, Binding::getShopProductIcon}, reinterpret_cast<const void*>(ShopProductIcon)),
        EquipmentPatch({Binding::shopIconRepeatSite, Binding::getShopProductIcon}, reinterpret_cast<const void*>(ShopProductIcon)),
        EquipmentPatch({Binding::shopDetailsSite, Binding::showShopProductDetails}, reinterpret_cast<const void*>(RenderShopProductDetails)),
        EquipmentPatch({Binding::shopConfirmationSite, Binding::formatShopBuyConfirmation}, reinterpret_cast<const void*>(FormatShopBuyConfirmation)),
        EquipmentPatch({Binding::shopStockSite, Binding::checkShopProductStock}, reinterpret_cast<const void*>(ShopCanAffordProduct)),
        EquipmentPatch({Binding::shopStockRepeatSite, Binding::checkShopProductStock}, reinterpret_cast<const void*>(ShopCanAffordProduct)),
        EquipmentPatch({Binding::shopStockCheckoutSite, Binding::checkShopProductStock}, reinterpret_cast<const void*>(ShopCanAffordProduct)),
    };
    const CallbackPatch callbacks[] = {
        {Binding::shopQuantitySlot, At<void*>(Binding::setShopPurchaseQuantity), reinterpret_cast<const void*>(SetShopPurchaseQuantity)},
        {Binding::shopAffordabilitySlot, At<void*>(Binding::shopCheckAffordability), reinterpret_cast<const void*>(ShopCanAffordProduct)},
        {Binding::shopPurchaseSlot, At<void*>(Binding::commitShopPurchase), reinterpret_cast<const void*>(CommitShopPurchase)},
    };
    return InstallCheckedCalls(patches, callbacks);
}

bool InstallChangingRoomHooks104() {
    Patch patches[] = {
        EquipmentPatch({Binding::roomBuildSite, Binding::buildChangingRoom}, reinterpret_cast<const void*>(BuildChangingRoom)),
        EquipmentPatch({Binding::roomSetupSite, Binding::setupChangingRoomRow}, reinterpret_cast<const void*>(SetupChangingRoomOutfit)),
        EquipmentPatch({Binding::roomHighlightSite, Binding::highlightChangingRoomRow}, reinterpret_cast<const void*>(HighlightChangingRoomOutfit)),
        EquipmentPatch({Binding::roomPressSite, Binding::pressChangingRoomOutfit}, reinterpret_cast<const void*>(PressChangingRoomOutfit)),
        EquipmentPatch({Binding::roomAppendSite, Binding::findNamedPanel}, reinterpret_cast<const void*>(AppendChangingRoomOutfits)),
        EquipmentPatch({Binding::roomFocusSite, Binding::selectListItem}, reinterpret_cast<const void*>(FocusChangingRoomOutfit)),
        EquipmentPatch({Binding::roomCanPressSite, Binding::testChangingRoomOutfit}, reinterpret_cast<const void*>(CanPressChangingRoomOutfit)),
        EquipmentPatch({Binding::roomCommitSite, Binding::setCostumeVariant}, reinterpret_cast<const void*>(CommitChangingRoomVariant)),
        EquipmentPatch({Binding::roomFieldUpdateSite, Binding::requestFieldUpdate}, reinterpret_cast<const void*>(UpdateFieldAfterChangingRoom)),
        EquipmentPatch({Binding::closeConfirmedMessageSite, Binding::closeMessagePanel}, reinterpret_cast<const void*>(CloseConfirmedMessage)),
    };
    const CallbackPatch callbacks[] = {
        {Binding::changingRoomKeyDownSlot, At<void*>(Binding::changingRoomKeyDown),
         reinterpret_cast<const void*>(ChangingRoomKeyDown)},
    };
    return InstallCheckedCalls(patches, callbacks);
}

bool InstallFitsEquip104() {
    Patch patches[] = {
        EquipmentPatch({Binding::menuTickSite, Binding::tickMenuPreview},
                       reinterpret_cast<const void*>(TickMenuPreview)),
        EquipmentPatch({Binding::activeFieldJobTickSite, Binding::tickFieldOutfitJob}, reinterpret_cast<const void*>(TickFieldOutfitJob)),
        EquipmentPatch({Binding::queuedFieldJobTickSite, Binding::tickFieldOutfitJob}, reinterpret_cast<const void*>(TickFieldOutfitJob)),
        EquipmentPatch({Binding::classifyFieldChangeSite, Binding::classifyFieldOutfitChange}, reinterpret_cast<const void*>(ClassifyFieldOutfitChange)),
        EquipmentPatch({Binding::fieldPlayerComparisonSite, Binding::getFieldPlayer}, reinterpret_cast<const void*>(FieldOutfitRebuildComparison)),
        EquipmentPatch({Binding::partyActorSpawnSite, Binding::spawnPartyActor}, reinterpret_cast<const void*>(SpawnPartyActor)),
        EquipmentPatch({Binding::spawnCompanionActorSite, Binding::spawnPartyActor}, reinterpret_cast<const void*>(SpawnPartyActor)),
        EquipmentPatch({Binding::readSaveSite, Binding::readSave}, reinterpret_cast<const void*>(LoadWithShopOwnership)),
        EquipmentPatch({Binding::writeSaveSite, Binding::writeSave}, reinterpret_cast<const void*>(SaveWithShopOwnership)),
        EquipmentPatch({Binding::newGameOptionsSite, Binding::openNewGameOptions}, reinterpret_cast<const void*>(OpenNewGameOptions)),
    };
    return MaterialPackSetter() && InstallCheckedCalls(patches);
}

bool InstallSharedBattleHooks104() {
    originalBattleAp = At<BattleApFunction>(Binding::battleApTarget);
    Patch patches[] = {
        EquipmentPatch({Binding::battleApSite, Binding::battleApTarget},
                       reinterpret_cast<const void*>(ApplyBattleApWithFits)),
        EquipmentPatch({Binding::battleStartEffectsSite, Binding::battleStartEffectsTarget},
                       reinterpret_cast<const void*>(CollectBattleStartEffectsWithFits)),
        EquipmentPatch({Binding::mainMenuSpellsSite, Binding::mainMenuSpellsTarget},
                       reinterpret_cast<const void*>(BuildMainMenuSpellsWithFits)),
        EquipmentPatch({Binding::collectAbilitiesWithFitMateriaSite, Binding::collectNativeAbilities},
                       reinterpret_cast<const void*>(CollectAbilitiesWithFitMateria)),
    };
    return InstallCheckedCalls(patches);
}

bool ConnectEquipmentLayout() {
    static const RF_FitsPair pair{sizeof(RF_FitsPair), RF_FitsPairVersion,
        [](void* window, void* reply, const void* geometry, const void* event) {
            return EquipmentKeyDown(window, reply, const_cast<void*>(geometry), const_cast<void*>(event));
        }};
    equipmentConnected = connectEquipment(&pair) != 0;
    return equipmentConnected;
}

bool InstallFitsPreview104() {
    constexpr std::uint8_t setterPrefix[] = {0x48,0x89,0x5c,0x24,0x10,0x57,0xb8,0x50,0,0,0};
    constexpr std::uint8_t copyPrefix[] = {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57};
    if (!legacyRuntime ||
        std::memcmp(At<const void*>(Binding::copyGameString), copyPrefix, sizeof(copyPrefix)) ||
        std::memcmp(At<const void*>(Binding::setOwnedPickerText), setterPrefix, sizeof(setterPrefix))) return false;
    std::vector<Patch> patches = {
        EquipmentPatch({Binding::collectMateriaStatsSite, Binding::mergeArmorStats}, reinterpret_cast<const void*>(CollectStatsWithFitMateria)),
        EquipmentPatch({Binding::calculateAffinitiesSite, Binding::calculateAffinities}, reinterpret_cast<const void*>(CollectFitAffinities)),
        EquipmentPatch({Binding::calculateStatsSite, Binding::calculateCharacterStats}, reinterpret_cast<const void*>(CalculateCharacterStatsWithFits)),
        EquipmentPatch({Binding::mergeDerivedStatsSite, Binding::mergeDerivedStats}, reinterpret_cast<const void*>(MergeFitDerivedStats)),
        EquipmentPatch(kEquipment.setupCategory, reinterpret_cast<const void*>(SetupCategory)),
        EquipmentPatch(kEquipment.selectCategory, reinterpret_cast<const void*>(SelectCategory)),
        EquipmentPatch(kEquipment.pressCategory, reinterpret_cast<const void*>(PressCategory)),
        EquipmentPatch(kEquipment.setupPicker, reinterpret_cast<const void*>(SetupEquipmentPickerRow)),
        EquipmentPatch(kEquipment.selectPicker, reinterpret_cast<const void*>(SelectEquipmentPickerRow)),
        EquipmentPatch(kEquipment.pressPicker, reinterpret_cast<const void*>(PressEquipmentPickerRow)),
        EquipmentPatch({Binding::backEquipmentPickerSite, Binding::backEquipmentPicker}, reinterpret_cast<const void*>(BackOutfitList)),
        EquipmentPatch({Binding::switchOutfitMemberPreviousSite, Binding::switchToPreviousPickerMember},
                       reinterpret_cast<const void*>(SwitchOutfitMember<kNamedSwitchToPreviousPickerMember>)),
        EquipmentPatch({Binding::switchOutfitMemberNextSite, Binding::switchToNextPickerMember},
                       reinterpret_cast<const void*>(SwitchOutfitMember<kNamedSwitchToNextPickerMember>)),
        EquipmentPatch({Binding::setupStatusRowSite, Binding::setupStatusRow}, reinterpret_cast<const void*>(SetupStatusRow)),
    };
    if (hosted) return ConnectEquipmentLayout() && InstallCheckedCalls(patches);
    patches.insert(patches.end(), {
        EquipmentPatch(kEquipment.refreshCategories, reinterpret_cast<const void*>(RefreshCategories)),
        EquipmentPatch({Binding::setupExpandedStatusRowSite, Binding::setupExpandedStatusRow}, reinterpret_cast<const void*>(SetupExpandedStatusRow)),
        EquipmentPatch({Binding::refreshCharacterSelectorSite, Binding::refreshCharacterSelector},
                       reinterpret_cast<const void*>(RefreshCharacterSelectorAttributes)),
    });
    const CallbackPatch callbacks[] = {
        {Binding::equipmentKeyDownSlot, At<void*>(Binding::equipmentKeyDown),
         reinterpret_cast<const void*>(EquipmentKeyDown)},
    };
    return InstallCheckedCalls(patches, callbacks);
}

template<class Calls>
bool InstallCheckedCalls(Calls& patches) {
    for (const auto& patch : patches) {
        if (std::memcmp(patch.site, patch.expected, sizeof(patch.expected))) return false;
    }
    auto* stubs = AllocateNearGame();
    if (!stubs) return false;
    for (std::size_t i = 0; i < std::size(patches); ++i) {
        auto& patch = patches[i];
        auto* stub = stubs + 16 * i;
        constexpr std::uint8_t jump[] = {0xff,0x25,0,0,0,0};
        std::memcpy(stub, jump, sizeof(jump));
        std::memcpy(stub + sizeof(jump), &patch.handler, sizeof(patch.handler));
        const auto relative = static_cast<std::int32_t>(
            reinterpret_cast<std::intptr_t>(stub) - (reinterpret_cast<std::intptr_t>(patch.site) + 5));
        patch.replacement[0] = patch.expected[0]; // Preserve CALL vs tail JMP.
        std::memcpy(patch.replacement + 1, &relative, sizeof(relative));
    }
    DWORD protection;
    if (!VirtualProtect(stubs, 4096, PAGE_EXECUTE_READ, &protection)) {
        VirtualFree(stubs, 0, MEM_RELEASE);
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), stubs, 16 * std::size(patches));
    for (std::size_t i = 0; i < std::size(patches); ++i) {
        const auto& patch = patches[i];
        if (WriteBytes(patch.site, patch.replacement, sizeof(patch.replacement))) continue;
        while (i) {
            const auto& previous = patches[--i];
            WriteBytes(previous.site, previous.expected, sizeof(previous.expected));
        }
        VirtualFree(stubs, 0, MEM_RELEASE);
        return false;
    }
    return true;
}

namespace zack_menu {
using Route = std::uint8_t(*)();
using Predicate = bool(*)();
using BlueprintFlag = void(*)(void*, void*, bool*);
Route original{};
Predicate fieldMenuAvailable{}, inBattle{};
BlueprintFlag skipPause{}, stable{};

bool ReadFlag(BlueprintFlag query) {
    // These two verified no-argument wrappers only advance FFrame::Code.
    alignas(16) std::byte frame[0x28]{};
    bool value{};
    query(nullptr, frame, &value);
    return value;
}

// Parallel has its own menu even after the field menu is unlocked. Its
// unconditional Materia & Equipment row differs from Save / Load in the
// visibility result. Change only that result, never the story flags.
weapon_appearance::ResidentTable conditions;
std::byte* changedRow{};
constexpr std::uint32_t hidden = 1, visible = 2;
constexpr std::size_t visibility = 0x18;

bool ShowEquipment() {
    if (!conditions.Valid()) changedRow = nullptr;
    if (!conditions.Load("EndDataObjectMainMenuCondition", "MainMenuCondition", 0x24)) return false;
    auto* row = conditions.data.Find(CostumeSpec("Parallel_MateriaEquip_00"));
    constexpr std::uint32_t expected[]{0, 0, 0, 0, 2, 1, hidden, 0, 1};
    if (!row) return false;
    if (weapon_data::Read<std::uint32_t>(row + visibility) == visible) return true;
    if (std::memcmp(row, expected, sizeof(expected))) return false;
    std::memcpy(row + visibility, &visible, sizeof(visible));
    changedRow = row;
    return true;
}

bool ZackLeadsParty() {
    return ResolveNamedCall<std::uint8_t(*)(), kNamedGetFieldPlayer>()() == player_roster::zack;
}

void RestoreOutsideZack() {
    if (!changedRow || ZackLeadsParty()) return;
    if (conditions.Valid() && weapon_data::Read<std::uint32_t>(changedRow + visibility) == visible)
        std::memcpy(changedRow + visibility, &hidden, sizeof(hidden));
    changedRow = nullptr;
}

bool PauseRequested() {
    if (GetAsyncKeyState(VK_SHIFT) < 0) return true;
    if (const auto read = GamepadStateReader()) {
        for (DWORD id = 0; id < XUSER_MAX_COUNT; ++id) {
            XINPUT_STATE state{};
            if (read(id, &state) == ERROR_SUCCESS &&
                (state.Gamepad.wButtons & XINPUT_GAMEPAD_LEFT_SHOULDER)) return true;
        }
    }
    return false;
}

std::uint8_t SelectMenu() {
    constexpr std::uint8_t pause = 1, mainMenu = 4;
    const auto route = original();
    // Later interludes can already open Main Menu, but Parallel still hides
    // Materia & Equipment. Chapter 14 also uses Parallel while Cloud leads.
    if ((route != pause && route != mainMenu) || !ZackLeadsParty() || inBattle() ||
        !fieldMenuAvailable() || ReadFlag(skipPause) || !ReadFlag(stable) ||
        (route == pause && PauseRequested())) return route;
    if (!ShowEquipment()) Log("Zack field menu: MainMenuCondition unavailable, using the stock main menu\r\n");
    return mainMenu;
}

bool Install(const rebirth_addr::Result& site) {
    // Patch only the Options button's route selection, leaving every other
    // consumer of the field flags and stfComn_Release_MainMenu unchanged.
    if (!site) return false;
    const auto route = DirectCallTarget(site.address);
    const auto check = route + 0x128;
    if (!rebirth_addr::pattern_at(check, "E8 ?? ?? ?? ?? 84 C0 74 4C 41 B8 01 00 00 00 48 8D 15") ||
        !rebirth_addr::pattern_at(check + 0x43, "8B 81 7C 26 A1 01 03 81 CC 23 A1 01 75 8B B3 04 EB 18"))
        return false;
    const auto field = FindRegisteredNative("IsEnableFieldFullScreenMainMenu", 0x2C,
        [](std::uintptr_t wrapper, const ImageSection&, const ImageSection&) -> std::uintptr_t {
            if (!rebirth_addr::pattern_at(wrapper + 0x1B, "48 01 42 20 E8 ?? ?? ?? ?? 88 03 48 83 C4 20 5B C3")) return 0;
            return DirectCallTarget(wrapper + 0x1F);
        });
    const auto battle = FindRegisteredNative("IsDuringBattle", 0x27,
        [](std::uintptr_t wrapper, const ImageSection& code, const ImageSection&) -> std::uintptr_t {
            if (!rebirth_addr::pattern_at(wrapper + 0x16, "48 01 42 20 E8 ?? ?? ?? ?? 41 88 00 48 83 C4 28 C3")) return 0;
            const auto target = DirectCallTarget(wrapper + 0x1A);
            return code.Contains(target, 1) ? target : 0;
        });
    const auto skip = FindRegisteredNative("IsEnableSkipPauseMenu", 0x2E,
        [](std::uintptr_t wrapper, const ImageSection&, const ImageSection&) -> std::uintptr_t {
            return rebirth_addr::pattern_at(wrapper,
                "33 C0 48 39 42 20 0F 95 C0 48 01 42 20 48 8B 05 ?? ?? ?? ?? 48 8B 88 70 01 00 00 "
                "8B 81 6C 26 A1 01 03 81 BC 23 A1 01 0F 95 C1 41 88 08 C3") ? wrapper : 0;
        });
    const auto ready = FindRegisteredNative("IsStable", 0x2E,
        [](std::uintptr_t wrapper, const ImageSection&, const ImageSection&) -> std::uintptr_t {
            return rebirth_addr::pattern_at(wrapper,
                "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 33 C0 48 39 42 20 0F 95 C0 48 01 42 20 "
                "48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 41 88 00 48 83 C4 28 C3") ? wrapper : 0;
        });
    if (!field || field != DirectCallTarget(check) || !battle || !skip || !ready) return false;
    original = reinterpret_cast<Route>(route);
    fieldMenuAvailable = reinterpret_cast<Predicate>(field);
    inBattle = reinterpret_cast<Predicate>(battle);
    skipPause = reinterpret_cast<BlueprintFlag>(skip);
    stable = reinterpret_cast<BlueprintFlag>(ready);
    Patch patches[]{CheckedCallPatch(reinterpret_cast<void*>(site.address), reinterpret_cast<const void*>(route),
                                     reinterpret_cast<const void*>(SelectMenu))};
    return InstallCheckedCalls(patches);
}
}

bool InstallZackGearLocks(const rebirth_addr::Result& remove) {
    // The two slot handlers, quick removal, and the party-wide editor share
    // the same per-player materia query. Intercept its final flag read only.
    const auto slotCheck = [](std::uintptr_t wrapper, const ImageSection& code,
                              const ImageSection&) -> std::uintptr_t {
        if (!rebirth_addr::pattern_at(wrapper + 0x137, "E8")) return 0;
        const auto slot = DirectCallTarget(wrapper + 0x137);
        if (!code.Contains(slot, 0xC4) || !rebirth_addr::pattern_at(slot + 0xA0,
            "48 63 8B A0 07 00 00 48 8B 83 A0 05 00 00 40 8A 3C 01 40 8A CF E8 ?? ?? ?? ?? "
            "40 8A D7 48 8B CB 84 C0 75 0A")) return 0;
        const auto check = DirectCallTarget(slot + 0xB5);
        return code.Contains(check, 0x52) ? check : 0;
    };
    const auto check = FindRegisteredNative("OnArmorMateriaPressedItem", 0x13C, slotCheck);
    if (!check || check != FindRegisteredNative("OnWeaponMateriaPressedItem", 0x13C, slotCheck) ||
        !rebirth_addr::pattern_at(check + 0x3B,
            "0F B6 C1 48 8D 0D ?? ?? ?? ?? 48 8D 0C C1 48 83 C4 28 E9")) return false;
    const auto read = ResolveNamedCall<bool(*)(const std::uint64_t*), kNamedTestStoryFlag>();
    if (DirectCallTarget(check + 0x4D) != reinterpret_cast<std::uintptr_t>(read)) return false;
    const auto flags = DirectCallTarget(check + 0x40);
    guest_equipment::zackMateriaFlag = reinterpret_cast<const std::uint64_t*>(flags) + player_roster::zack;
    auto materia = CheckedCallPatch(reinterpret_cast<void*>(check + 0x4D), reinterpret_cast<const void*>(read),
                                    reinterpret_cast<const void*>(guest_equipment::CanEditMateria));
    materia.expected[0] = 0xE9;

    // Armor and accessory quick removal bypass the normal category press.
    if (!remove) return false;
    Patch patches[]{
        materia,
        CheckedCallPatch(reinterpret_cast<void*>(remove.address + 11),
            reinterpret_cast<const void*>(guest_equipment::original),
            reinterpret_cast<const void*>(guest_equipment::CanRemoveGear)),
    };
    return InstallCheckedCalls(patches);
}

bool InstallGuestEquipmentAccess() {
    // Both Steam layouts use the same three calls for the lock animation,
    // opening the category, and confirming an item. Leave all other callers
    // (including Materia, armor/accessory removal, and story checks) alone.
    auto* setup = At<std::uint8_t*>(kEquipment.setupCategory.target) + 0x101;
    auto* press = At<std::uint8_t*>(kEquipment.pressCategory.target) + 0x6E;
    auto* confirm = At<std::uint8_t*>(kEquipment.pressPicker.target) + 0x8E;
    constexpr std::uint8_t lockBranch[]{0x84, 0xC0, 0x75, 0x07, 0x48, 0x8B, 0x15};
    constexpr std::uint8_t openBranch[]{0x84, 0xC0, 0x75, 0x43, 0x48, 0x63, 0x87};
    constexpr std::uint8_t confirmBranch[]{0x84, 0xC0, 0x75, 0x10, 0x40, 0x8A, 0xD7};
    if (*setup != 0xE8 || *press != 0xE8 || *confirm != 0xE8 ||
        std::memcmp(setup + 0x21, lockBranch, sizeof(lockBranch)) ||
        std::memcmp(press + 5, openBranch, sizeof(openBranch)) ||
        std::memcmp(confirm + 5, confirmBranch, sizeof(confirmBranch))) return false;

    const auto target = DirectCallTarget(reinterpret_cast<std::uintptr_t>(press));
    if (DirectCallTarget(reinterpret_cast<std::uintptr_t>(setup)) != target ||
        DirectCallTarget(reinterpret_cast<std::uintptr_t>(confirm)) != target) return false;
    guest_equipment::original = reinterpret_cast<guest_equipment::CanChange>(target);
    const auto* native = reinterpret_cast<const void*>(target);
    const auto* handler = reinterpret_cast<const void*>(guest_equipment::CanChangeHere);
    Patch patches[]{
        CheckedCallPatch(setup, native, handler),
        CheckedCallPatch(press, native, handler),
        CheckedCallPatch(confirm, native, handler),
    };
    return InstallCheckedCalls(patches);
}

bool InstallGuestCategoryHover(const std::array<rebirth_addr::Result, 2>& sites) {
    const auto setup = At<std::uintptr_t>(kEquipment.setupCategory.target) + 0x101;
    if (!rebirth_addr::pattern_at(setup - 0x42, "48 8B 15") ||
        !rebirth_addr::pattern_at(setup - 0x33, "48 8B 15")) return false;
    // RIP-relative animation names must be the same ones reset by SetupCategory.
    const auto normal = DirectCallTarget(setup - 0x42 + 2);
    for (const auto& site : sites) {
        if (!site || DirectCallTarget(site.address - 0x11) != reinterpret_cast<std::uintptr_t>(guest_equipment::original) ||
            DirectCallTarget(site.address + 2) != normal ||
            DirectCallTarget(site.address + 0xE + 2) != DirectCallTarget(setup - 0x33 + 2)) return false;
    }
    guest_equipment::enabledHover = reinterpret_cast<const std::uint64_t*>(normal);
    const auto play = reinterpret_cast<const void*>(
        ResolveNamedCall<void(*)(void*, std::uint64_t, float, int, int, float), kNamedPlayWidgetAnimation>());
    const auto handler = reinterpret_cast<const void*>(guest_equipment::PlayCategoryHover);
    Patch patches[]{
        CheckedCallPatch(reinterpret_cast<void*>(sites[0].address + 0x38), play, handler),
        CheckedCallPatch(reinterpret_cast<void*>(sites[1].address + (legacyRuntime ? 0x38 : 0x35)), play, handler),
    };
    return InstallCheckedCalls(patches);
}

// AddNotification returns an Unreal TSharedPtr through caller-owned storage.
struct ScreenshotNotification {
    void* item;
    void* referenceController;
};
using AddScreenshotNotification = ScreenshotNotification* (*)(void*, ScreenshotNotification*, const void*);
AddScreenshotNotification addScreenshotNotification;

ScreenshotNotification* ShowScreenshotNotification(void* manager, ScreenshotNotification* result,
                                                   const void* info) {
    if (!native_portrait::SuppressScreenshotNotification()) {
        return addScreenshotNotification(manager, result, info);
    }
    *result = {};
    return result;
}

bool InstallScreenshotNotificationHook(const rebirth_addr::Result& site) {
    // Start at the localized success text and verify the AddNotification call
    // after the screenshot has been written. Other Slate notifications bypass this site.
    if (!site) return false;
    const auto target = DirectCallTarget(site.address);
    if (!rebirth_addr::pattern_at(target, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 B8 60 00 00 00 E8"
                                        " ?? ?? ?? ?? 48 2B E0 48 8B F1 49 8B E8")) return false;
    addScreenshotNotification = reinterpret_cast<AddScreenshotNotification>(target);
    Patch patches[] = {CheckedCallPatch(reinterpret_cast<void*>(site.address), reinterpret_cast<const void*>(target),
                                        reinterpret_cast<const void*>(ShowScreenshotNotification))};
    return InstallCheckedCalls(patches);
}

using RequestGameScreenshot = void (*)(const GameArray<wchar_t>*, bool, bool);
using GetHighResScreenshotConfig = void* (*)();
RequestGameScreenshot requestGameScreenshot;
GetHighResScreenshotConfig getHighResScreenshotConfig;

void RequestPortraitScreenshot(const GameArray<wchar_t>* name, bool showUi, bool addSuffix) {
    const auto* path = native_portrait::TakePrivateScreenshotPath();
    if (!path) {
        requestGameScreenshot(name, showUi, addSuffix);
        return;
    }

    // RequestScreenshot copies the override into the filename for this capture.
    // Restore the config immediately so future HighResShot calls use the player's settings.
    auto* config = static_cast<std::byte*>(getHighResScreenshotConfig());
    auto& filename = *reinterpret_cast<GameArray<wchar_t>*>(config + 0x48);
    const struct RestoreFilename {
        GameArray<wchar_t>& filename;
        GameArray<wchar_t> previous;
        ~RestoreFilename() { filename = previous; }
    } restore{filename, filename};
    const auto length = lstrlenW(path) + 1;
    filename = {path, length, length};
    requestGameScreenshot(name, showUi, false);
}

bool InstallPortraitScreenshotPathHook(const rebirth_addr::Result& site) {
    // FViewport::Draw reads the high-res filename length before this RequestScreenshot call.
    if (!site) return false;
    const auto config = DirectCallTarget(site.address);
    const auto request = site.address + 0x14;
    const auto target = DirectCallTarget(request);
    constexpr auto requestArguments = "40 8A FA 41 8A D8 48 8B D1 48 8D 4D F0 E8";
    if (!rebirth_addr::pattern_at(config, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 65 48 8B 04 25 58 00 00 00") ||
        (!rebirth_addr::pattern_at(target + 0x24, requestArguments) &&
         !rebirth_addr::pattern_at(target + 0x20, requestArguments))) return false;
    getHighResScreenshotConfig = reinterpret_cast<GetHighResScreenshotConfig>(config);
    requestGameScreenshot = reinterpret_cast<RequestGameScreenshot>(target);
    Patch patches[] = {CheckedCallPatch(reinterpret_cast<void*>(request), reinterpret_cast<const void*>(target),
                                        reinterpret_cast<const void*>(RequestPortraitScreenshot))};
    if (!InstallCheckedCalls(patches)) return false;
    native_portrait::EnablePrivateScreenshotPaths();
    return true;
}

enum class SlateInput : std::size_t { Window, ControllerAnalog, ControllerPressed, ControllerReleased, Count };
std::array<const void*, static_cast<std::size_t>(SlateInput::Count)> originalSlateInput{};

template<SlateInput input, class... Args>
bool FilterPortraitInput(void* handler, Args... args) {
    // Windows asks permission to dispatch; the controller callbacks return whether input was handled.
    if (native_portrait::BlocksGameInput()) return input != SlateInput::Window;
    using Callback = bool (*)(void*, Args...);
    return reinterpret_cast<Callback>(originalSlateInput[static_cast<std::size_t>(input)])(handler, args...);
}

bool InstallPortraitInputHooks(const rebirth_addr::Result& table) {
    // The FSlateApplication constructor stores this FGenericApplicationMessageHandler vtable.
    // The Windows input gate handles keyboard and mouse. Controller events bypass that gate.
    if (!table) return false;
    const struct {
        std::size_t offset;
        const char* prefix;
        const void* replacement;
    } callbacks[] = {
        {0x08, "48 89 5C 24 10 48 89 6C 24 18 56 57 41 56 B8 50 00 00 00",
         reinterpret_cast<const void*>(FilterPortraitInput<SlateInput::Window, const void*>)},
        {0x88, "48 89 5C 24 10 55 56 57 48 8D 6C 24 B9 B8 B0 00 00 00",
         reinterpret_cast<const void*>(FilterPortraitInput<SlateInput::ControllerAnalog, std::uint64_t, int, float>)},
        {0x90, "48 89 5C 24 10 48 89 74 24 20 55 57 41 56 48 8D 6C 24 B9 B8 90 00 00 00",
         reinterpret_cast<const void*>(FilterPortraitInput<SlateInput::ControllerPressed, std::uint64_t, int, bool>)},
        {0x98, "48 89 5C 24 10 55 56 57 41 56 41 57 48 8D 6C 24 C9 B8 B0 00 00 00",
         reinterpret_cast<const void*>(FilterPortraitInput<SlateInput::ControllerReleased, std::uint64_t, int, bool>)},
    };
    static_assert(std::size(callbacks) == originalSlateInput.size());
    for (std::size_t i = 0; i < std::size(callbacks); ++i) {
        const auto& callback = callbacks[i];
        const auto original = *reinterpret_cast<const void* const*>(table.address + callback.offset);
        if (!rebirth_addr::pattern_at(reinterpret_cast<std::uintptr_t>(original), callback.prefix)) return false;
        originalSlateInput[i] = original;
    }
    std::size_t installed = 0;
    for (; installed < std::size(callbacks); ++installed) {
        const auto& callback = callbacks[installed];
        if (!WriteBytes(reinterpret_cast<void*>(table.address + callback.offset),
                        &callback.replacement, sizeof(callback.replacement))) break;
    }
    if (installed == std::size(callbacks)) return true;
    while (installed) {
        --installed;
        WriteBytes(reinterpret_cast<void*>(table.address + callbacks[installed].offset),
                   &originalSlateInput[installed], sizeof(originalSlateInput[installed]));
    }
    return false;
}

enum class RebirthBuild { Unsupported, Steam104, Steam105, Epic105 };

RebirthBuild DetectRebirthBuild() {
    switch (rebirth_addr::current_build()) {
    case rebirth_addr::Build::Steam_1_005: return RebirthBuild::Steam105;
    case rebirth_addr::Build::Epic_1_005: return RebirthBuild::Epic105;
    default: break;
    }
    const auto* dos = ImageAt<const IMAGE_DOS_HEADER*>(0);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        return RebirthBuild::Unsupported;
    }
    const auto* pe = ImageAt<const IMAGE_NT_HEADERS64*>(dos->e_lfanew);
    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return RebirthBuild::Unsupported;
    }
    const auto timestamp = pe->FileHeader.TimeDateStamp;
    const auto imageSize = pe->OptionalHeader.SizeOfImage;
    if (timestamp == 0x68FD6FDE && imageSize == 0x09BAD000) return RebirthBuild::Steam104;
    return RebirthBuild::Unsupported;
}

bool InstallRebirth104();
bool InstallRebirth105();

bool Install(const RF_DualHost* host = nullptr) {
    wchar_t executable[MAX_PATH]{};
    if (!GetModuleFileNameW(nullptr, executable, MAX_PATH)) {
        return false;
    }
    const wchar_t* name = executable;
    for (const wchar_t* p = executable; *p; ++p) {
        if (*p == L'\\') {
            name = p + 1;
        }
    }
    if (lstrcmpiW(name, L"ff7rebirth_.exe") != 0) {
        return false;
    }

    startup::Begin();
    Log("\r\nretroFITS " RETROFITS_VERSION " starting\r\n");
    game = reinterpret_cast<std::byte*>(GetModuleHandleW(nullptr));
    const auto build = DetectRebirthBuild();
    if (build == RebirthBuild::Unsupported) {
        Log("Unsupported Rebirth executable. retroFITS is inactive.\r\n");
        return false;
    }
    if (build == RebirthBuild::Epic105) {
        Log("Rebirth Epic Games Store 1.005 detected.\r\n");
    } else {
        Log(build == RebirthBuild::Steam104 ? "Rebirth Steam 1.004 detected.\r\n" :
                                              "Rebirth Steam 1.005 detected.\r\n");
    }

    const bool legacy = build == RebirthBuild::Steam104;
    const auto layout = legacy ? RuntimeLayout::Rebirth104 : RuntimeLayout::Rebirth105;
    try {
        if (BindAddressMap(layout, Log, hosted)) {
            if (host && (!fitPages::Register(host) || !ConnectFramework(host->archives)))
                return false;
            native_registration::LookupPass registrations(NativeImage());
            modular_outfit::Available();
            if (!(legacy ? InstallRebirth104() : InstallRebirth105())) return false;
            const bool equipment = !legacy || fitsEquip104Installed;
            const bool guest = equipment && InstallGuestEquipmentAccess();
            const auto optional = optional_bindings::Resolve(legacy, guest);
            if (equipment) {
                if (guest) {
                    Log("Zack and Sephiroth Weapon and FITS access enabled\r\n");
                    const bool locked = InstallZackGearLocks(optional.quickRemove);
                    Log(locked ? "Zack materia and gear removal locked\r\n" : "Zack gear lock checks failed\r\n");
                    Log(locked && zack_menu::Install(optional.fieldMenu) ? "Zack field menu enabled\r\n"
                                             : "Zack field menu checks did not match, retaining native routing\r\n");
                    Log(InstallGuestCategoryHover(optional.hover) ? "Guest Weapon and FITS hover animations enabled\r\n"
                                                    : "Guest hover checks did not match. Keeping native animations.\r\n");
                } else {
                    Log("Guest equipment checks did not match. Keeping native restrictions.\r\n");
                }
            }
            Log(InstallPortraitScreenshotPathHook(optional.path) ? "Portrait screenshot path hook installed\r\n"
                                                     : "Portrait screenshot path hook unavailable on this build\r\n");
            Log(InstallScreenshotNotificationHook(optional.notification) ? "Portrait screenshot popup hook installed\r\n"
                                                     : "Portrait screenshot popup hook unavailable on this build\r\n");
            Log(InstallPortraitInputHooks(optional.input) ? "Portrait input guard installed\r\n"
                                             : "Portrait input guard unavailable on this build\r\n");
            return true;
        }
    } catch (const MissingBinding&) {
        // The resolver logged the missing binding.
    }
    Log("Address map check failed. retroFITS is inactive.\r\n");
    return false;
}

bool InstallWeaponRegistration() {
    // These two adjacent calls initialize the parallel data tasks, then the
    // item index. Match each caller independently and require common callees.
    constexpr const char* first =
        "44 8A 4D ?? B2 01 41 8A C9 E8 ?? ?? ?? ?? 45 84 C9 0F 85 ?? ?? ?? ?? "
        "E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 8B 89 90 01 00 00";
    constexpr const char* second =
        "44 8A 8D ?? ?? 00 00 B2 01 41 8A C9 E8 ?? ?? ?? ?? 45 84 C9 0F 85 ?? ?? ?? ?? "
        "E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 8B 89 90 01 00 00";
    constexpr const char* lookup =
        "48 89 7C 24 08 8B 05 ?? ?? ?? ?? 4C 8B C9 3B 05 ?? ?? ?? ?? 4C 63 D2 0F 84 "
        "?? ?? ?? ?? 48 63 0D ?? ?? ?? ?? 48 8D 3D ?? ?? ?? ?? 48 8B 15";
    constexpr const char* inventory =
        "48 8D 1D ?? ?? ?? ?? 4C 8D 35 ?? ?? ?? ?? 44 39 7B 08 74 67 48 0F BE 03";
    constexpr const char* upgrades =
        "48 8D 05 ?? ?? ?? ?? 39 50 F8 74 11 FF C1 48 83 C0 60 81 F9 00 02 00 00 7C ED";
    const char* patterns[]{first,second,lookup,inventory,upgrades};
    rebirth_addr::Result match[5];
    rebirth_addr::scan_batch(patterns,match,5);
    if (!match[0] || !match[1] || !match[2]) return false;
    const auto a = match[0].address+23;
    const auto b = match[1].address+26;
    const auto workers = DirectCallTarget(a);
    const auto items = DirectCallTarget(a+5);
    if (a == b || workers == items || workers != DirectCallTarget(b) ||
        items != DirectCallTarget(b+5)) return false;
    using namespace weapon_appearance;
    if (match[3] && match[4]) {
        const auto target = [](std::uintptr_t instruction) {
            return instruction + 7 + weapon_data::Read<std::int32_t>(
                reinterpret_cast<const std::byte*>(instruction + 3));
        };
        // The inventory loop bounds all 12,800 records. The upgrade
        // lookup points eight bytes into the first 96-byte record.
        const auto base = target(match[3].address);
        const auto gear = target(match[4].address) - 8;
        if (base + 12800 * 32 == gear && target(match[3].address+7) == gear) {
            partyItems = reinterpret_cast<std::byte*>(base + 2048*32);
            partyUpgrades = reinterpret_cast<std::byte*>(gear);
        }
    }
    if (!partyItems) Log("Live weapon unlocks unavailable on this build.\r\n");
    startDataWorkers = reinterpret_cast<void(*)()>(workers);
    indexItems = reinterpret_cast<void(*)()>(items);
    lookupItem = reinterpret_cast<LookupItem>(match[2].address);
    auto hook = [](std::uintptr_t site, std::uintptr_t target, void (*handler)()) {
        return CheckedCallPatch(reinterpret_cast<void*>(site), reinterpret_cast<const void*>(target),
                                reinterpret_cast<const void*>(handler));
    };
    Patch calls[]{hook(a, workers, StartWorkersWithWeapons), hook(b, workers, StartWorkersWithWeapons),
                  hook(a+5, items, IndexItemsWithWeapons), hook(b+5, items, IndexItemsWithWeapons)};
    return InstallCheckedCalls(calls);
}

bool InstallRebirth104() {
    if (VerifyEquipmentCalls(kEquipment)) {
        legacyRuntime = true;
        Log("Rebirth 1.004 equipment category and picker calls verified.\r\n");
    } else {
        Log("Rebirth 1.004 equipment call verification failed.\r\n");
    }
    if (*At<const void**>(kEquipment.measureCategorySlot) ==
        At<const void*>(kEquipment.measureCategory)) {
        Log("Rebirth 1.004 category measurement callback verified.\r\n");
    } else {
        Log("Rebirth 1.004 category measurement callback verification failed.\r\n");
    }
    if (legacyRuntime) {
        ResolveEquipmentCallbacksBeforePatching();
        ResolveVerifiedCalls104BeforePatching();
    }
    if (hosted) {
        if (!legacyRuntime) return false;
        Log("Rebirth 1.004 using reFramework archive service.\r\n");
    } else if (!InstallNativeOutfitMount<mesh_compatibility::Target::Rebirth104>()) {
        Log("Rebirth Steam 1.004 detected. End/Mods mount hook unavailable.\r\n");
        return false;
    }
    if (!hosted) Log("Rebirth Steam 1.004 detected. End/Mods outfit mount hook installed.\r\n");
    const bool picker = InstallFitsPreview104();
    if (hosted && !picker) return false;
    fitsEquip104Installed = picker && InstallFitsEquip104();
    if (fitsEquip104Installed) {
        if (!InstallWeaponRegistration()) Log("Native weapon registration unavailable\r\n");
        Log(InstallSharedBattleHooks104() ? "Rebirth 1.004 battle and spell hooks installed.\r\n"
                                          : "Rebirth 1.004 battle and spell hook verification failed.\r\n");
        Log(InstallShopHooks104() ? "Rebirth 1.004 FIT shop hooks installed.\r\n"
                                 : "Rebirth 1.004 FIT shop hook verification failed.\r\n");
        Log(InstallChangingRoomHooks104() ? "Rebirth 1.004 changing-room hooks installed.\r\n"
                                         : "Rebirth 1.004 changing-room hook verification failed.\r\n");
    }
    Log(fitsEquip104Installed ? "Rebirth 1.004 FITS equip and save hooks enabled.\r\n" :
        picker ? "Rebirth 1.004 FITS preview enabled.\r\n" : "Rebirth 1.004 FITS picker unavailable.\r\n");
    return true;
}


bool InstallRebirth105() {
    // Resolve the original call paths before installing any equipment hooks.
    ResolveNamedCall<void(*)(void*), kNamedPreviewConstruct>();
    ResolveNamedCall<void(*)(void*, std::uint8_t), kNamedPreviewCopy>();
    ResolveNamedCall<void(*)(void*), kNamedPreviewDestroy>();
    ResolveNamedCall<void(*)(void*, void*), kNamedPreviewExportStats>();
    ResolveNamedCall<std::uint8_t(*)(void*), kNamedClassifyFieldOutfitChange>();
    ResolveNamedCall<void*(*)(void*, void*, void*, void*), kNamedEquipmentKeyDown>();
    ResolveNamedCall<void(*)(void*, const GameArray<wchar_t>*), kNamedShowOutfitMessage>();
    ResolveNamedCall<void(*)(void*, int), kNamedSwitchPickerMember>();
    ResolveNamedCall<void(*)(void*, int), kNamedSwitchToNextPickerMember>();
    ResolveNamedCall<void(*)(void*, int), kNamedSwitchToPreviousPickerMember>();
    ResolveNamedCall<void(*)(void*, void*), kNamedTickFieldOutfitJob>();
    ResolveNamedCall<void(*)(int), kNamedAddGil>();
    ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedCommitChest>();
    ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedCommitQuest>();
    ResolveNamedCall<std::uint8_t(*)(void*, std::uint64_t, const ShopProduct*), kNamedGetShopProductIcon>();
    ResolveNamedCall<ShopProduct*(*)(void*, int), kNamedGetShopProduct>();
    ResolveNamedCall<int(*)(void*, int, int, int, bool), kNamedSetShopPurchaseQuantity>();
    ResolveNamedCall<bool(*)(void*, int), kNamedShopCheckAffordability>();
    ResolveNamedCall<void(*)(void*, int, int), kNamedCommitShopPurchase>();
    ResolveNamedCall<void(*)(void*, std::uint64_t*, const void**), kNamedAppendShopProductNames>();
    ResolveNamedCall<void(*)(void*, std::uint64_t, std::uint8_t, std::uint64_t, bool), kNamedBuildShopProducts>();
    ResolveNamedCall<bool(*)(void*, int), kNamedCheckShopProductStock>();
    ResolveNamedCall<GameArray<wchar_t>*(*)(void*, GameArray<wchar_t>*, const std::uint64_t*,
        const std::uint64_t*, int, int), kNamedFormatShopBuyConfirmation>();
    ResolveNamedCall<void(*)(std::uint64_t*), kNamedGetCurrentShop>();
    ResolveNamedCall<void(*)(void*, std::uint8_t, const ShopProduct*, bool), kNamedShowShopProductDetails>();
    ResolveNamedCall<void(*)(void*), kNamedRefreshSlateBillboard>();
    ResolveNamedCall<void(*)(void*, void*, void**), kNamedAddCanvasChild>();
    ResolveNamedCall<void(*)(void*, void*, Size*), kNamedEquipmentMeasureCategory>();
    ResolveNamedCall<void(*)(void*, void*), kNamedAccumulateMateriaEffects>();
    ResolveNamedCall<void(*)(void*, void*), kNamedAccumulateMateriaSecondaryStats>();
    ResolveNamedCall<void(*)(void*, void*), kNamedAccumulateMateriaStats>();
    ResolveNamedCall<void(*)(void*, std::uint64_t, int, std::uint64_t, void*), kNamedAppendMateriaAbility>();
    ResolveNamedCall<void*(*)(void*, void*), kNamedCollectNativeAbilities>();
    ResolveNamedCall<void(*)(void*, void*, void*), kNamedDispatchLinkedMateria>();
    ResolveNamedCall<void*(*)(void*, int*, std::uint8_t), kNamedFindArmorStat>();
    ResolveNamedCall<void*(*)(void*, int*, int, std::byte*, int, void*), kNamedInsertArmorStat>();
    ResolveNamedCall<void(*)(void*, void*), kNamedMergeArmorStats>();
    ResolveNamedCall<void*(*)(void*, void*, const void*), kNamedMergeDerivedStats>();
    ResolveNamedCall<bool(*)(void*, std::uint64_t, std::uint64_t, bool), kNamedTestAcquisitionFlag>();
    ResolveNamedCall<void*(*)(void*, StatEntrySlot*), kNamedAllocateArmorStat>();
    ResolveNamedCall<void(*)(void*, GameArray<std::uint64_t>*, std::uint8_t, std::uint64_t, bool), kNamedBuildMainMenuSpells>();
    ResolveNamedCall<void(*)(void*, std::uint8_t), kNamedCalculateCharacterStats>();
    ResolveNamedCall<void(*)(void*), kNamedCloseEquipmentPicker>();
    ResolveNamedCall<void*(*)(void*, std::uint64_t), kNamedFindAccessorySource>();
    ResolveNamedCall<void(*)(), kNamedFlushOutfitPackageLoads>();
    ResolveNamedCall<void*(*)(std::uint8_t), kNamedGetMenuWorld>();
    ResolveNamedCall<void(*)(void*, std::uint64_t, void*, bool), kNamedMergeAccessoryEffects>();
    ResolveNamedCall<void(*)(void*), kNamedReadSave>();
    ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedRemoveAccessoryEffects>();
    ResolveNamedCall<void(*)(void*), kNamedWriteSave>();
    ResolveNamedCall<void(*)(const std::uint64_t*, int), kNamedAddInventoryCurrency>();
    ResolveNamedCall<int(*)(std::uint8_t), kNamedGetCostumeVariant>();
    ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedLoadMateriaRecord>();
    ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedLookupShopCurrency>();
    ResolveNamedCall<void(*)(void*), kNamedPreviewDestroyRequest>();
    ResolveNamedCall<void(*)(void*), kNamedPreviewRecalculate>();
    ResolveNamedCall<void(*)(void*, std::uint64_t), kNamedRegisterAccessorySource>();
    ResolveNamedCall<void(*)(const GameArray<wchar_t>*, std::uint8_t, const GameArray<wchar_t>*,
               std::uint64_t, bool), kNamedShowPickupNotice>();
    ResolveNamedCall<void(*)(void*), kNamedTickMenuPreview>();
    // Resolve the original call paths before installing any equipment hooks.
    ResolveNamedCall<BattleStartEffects*(*)(BattleStartEffects*, std::uint8_t), kNamedCollectBattleStartEffects>();
    ResolveNamedCall<void*(*)(void*), kNamedConstructMateriaRecord>();
    ResolveNamedCall<int(*)(std::uint64_t, std::uint8_t), kNamedCountInventoryItem>();
    ResolveNamedCall<int(*)(std::uint8_t, std::uint64_t), kNamedFindCostumeVariant>();
    ResolveNamedCall<void*(*)(std::uint64_t, std::uint64_t, std::uint8_t), kNamedFindPreviewActor>();
    ResolveNamedCall<void*(*)(std::uint64_t, std::uint64_t, std::uint8_t), kNamedFindPreviewClass>();
    ResolveNamedCall<void*(*)(), kNamedGetCanvasSlotClass>();
    ResolveNamedCall<void(*)(std::uint64_t*, void*, std::uint8_t), kNamedGetEquippedCostumeSpec>();
    ResolveNamedCall<void*(*)(), kNamedGetFieldWorld>();
    ResolveNamedCall<int(*)(), kNamedGetGil>();
    ResolveNamedCall<void(*)(GameArray<std::uint64_t>*, int), kNamedGrowSpellList>();
    ResolveNamedCall<void(*)(void*, std::uint8_t), kNamedPreviewBaseline>();
    ResolveNamedCall<void(*)(void*, std::uint8_t), kNamedQueueChangingRoomRefresh>();
    ResolveNamedCall<void(*)(void*), kNamedRefreshCostumeIcon>();
    ResolveNamedCall<void(*)(void*), kNamedRefreshWidgetBillboard>();
    ResolveNamedCall<void(*)(void*, int, int, std::uint8_t, bool, bool, void*), kNamedSelectListItem>();
    ResolveNamedCall<void(*)(std::uint8_t, int), kNamedSetCostumeVariant>();
    ResolveNamedCall<void(*)(void*), kNamedSetInputHandled>();
    ResolveNamedCall<bool(*)(std::uint64_t), kNamedTestChangingRoomOutfit>();
    ResolveEquipmentCallbacksBeforePatching();
    ResolveChangingRoomCallbacksBeforePatching();
    std::vector<Patch> patches = {
        EquipmentPatch({Binding::setEquipmentManualTextSite, Binding::setEquipmentManualLabel}, reinterpret_cast<const void*>(SetEquipmentManualText)),
        EquipmentPatch({Binding::identifyPickupArtworkSite, Binding::makeSoftObjectPath}, reinterpret_cast<const void*>(IdentifyPickupArtwork)),
        EquipmentPatch({Binding::setPickupArtworkSite, Binding::setBillboardSoftImage}, reinterpret_cast<const void*>(SetPickupArtwork)),
        EquipmentPatch({Binding::commitChestWithOutfitNotificationSite, Binding::commitChest}, reinterpret_cast<const void*>(CommitChestWithOutfitNotification)),
        EquipmentPatch({Binding::commitQuestWithOutfitNotificationSite, Binding::commitQuest}, reinterpret_cast<const void*>(CommitQuestWithOutfitNotification)),
        EquipmentPatch({Binding::buildShopProductsSite, Binding::buildShopProducts}, reinterpret_cast<const void*>(BuildShopProducts)),
        EquipmentPatch({Binding::appendFitsToShopProductsSite, Binding::reserveShopProductNames}, reinterpret_cast<const void*>(AppendFitsToShopProducts)),
        EquipmentPatch({Binding::sortShopProductsForDisplaySite, Binding::equipmentSetItemCount}, reinterpret_cast<const void*>(SortShopProductsForDisplay)),
        EquipmentPatch({Binding::shopProductIconSite, Binding::getShopProductIcon}, reinterpret_cast<const void*>(ShopProductIcon)),
        EquipmentPatch({Binding::shopProductIconSite2, Binding::getShopProductIcon}, reinterpret_cast<const void*>(ShopProductIcon)),
        EquipmentPatch({Binding::renderShopProductDetailsSite, Binding::showShopProductDetails}, reinterpret_cast<const void*>(RenderShopProductDetails)),
        EquipmentPatch({Binding::formatShopBuyConfirmationSite, Binding::formatShopBuyConfirmation}, reinterpret_cast<const void*>(FormatShopBuyConfirmation)),
        EquipmentPatch({Binding::shopCanAffordProductSite, Binding::checkShopProductStock}, reinterpret_cast<const void*>(ShopCanAffordProduct)),
        EquipmentPatch({Binding::shopCanAffordProductSite2, Binding::checkShopProductStock}, reinterpret_cast<const void*>(ShopCanAffordProduct)),
        EquipmentPatch({Binding::shopCanAffordProductSite3, Binding::checkShopProductStock}, reinterpret_cast<const void*>(ShopCanAffordProduct)),
        EquipmentPatch({Binding::saveWithShopOwnershipSite, Binding::writeSave}, reinterpret_cast<const void*>(SaveWithShopOwnership)),
        EquipmentPatch({Binding::loadWithShopOwnershipSite, Binding::readSave}, reinterpret_cast<const void*>(LoadWithShopOwnership)),
        EquipmentPatch({Binding::applyBattleApWithFitsSite, Binding::applyBattleAp}, reinterpret_cast<const void*>(ApplyBattleApWithFits)),
        EquipmentPatch({Binding::collectBattleStartEffectsWithFitsSite, Binding::collectBattleStartEffects}, reinterpret_cast<const void*>(CollectBattleStartEffectsWithFits)),
        EquipmentPatch({Binding::buildMainMenuSpellsWithFitsSite, Binding::buildMainMenuSpells}, reinterpret_cast<const void*>(BuildMainMenuSpellsWithFits)),
        EquipmentPatch({Binding::collectAbilitiesWithFitMateriaSite, Binding::collectNativeAbilities}, reinterpret_cast<const void*>(CollectAbilitiesWithFitMateria)),
        EquipmentPatch({Binding::collectStatsWithFitMateriaSite, Binding::mergeArmorStats}, reinterpret_cast<const void*>(CollectStatsWithFitMateria)),
        EquipmentPatch({Binding::calculateAffinitiesSite, Binding::calculateAffinities}, reinterpret_cast<const void*>(CollectFitAffinities)),
        EquipmentPatch({Binding::calculateCharacterStatsWithFitsSite, Binding::calculateCharacterStats}, reinterpret_cast<const void*>(CalculateCharacterStatsWithFits)),
        EquipmentPatch({Binding::mergeFitDerivedStatsSite, Binding::mergeDerivedStats}, reinterpret_cast<const void*>(MergeFitDerivedStats)),
        EquipmentPatch({Binding::openNewGameOptionsSite, Binding::openNewGameOptions}, reinterpret_cast<const void*>(OpenNewGameOptions)),
        EquipmentPatch(kEquipment.setupCategory, reinterpret_cast<const void*>(SetupCategory)),
        EquipmentPatch(kEquipment.selectCategory, reinterpret_cast<const void*>(SelectCategory)),
        EquipmentPatch(kEquipment.pressCategory, reinterpret_cast<const void*>(PressCategory)),
        EquipmentPatch({Binding::closeConfirmedMessageSite, Binding::closeMessagePanel}, reinterpret_cast<const void*>(CloseConfirmedMessage)),
        EquipmentPatch({Binding::setupStatusRowSite, Binding::setupStatusRow}, reinterpret_cast<const void*>(SetupStatusRow)),
        EquipmentPatch(kEquipment.setupPicker, reinterpret_cast<const void*>(SetupEquipmentPickerRow)),
        EquipmentPatch(kEquipment.selectPicker, reinterpret_cast<const void*>(SelectEquipmentPickerRow)),
        EquipmentPatch(kEquipment.pressPicker, reinterpret_cast<const void*>(PressEquipmentPickerRow)),
        EquipmentPatch({Binding::backOutfitListSite, Binding::closeEquipmentPicker}, reinterpret_cast<const void*>(BackOutfitList)),
        EquipmentPatch({Binding::switchOutfitMemberSite, Binding::switchToPreviousPickerMember}, reinterpret_cast<const void*>(SwitchOutfitMember<kNamedSwitchToPreviousPickerMember>)),
        EquipmentPatch({Binding::switchOutfitMemberSite2, Binding::switchToNextPickerMember}, reinterpret_cast<const void*>(SwitchOutfitMember<kNamedSwitchToNextPickerMember>)),
        EquipmentPatch({Binding::tickMenuPreviewSite, Binding::tickMenuPreview}, reinterpret_cast<const void*>(TickMenuPreview)),
        EquipmentPatch({Binding::spawnPartyActorSite, Binding::spawnPartyActor}, reinterpret_cast<const void*>(SpawnPartyActor)),
        EquipmentPatch({Binding::spawnCompanionActorSite, Binding::spawnPartyActor}, reinterpret_cast<const void*>(SpawnPartyActor)),
        EquipmentPatch({Binding::tickFieldOutfitJobSite, Binding::tickFieldOutfitJob}, reinterpret_cast<const void*>(TickFieldOutfitJob)),
        EquipmentPatch({Binding::tickFieldOutfitJobSite2, Binding::tickFieldOutfitJob}, reinterpret_cast<const void*>(TickFieldOutfitJob)),
        EquipmentPatch({Binding::classifyFieldOutfitChangeSite, Binding::classifyFieldOutfitChange}, reinterpret_cast<const void*>(ClassifyFieldOutfitChange)),
        EquipmentPatch({Binding::fieldOutfitRebuildComparisonSite, Binding::getFieldPlayer}, reinterpret_cast<const void*>(FieldOutfitRebuildComparison)),
        EquipmentPatch({Binding::buildChangingRoomSite, Binding::buildChangingRoom}, reinterpret_cast<const void*>(BuildChangingRoom)),
        EquipmentPatch({Binding::appendChangingRoomOutfitsSite, Binding::findNamedPanel}, reinterpret_cast<const void*>(AppendChangingRoomOutfits)),
        EquipmentPatch({Binding::focusChangingRoomOutfitSite, Binding::selectListItem}, reinterpret_cast<const void*>(FocusChangingRoomOutfit)),
        EquipmentPatch({Binding::setupChangingRoomOutfitSite, Binding::setupChangingRoomRow}, reinterpret_cast<const void*>(SetupChangingRoomOutfit)),
        EquipmentPatch({Binding::highlightChangingRoomOutfitSite, Binding::highlightChangingRoomRow}, reinterpret_cast<const void*>(HighlightChangingRoomOutfit)),
        EquipmentPatch({Binding::pressChangingRoomOutfitSite, Binding::pressChangingRoomOutfit}, reinterpret_cast<const void*>(PressChangingRoomOutfit)),
        EquipmentPatch({Binding::commitChangingRoomVariantSite, Binding::setCostumeVariant}, reinterpret_cast<const void*>(CommitChangingRoomVariant)),
        EquipmentPatch({Binding::canPressChangingRoomOutfitSite, Binding::testChangingRoomOutfit}, reinterpret_cast<const void*>(CanPressChangingRoomOutfit)),
        EquipmentPatch({Binding::updateFieldAfterChangingRoomSite, Binding::requestFieldUpdate}, reinterpret_cast<const void*>(UpdateFieldAfterChangingRoom)),
        EquipmentPatch({Binding::pumpGameMessagesSite, Binding::flushOutfitPackageLoads}, reinterpret_cast<const void*>(PumpGameMessages)),
    };
    std::vector<CallbackPatch> callbacks = {
        {Binding::changingRoomKeyDownSlot, At<void*>(Binding::changingRoomKeyDown),
         reinterpret_cast<const void*>(ChangingRoomKeyDown)},
        {Binding::shopSetQuantitySlot, reinterpret_cast<void*>(ResolveNamedCall<int(*)(void*, int, int, int, bool), kNamedSetShopPurchaseQuantity>()), reinterpret_cast<const void*>(SetShopPurchaseQuantity)},
        {Binding::shopCheckAffordabilitySlot, reinterpret_cast<void*>(ResolveNamedCall<bool(*)(void*, int), kNamedShopCheckAffordability>()), reinterpret_cast<const void*>(ShopCanAffordProduct)},
        {Binding::shopCommitPurchaseSlot, reinterpret_cast<void*>(ResolveNamedCall<void(*)(void*, int, int), kNamedCommitShopPurchase>()), reinterpret_cast<const void*>(CommitShopPurchase)},
    };
    if (!hosted) {
        patches.insert(patches.end(), {
            EquipmentPatch({Binding::mountLooseStockOutfitSite, Binding::mountLooseStockOutfit}, reinterpret_cast<const void*>(MountLooseStockOutfit)),
            EquipmentPatch({Binding::refreshCharacterSelectorSite, Binding::refreshCharacterSelector},
                            reinterpret_cast<const void*>(RefreshCharacterSelectorAttributes)),
            EquipmentPatch(kEquipment.refreshCategories, reinterpret_cast<const void*>(RefreshCategories)),
            EquipmentPatch({Binding::setupExpandedStatusRowSite, Binding::setupExpandedStatusRow}, reinterpret_cast<const void*>(SetupExpandedStatusRow)),
        });
        callbacks.insert(callbacks.end(), {
            {Binding::equipmentKeyDownSlot, reinterpret_cast<void*>(ResolveNamedCall<void*(*)(void*, void*, void*, void*), kNamedEquipmentKeyDown>()), reinterpret_cast<const void*>(EquipmentKeyDown)},
            {kEquipment.measureCategorySlot, At<void*>(kEquipment.measureCategory),
             reinterpret_cast<const void*>(MeasureCategory)},
        });
    }
    custom_model_import::BindNativePackageFunctionsRebirth105(
        At<custom_model_import::MountPakFunction>(Binding::mountLooseStockOutfit),
        ResolveNamedCall<custom_model_import::LoadObjectFunction, kNamedLoadGameObject>());
    originalBattleAp = At<BattleApFunction>(Binding::applyBattleAp);
    if (hosted && !ConnectEquipmentLayout()) return false;
    if (!InstallCheckedCalls(patches, callbacks)) {
        Log("Could not install verified game hooks. retroFITS is inactive.\r\n");
        return false;
    }
    if (!hosted && !InstallNativeOutfitMount<mesh_compatibility::Target::Rebirth105>()) {
        Log("Native End/Mods mount hook unavailable; legacy outfits there will be skipped\r\n");
    }
    if (!InstallWeaponRegistration()) Log("Native weapon registration unavailable\r\n");
    Log("retroFITS loaded for Rebirth 1.005\r\n");
    return true;
}

} // namespace

extern "C" __declspec(dllexport) int RF_StartDual(const RF_DualHost* host) {
    if (hosted || RF_IsStandalone(retrofitsModule) || !host || host->size < sizeof(*host) ||
        host->version != RF_DUAL_V1 || !host->module || !host->registerPage || !host->archives) return 0;
    const auto module = static_cast<HMODULE>(host->module);
    // The host chooses whether to request parallel preparation and approves
    // each candidate separately. Older hosts use the ordinary mount path.
    const auto warm = reinterpret_cast<int(*)()>(GetProcAddress(module, "RF_UseParallelOutfitCache"));
    if (warm && warm())
        canPrepareArchive = reinterpret_cast<decltype(canPrepareArchive)>(GetProcAddress(module, "RF_CanPrepareRetroFITS"));
    connectEquipment = reinterpret_cast<decltype(connectEquipment)>(GetProcAddress(module,"RF_ConnectRetroFITS"));
    layoutRoom = reinterpret_cast<decltype(layoutRoom)>(GetProcAddress(module,"RF_LayoutRetroFITSRoom"));
    if (!connectEquipment || !layoutRoom) return 0;
    hosted = true;
    try {
        if (Install(host)) return 1;
    } catch (...) { Log("Managed initialization failed.\r\n"); }
    if (equipmentConnected) connectEquipment(nullptr);
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        retrofitsModule = module;
        if (RF_IsStandalone(module)) Install();
    }
    return TRUE;
}
