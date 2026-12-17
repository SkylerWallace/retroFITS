#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>

#include "ShopOwnership.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>

namespace fits_shop {
namespace {

namespace fs = std::filesystem;
std::mutex ownershipMutex;
std::set<std::string> owned;
std::map<std::string, std::uint64_t> outfitAp;
bool readable = true;
unsigned disabledModifiers = 0;
std::uint64_t effectRevision{};
constexpr unsigned modifierCharacterCount = player_roster::outfitCount;
constexpr char modifierPrefix[] = "modifiers=";
constexpr char apPrefix[] = "ap=";
constexpr char equippedPrefix[] = "equipped=";
constexpr char weaponPrefix[] = "weapon=";
constexpr char appearancePrefix[] = "outfitAppearance=";
constexpr char gearPrefix[] = "weaponItem=";
constexpr char skillPrefix[] = "weaponSkills=";

bool ValidLoadout(const std::string& value) {
    unsigned seen{};
    if (value.size() != 4) return false;
    for (char ch : value) {
        if (ch == '-') continue;
        if (ch < '0' || ch > '9' || (seen & (1u << (ch - '0')))) return false;
        seen |= 1u << (ch - '0');
    }
    return true;
}

std::string Digest(const void* data, ULONG size) {
    std::array<unsigned char, 32> digest{};
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
                   const_cast<PUCHAR>(static_cast<const unsigned char*>(data)), size,
                   digest.data(), static_cast<ULONG>(digest.size())) < 0) {
        throw std::runtime_error("Could not hash FITS ownership data");
    }
    constexpr char hex[] = "0123456789abcdef";
    std::string result;
    result.reserve(digest.size() * 2);
    for (const auto byte : digest) {
        result.push_back(hex[byte >> 4]);
        result.push_back(hex[byte & 15]);
    }
    return result;
}

fs::path Storage() {
    const auto capacity = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    std::wstring root(capacity, L'\0');
    const auto length = GetEnvironmentVariableW(L"LOCALAPPDATA", root.data(), capacity);
    if (!length || length >= capacity) {
        throw std::runtime_error("Could not locate FITS ownership directory");
    }
    root.resize(length);
    return fs::path(root) / L"retroFITS" / L"ShopOwnership";
}

fs::path Snapshot(const std::byte* data, int size) {
    // REBIRTH stores the current playthrough in the first RESD record.
    // Later records and trailing padding can differ between save paths.
    constexpr ULONG recordSize = 0xE4320;
    constexpr ULONG headerSize = 0x10;
    ULONG length = 0;
    if (data && size >= static_cast<int>(recordSize + headerSize)) {
        std::memcpy(&length, data + 8, sizeof(length));
        if (length == recordSize && data[0] == std::byte{} &&
            std::memcmp(data + headerSize, "RESDRESDRESDRESD", 16) == 0) {
            return Storage() / (Digest(data + headerSize, recordSize) + ".fits");
        }
    }
    return {};
}

fs::path SlotSnapshot(const fs::path& snapshot, std::wstring_view slot) {
    if (slot.empty()) {
        return snapshot;
    }
    std::wstring normalized(slot);
    for (auto& ch : normalized) {
        if (ch >= L'A' && ch <= L'Z') {
            ch += L'a' - L'A';
        }
    }
    const auto slotKey = Digest(normalized.data(), static_cast<ULONG>(normalized.size() * sizeof(wchar_t)));
    return snapshot.parent_path() / slotKey / snapshot.filename();
}

bool IsKey(const std::string& key) {
    return key.size() == 64 && std::all_of(key.begin(), key.end(), [](char ch) {
        return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
    });
}

}

std::string OutfitKey(const std::string& identity) {
    return Digest(identity.data(), static_cast<ULONG>(identity.size()));
}

bool IsOwned(const std::string& key) {
    const std::lock_guard lock(ownershipMutex);
    return owned.find(key) != owned.end();
}

void RememberUnlock(const std::string& key) {
    const std::lock_guard lock(ownershipMutex);
    if (readable && IsKey(key)) owned.insert(key);
}

bool CanPurchase() {
    const std::lock_guard lock(ownershipMutex);
    return readable;
}

std::uint64_t EffectRevision() {
    const std::lock_guard lock(ownershipMutex);
    return effectRevision;
}

bool ModifiersDisabled(std::uint8_t player) {
    const std::lock_guard lock(ownershipMutex);
    return player < modifierCharacterCount && (disabledModifiers & (1u << player)) != 0;
}

