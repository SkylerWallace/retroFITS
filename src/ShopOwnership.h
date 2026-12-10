#pragma once

#include <cstddef>
#include <array>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <string_view>

namespace fits_shop {

using WeaponSkins = std::array<std::string, 7>;

std::string OutfitKey(const std::string& identity);
bool IsOwned(const std::string& key);
bool CanPurchase();
bool ModifiersDisabled(std::uint8_t player);
void ToggleModifiers(std::uint8_t player);
std::uint64_t OutfitAp(const std::string& key);
void AwardOutfitAp(const std::string& key, std::uint64_t amount);
bool Purchase(const std::string& key, const std::function<bool(int)>& pay, int price);
std::set<std::string> Load(const std::byte* data, int size, std::wstring_view slot,
                           WeaponSkins& weaponSkins);
void Save(const std::byte* data, int size, std::wstring_view slot,
          const std::set<std::string>& equipped, const WeaponSkins& weaponSkins);
void Reset();

}
