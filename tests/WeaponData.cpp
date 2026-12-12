#include "../src/WeaponRegistry.h"
#include <cassert>
#include <cstdio>
#include <map>

using namespace weapon_data;

Name Id(const char* name) {
    static std::map<std::string, Name> ids;
    return ids.emplace(name, ids.size() + 1).first->second;
}

struct Fixture {
    std::vector<std::byte> bytes;
    Table view;
    Fixture(std::size_t stride, const std::vector<std::string>& rows)
        : bytes(0x1000 + rows.size() * stride + 256), view{bytes.data(), bytes.size(), stride} {
        auto* p = view.memory;
        Write<Name>(p, 0xb1);
        Write<unsigned>(p + 8, static_cast<unsigned>(rows.size()));
        Write<unsigned>(p + 0x18, static_cast<unsigned>(rows.size()));
        Link(p+0x28, p+0xf00);
        Write(p+0x30,1);
        Write(p+0xf00,static_cast<int>(rows.size())-1);
        Link(p+0x48, p+0x1000);
        Write<unsigned>(p + 0x50, static_cast<unsigned>(rows.size()));
        for (unsigned i = 0; i < rows.size(); ++i) {
            Write(p + 0x58 + 20 * i, Id(rows[i].c_str()));
            Write(p + 0x60 + 20 * i, i);
            Write(p + 0x64 + 20 * i, i-1);
        }
    }
    std::byte* row(const char* name) const { return view.Find(Id(name)); }
};

int main() {
    const char* base="W_TSW_0001";
    Fixture eq(0x210, {base, "W_TSW_0101"}), it(0x178,{base});
    Write(it.row(base)+0x144,1001);
    for (int i=0;i<2;++i) {
        const auto& w=stock_weapons::weapons[i];
        auto* weapon=eq.row(w.id);
        Write(weapon+0x180,Id(w.id));
        Write(weapon+0x158,Id(w.ability));
        Write(weapon+0x160,Name(70+i));
        Write(weapon+0x1f8,22+10*i);
        Write(weapon+0x18c,22+2*i);
        Write(weapon+0x206,std::uint8_t{1});
        Link(weapon, eq.bytes.data()+eq.bytes.size()-16+i*4);
        Write(weapon+8,1);
        Write(weapon+12,1);
    }
    std::vector<std::string> nodes;
    for (int i=0;i<10;++i) for (int j=0;j<7;++j) nodes.push_back(Node(base,i,j));
    Fixture up(0xd8,nodes);
    for (int i=0;i<70;++i) {
        auto* row=up.row(nodes[i].c_str());
        Write(row+0xb8,Id(base));
        Write(row+0xcc, static_cast<unsigned char>(i%7==0 ? 1 : i%7==1 ? 3 : 4));
        Write(row+0xc8,i);
        Write(row+0xcd,static_cast<unsigned char>(i/7));
        auto* value=up.bytes.data()+up.bytes.size()-48+(i/7)*4;
        Write(value,50+i/7);
        Link(row+0x50,value);
        Write(row+0x58,1);
        Write(row+0x5c,1);
    }
    const auto original=eq.bytes, originalSkills=up.bytes, originalItems=it.bytes;
    outfit_effects::WeaponSkin mod{0,"test",L"Test","",{}}, bare{0,"bare",L"Bare","",{}};
    mod.profile.skills={SkillId(base,1),SkillId(base,0)};
    mod.profile.ability="PC0000_AtkBurst08";
    mod.profile.attack=44;
    mod.profile.magicAttack=0;
    mod.profile.materiaSlots=outfit_effects::MateriaLayout{2,2};
    std::vector<Registration> rows{{&mod,std::string(64,'a')},{&bare,std::string(8,'a')+std::string(56,'b')}};
    Registry r;
    r.Prepare(it.view,eq.view,up.view,Id,[](Name){return 0u;},rows);
    assert(rows[0].unique!=rows[1].unique);
    assert(original==eq.bytes && originalSkills==up.bytes && originalItems==it.bytes);
    r.Publish();
    assert(r.upgrades.Count()==210 && r.items.Count()==3 && r.equipment.Count()==4);
    auto* test=r.equipment.Find(rows[0].name);
    auto* inherited=r.equipment.Find(rows[1].name);
    assert(Read<int>(test+0x1f8)==44 && Read<int>(test+0x18c)==0);
    assert(Read<int>(inherited+0x1f8)==22 && Read<int>(inherited+0x18c)==22);
    assert(Read<Name>(test+0x160)==71 && Read<Name>(inherited+0x160)==70);
    assert(Payload(test)==Payload(r.equipment.Find(Id("W_TSW_0101"))));
    assert(Read<unsigned short>(test+0x206)==0x202 && Read<unsigned short>(inherited+0x206)==1);
    for (int i=0;i<2;++i) {
        auto parent=Id(Node(rows[0].row,i,0).c_str());
        auto* skill=r.upgrades.Find(Id(Node(rows[0].row,i,1).c_str()));
        assert(Read<unsigned char>(r.upgrades.Find(parent)+0xcd)==1-i);
        assert(Read<Name>(skill+0xa0)==parent && Read<int>(skill+0xc8)==i*7+1);
        assert(Read<int>(Payload(skill+0x50))==51-i);
    }
    r.Restore();
    assert(original==eq.bytes && originalSkills==up.bytes && originalItems==it.bytes);
    eq.view.size=0x80;
    assert(!eq.row(base));
    std::puts("Independent weapon registration tests passed");
}