void ToggleModifiers(std::uint8_t player) {
    const std::lock_guard lock(ownershipMutex);
    if (player < modifierCharacterCount) {
        disabledModifiers ^= 1u << player;
        ++effectRevision;
    }
}

std::uint64_t OutfitAp(const std::string& key) {
    const std::lock_guard lock(ownershipMutex);
    const auto found = outfitAp.find(key);
    return found == outfitAp.end() ? 0 : found->second;
}

void AwardOutfitAp(const std::string& key, std::uint64_t amount) {
    const std::lock_guard lock(ownershipMutex);
    if (readable && amount && IsKey(key)) {
        auto& total = outfitAp[key];
        const auto gain = std::min(amount, std::numeric_limits<std::uint64_t>::max() - total);
        if (gain) {
            total += gain;
            ++effectRevision;
        }
    }
}

bool Purchase(const std::string& key, const std::function<bool(int)>& pay, int price) {
    const std::lock_guard lock(ownershipMutex);
    if (!readable) {
        return false;
    }
    fs::create_directories(Storage());
    const auto [purchase, added] = owned.insert(key);
    if (!added) {
        return false;
    }
    if (!pay(price)) {
        owned.erase(purchase);
        return false;
    }
    return true;
}

void Reset() {
    const std::lock_guard lock(ownershipMutex);
    ++effectRevision;
    owned.clear();
    outfitAp.clear();
    disabledModifiers = 0;
    readable = true;
}

std::set<std::string> Load(const std::byte* data, int size, std::wstring_view slot,
                           WeaponSkins& weaponSkins, WeaponEquipment& weaponItems, WeaponLoadouts* loadouts,
                           OutfitSkins* looks) {
    const std::lock_guard lock(ownershipMutex);
    // Even a missing or unreadable sidecar clears the previous save's effects.
    ++effectRevision;
    owned.clear();
    outfitAp.clear();
    disabledModifiers = 0;
    readable = false;
    const auto legacy = Snapshot(data, size);
    if (legacy.empty()) {
        throw std::runtime_error("Unrecognized save format for FITS ownership");
    }
    auto path = SlotSnapshot(legacy, slot);
    if (path != legacy && !fs::exists(path)) {
        path = legacy;
    }
    std::set<std::string> equipped;
    WeaponSkins weapons;
    OutfitSkins appearances;
    WeaponEquipment gear;
    WeaponLoadouts skills;
    if (fs::exists(path)) {
        if (fs::file_size(path) > 1024 * 1024) {
            throw std::runtime_error("FITS ownership file exceeds its maximum size");
        }
        std::ifstream input(path, std::ios::binary);
        std::set<std::string> purchases;
        std::map<std::string, std::uint64_t> progress;
        unsigned modifiers = 0;
        bool hasModifiers = false;
        std::string key;
        while (std::getline(input, key)) {
            if (key.compare(0, sizeof(skillPrefix) - 1, skillPrefix) == 0) {
                constexpr auto pos = sizeof(skillPrefix) - 1;
                auto id = key.substr(pos, 64);
                if (!IsKey(id) || key.size() != pos + 69 || key[pos + 64] != '=' ||
                    !ValidLoadout(key.substr(pos+65)) || !skills.emplace(id, key.substr(pos+65)).second)
                    throw std::runtime_error("Invalid weapon skills");
                continue;
            }
            const bool item = key.compare(0, sizeof(gearPrefix) - 1, gearPrefix) == 0;
            const bool appearance = key.compare(0, sizeof(appearancePrefix) - 1, appearancePrefix) == 0;
            if (appearance || item || key.compare(0, sizeof(weaponPrefix) - 1, weaponPrefix) == 0) {
                const auto start = appearance ? sizeof(appearancePrefix) - 1 :
                    item ? sizeof(gearPrefix) - 1 : sizeof(weaponPrefix) - 1;
                const auto count = appearance ? appearances.size() : item ? gear.size() : weapons.size();
                if (key.size() != start + 2 + 64 || key[start] < '0' ||
                    key[start] >= '0' + static_cast<int>(count) || key[start + 1] != '=') {
                    throw std::runtime_error("Invalid equipment character");
                }
                const auto player = key[start] - '0';
                auto& selection = appearance ? appearances[player] : item ? gear[player] : weapons[player];
                if (!selection.empty() || !IsKey(key.substr(start + 2))) {
                    throw std::runtime_error("Invalid equipment selection");
                }
                selection = key.substr(start + 2);
                continue;
            }
            if (key.compare(0, sizeof(equippedPrefix) - 1, equippedPrefix) == 0) {
                auto outfit = key.substr(sizeof(equippedPrefix) - 1);
                if (!IsKey(outfit) || !equipped.insert(std::move(outfit)).second ||
                    equipped.size() > modifierCharacterCount) {
                    throw std::runtime_error("Invalid equipped FIT record");
                }
                continue;
            }
            if (key.compare(0, sizeof(apPrefix) - 1, apPrefix) == 0) {
                constexpr auto start = sizeof(apPrefix) - 1;
                const auto separator = key.find('=', start);
                if (separator == std::string::npos || !IsKey(key.substr(start, separator - start))) {
                    throw std::runtime_error("Invalid FIT AP outfit key");
                }
                std::uint64_t amount = 0;
                const auto end = key.data() + key.size();
                const auto parsed = std::from_chars(key.data() + separator + 1, end, amount);
                if (parsed.ec != std::errc{} || parsed.ptr != end || !amount ||
                    !progress.emplace(key.substr(start, separator - start), amount).second) {
                    throw std::runtime_error("Invalid FIT AP record");
                }
                continue;
            }
            if (key.compare(0, sizeof(modifierPrefix) - 1, modifierPrefix) == 0) {
                const auto end = key.data() + key.size();
                const auto parsed = std::from_chars(key.data() + sizeof(modifierPrefix) - 1, end, modifiers);
                if (hasModifiers || parsed.ec != std::errc{} || parsed.ptr != end ||
                    modifiers >= (1u << modifierCharacterCount)) {
                    throw std::runtime_error("Invalid FITS modifier preferences");
                }
                hasModifiers = true;
                continue;
            }
            if (!IsKey(key)) {
                throw std::runtime_error("Invalid FITS ownership record");
            }
            purchases.insert(std::move(key));
        }
        if (!input.eof()) {
            throw std::runtime_error("Could not read FITS ownership");
        }
        owned.swap(purchases);
        outfitAp.swap(progress);
        disabledModifiers = modifiers;
    }
    readable = true;
    weaponSkins = std::move(weapons);
    weaponItems = std::move(gear);
    if (loadouts) *loadouts = std::move(skills);
    if (looks) *looks = std::move(appearances);
    return equipped;
}

