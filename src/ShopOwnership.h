#pragma once

#include "PlayerRoster.h"

#include <cstddef>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>

namespace fits_shop {

using WeaponSkins = std::array<std::string, player_roster::weaponAppearanceCount>;
using OutfitSkins = std::array<std::string, player_roster::outfitCount>;
using WeaponEquipment = std::array<std::string, player_roster::weaponEquipmentCount>;
// Each position is an upgrade group (0..9), or '-' for an unused skill slot.
using WeaponLoadouts = std::map<std::string, std::string>;

std::string OutfitKey(const std::string& identity);
bool IsOwned(const std::string& key);
void RememberUnlock(const std::string& key);
bool CanPurchase();
// Changes when saved progression or modifier state can affect equipped FITs.
std::uint64_t EffectRevision();
bool ModifiersDisabled(std::uint8_t player);
void ToggleModifiers(std::uint8_t player);
std::uint64_t OutfitAp(const std::string& key);
void AwardOutfitAp(const std::string& key, std::uint64_t amount);
bool Purchase(const std::string& key, const std::function<bool(int)>& pay, int price);
std::set<std::string> Load(const std::byte* data, int size, std::wstring_view slot,
                           WeaponSkins& weaponSkins, WeaponEquipment& weapons,
                           WeaponLoadouts* loadouts = nullptr, OutfitSkins* looks = nullptr);
void Save(const std::byte* data, int size, std::wstring_view slot,
          const std::set<std::string>& equipped, const WeaponSkins& weaponSkins,
          const WeaponEquipment& weapons, const WeaponLoadouts& loadouts = {},
          const OutfitSkins& looks = {});
void Reset();

}
