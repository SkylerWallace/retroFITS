#include "../src/WeaponInventory.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <filesystem>

using namespace weapon_data;

static void Exercise(std::vector<std::byte> bytes) {
    const auto original = bytes;
    Inventory inventory;
    assert(!inventory.Bind(bytes.data(), 128));
    assert(inventory.Bind(bytes.data(), bytes.size()));
    fits_shop::WeaponEquipment equipped{}, result{};
    fits_shop::WeaponLoadouts skills, loaded;
    std::vector<Registration> entries;
    for (int n=0; n<26; ++n) {
        const auto id = std::string(63,'0') + char('a'+n);
        entries.push_back({nullptr,id,"",0,static_cast<unsigned>(1100+n)});
        skills[id] = n % 2 ? "37--" : "9-41";
    }
    const int starter = Read<int>(bytes.data()+0xcc);
    equipped[0] = entries[3].identity;
    for (const auto& row : entries) {
        assert(inventory.Grant(row, 0, equipped, skills));
        assert(!inventory.Grant(row, 0, equipped, skills));
    }
    assert(Read<int>(bytes.data()+0xcc)==300124);
    assert(Read<unsigned>(bytes.data()+0xb3a68+124*96+16)==SkillKey(entries[3].unique,3));
    for (const auto& row : entries) assert(inventory.Extract(row, 0, result, loaded));
    assert(loaded==skills && result==equipped);
    // Vanilla keeps a real starter equipped if FITS is unavailable.
    assert(Read<int>(bytes.data()+0x5fa68+(Read<int>(bytes.data()+0xcc)-300000)*32+8)==1001);
    Write(bytes.data()+0xcc,starter);
    assert(bytes==original);
    equipped = {};
    result = {};
    for (const auto& row : entries) assert(inventory.Grant(row,0,equipped,{}));
    for (const auto& row : entries) assert(inventory.Extract(row,0,result,loaded));
    assert(bytes==original && result==equipped);

    // A grant during play must not equip an old selection or touch the save.
    Inventory live;
    auto* items = bytes.data()+0x5fa68;
    auto* upgrades = bytes.data()+0xb3a68;
    assert(live.BindRows(items, upgrades));
    equipped[0] = entries[0].identity;
    assert(live.Grant(entries[0], 0, equipped, skills));
    assert(live.Contains(entries[0].unique));
    assert(!live.Extract(entries[0], 0, result, loaded));
    assert(Read<int>(bytes.data()+0xcc)==starter);
    assert(inventory.Extract(entries[0], 0, result, loaded));
    assert(bytes==original);
    assert(!live.BindRows(items+32, upgrades));
    assert(!live.Grant(entries[0], 0, equipped, skills));
}

int wmain(int argc, wchar_t** argv) {
    std::vector<std::byte> fixture(0xe4330);
    std::memcpy(fixture.data()+16,"RESDRESDRESDRESD",16);
    Write(fixture.data()+0x24,0xe4320);
    Write(fixture.data()+0xcc,300000);
    for (int i=0; i<128; ++i) {
        auto* item=fixture.data()+0x5fa68+i*32;
        auto* up=fixture.data()+0xb3a68+i*96;
        Write(item,i?0xff0000:0x30000);
        Write(item+4,300000+i);
        Write(item+8,i?-1:1001);
        Write(up,i?-1:300000);
        Write(up+4,i?-1:1001);
        std::memset(up+16,0xff,32);
    }
    Exercise(fixture);
    Inventory full;
    assert(full.Bind(fixture.data(), fixture.size()));
    for (unsigned i=0; i<77; ++i) {
        Registration entry{nullptr,"test","",0,1200+i};
        assert(full.Grant(entry,0,{},{})==(i<76));
    }
    assert(Read<int>(fixture.data()+0x5fa68+32*51+8)==-1);
    unsigned tested{};
    // Optional read-only integration test, including both playthrough records.
    for (int n=1;n<argc;++n) {
        std::ifstream input(std::filesystem::path(argv[n]), std::ios::binary);
        assert(input);
        for (auto start : {0,0x771130}) {
            std::vector<std::byte> copy(0xe4330);
            input.seekg(start);
            input.read(reinterpret_cast<char*>(copy.data()),copy.size());
            assert(input);
            Exercise(std::move(copy));
            ++tested;
        }
    }
    std::printf("Weapon inventory fixture and %u in-memory save record checks passed\n",tested);
}