void Save(const std::byte* data, int size, std::wstring_view slot,
          const std::set<std::string>& equipped, const WeaponSkins& weaponSkins,
          const WeaponEquipment& weaponItems, const WeaponLoadouts& loadouts, const OutfitSkins& looks) {
    const std::lock_guard lock(ownershipMutex);
    if (!readable) {
        return;
    }
    const auto legacy = Snapshot(data, size);
    if (legacy.empty()) {
        throw std::runtime_error("Unrecognized save format for FITS ownership");
    }
    const auto path = SlotSnapshot(legacy, slot);
    const bool hasWeaponSkin = std::any_of(weaponSkins.begin(), weaponSkins.end(), IsKey);
    const bool hasWeaponItem = std::any_of(weaponItems.begin(), weaponItems.end(), IsKey);
    if (owned.empty() && outfitAp.empty() && equipped.empty() && !disabledModifiers &&
        !hasWeaponSkin && !hasWeaponItem && loadouts.empty() &&
        std::none_of(looks.begin(), looks.end(), IsKey) && !fs::exists(path) &&
        (path == legacy || !fs::exists(legacy))) {
        return;
    }
    fs::create_directories(path.parent_path());
    auto temporary = path;
    temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    for (const auto& key : owned) {
        output << key << '\n';
    }
    for (const auto& key : equipped) {
        output << equippedPrefix << key << '\n';
    }
    for (std::size_t player = 0; player < looks.size(); ++player) {
        if (IsKey(looks[player])) output << appearancePrefix << player << '=' << looks[player] << '\n';
    }
    for (std::size_t player = 0; player < weaponSkins.size(); ++player) {
        if (IsKey(weaponSkins[player])) output << weaponPrefix << player << '=' << weaponSkins[player] << '\n';
    }
    for (std::size_t player = 0; player < weaponItems.size(); ++player) {
        if (IsKey(weaponItems[player])) output << gearPrefix << player << '=' << weaponItems[player] << '\n';
    }
    for (const auto& [id, value] : loadouts) {
        if (IsKey(id) && ValidLoadout(value)) output << skillPrefix << id << '=' << value << '\n';
    }
    if (disabledModifiers) {
        output << modifierPrefix << disabledModifiers << '\n';
    }
    for (const auto& [key, amount] : outfitAp) {
        output << apPrefix << key << '=' << amount << '\n';
    }
    output.close();
    if (!output || !MoveFileExW(temporary.c_str(), path.c_str(),
                               MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        throw std::runtime_error("Could not save FITS ownership");
    }
}

}
