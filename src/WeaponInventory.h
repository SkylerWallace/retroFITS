#pragma once

#include "ShopOwnership.h"
#include "WeaponRegistry.h"

// Rebirth's reader has already decoded a save into a work buffer here. The
// game consumes that buffer after the callback. Do not patch the player's file.
// Only use matching free item AND upgrade records in the normal party inventory.
// The guest, flashback, and alternate party inventories remain separate.
namespace weapon_data {

inline unsigned SkillKey(unsigned unique, int i) {
    return 0x70000000u + unique * 100 + i * 7;
}

class Inventory {
    static constexpr int slots = 128;
    static constexpr int first = 300000;
    static constexpr unsigned empty = 0x00ff0000;
    std::byte* items_{};
    std::byte* upgrades_{};
    std::byte* equipped_{};
    std::byte* Item(int i) const { return items_ + i*32; }
    std::byte* Upgrade(int i) const { return upgrades_ + i*96; }
    std::byte* Equipped(unsigned player) const { return equipped_ + player*0x100; }
    int Find(unsigned id) const {
        for (int i=0; i<slots; ++i) if (Read<unsigned>(Item(i)+8)==id) return i;
        return -1;
    }

    bool Available(int i) const {
        const auto* it = Item(i);
        const auto* up = Upgrade(i);
        if (Read<unsigned>(it)!=empty || Read<int>(it+8)!=-1 || Read<int>(up)!=-1 || Read<int>(up+4)!=-1)
            return false;
        for (int n=12; n<32; n+=4) if (Read<int>(it+n)) return false;
        for (int n=8; n<96; n+=4)
            if (Read<int>(up+n) != (n>=16 && n<48 ? -1 : 0)) return false;
        return true;
    }

public:
    // Once play has begun, new grants must never change the equipped slot.
    bool BindRows(std::byte* items, std::byte* upgrades) {
        *this = {};
        if (!items || !upgrades) return false;
        for (int i=0; i<slots; ++i)
            if (Read<int>(items + 4 + 32*i) != first+i) return false;
        items_ = items;
        upgrades_ = upgrades;
        return true;
    }

    bool Bind(std::byte* buffer, std::size_t bytes) {
        *this = {};
        if (!buffer || bytes < 0xe4330 || std::memcmp(buffer+0x10,"RESDRESDRESDRESD",16) ||
            Read<unsigned>(buffer+0x24)!=0xe4320) return false;
        if (!BindRows(buffer+0x5fa68, buffer+0xb3a68)) return false;
        equipped_ = buffer+0xcc;
        return true;
    }

    bool Contains(unsigned id) const { return items_ && Find(id)>=0; }

    bool Grant(const Registration& entry, unsigned player,
               const fits_shop::WeaponEquipment& equipped, const fits_shop::WeaponLoadouts& skills) {
        if (!items_ || player>=equipped.size() || Find(entry.unique)>=0) return false;
        const auto starter = Find(stock_weapons::weapons[player*7].uniqueId);
        if (starter<0) return false;
        // Keep the low slots open for normal item pickups. Reserve enough
        // space for all 52 stock weapons even in a brand new game.
        int i = slots-1;
        while (i>=52 && !Available(i)) --i;
        if (i<52) return false;
        auto* it = Item(i);
        auto* up = Upgrade(i);
        Write(it, 0x30000u);
        Write(it+8, entry.unique);
        Write(it+12, 1);
        Write(it+16, Read<int>(Item(starter)+16));
        Write(up, first+i);
        Write(up+4, entry.unique);
        Write(up+8, 1u << (16 + player));
        const auto saved = skills.find(entry.identity);
        if (saved != skills.end() && saved->second.size()==4) {
            for (unsigned j=0; j<4; ++j) {
                char c = saved->second[j];
                if (c>='0' && c<='9') Write(up+16+j*4, SkillKey(entry.unique, c-'0'));
            }
        }
        if (equipped_ && equipped[player]==entry.identity) Write(Equipped(player), first+i);
        return true;
    }

    // Remove a mod item from the game's outgoing snapshot. Only portable
    // group numbers and the stable pack key go into the matching FITS file.
    bool Extract(const Registration& entry, unsigned player, fits_shop::WeaponEquipment& equipped,
                 fits_shop::WeaponLoadouts& skills) {
        if (!equipped_ || player>=equipped.size()) return false;
        const auto i = Find(entry.unique);
        if (i<52) return false;
        auto* it = Item(i);
        auto* up = Upgrade(i);
        if (Read<int>(up)!=first+i || Read<unsigned>(up+4)!=entry.unique) return false;
        const auto starter = Find(stock_weapons::weapons[player*7].uniqueId);
        if (starter<0) return false;
        if (Read<int>(Equipped(player))==first+i) {
            equipped[player] = entry.identity;
            Write(Equipped(player), first+starter);
        }
        std::string groups(4,'-');
        for (unsigned j=0; j<4; ++j) {
            const auto uid = Read<unsigned>(up+16+j*4);
            for (int g=0; g<10; ++g)
                if (uid==SkillKey(entry.unique,g)) groups[j]=static_cast<char>('0'+g);
        }
        if (groups!="----") skills[entry.identity]=groups;
        std::memset(it,0,32);
        Write(it,empty);
        Write(it+4,first+i);
        Write(it+8,-1);
        std::memset(up,0,96);
        Write(up,-1);
        Write(up+4,-1);
        std::memset(up+16,0xff,32);
        return true;
    }
};

} // namespace weapon_data
