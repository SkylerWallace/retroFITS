#pragma once
#include "WeaponData.h"
#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

// Construct native rows before the item index is built. The resident assets own
// their strings and array payloads. New rows borrow those immutable payloads,
// but have their own headers, keys, item IDs, and upgrade node IDs.
namespace weapon_data {

using HashName = unsigned(*)(Name);

inline void Check(bool test, const char* reason) {
    if (!test) throw std::runtime_error(reason);
}

template<class T> void Write(std::byte* destination, T value) {
    std::memcpy(destination, &value, sizeof(value));
}

inline const std::byte* Payload(const std::byte* field) {
    auto encoded = Read<std::intptr_t>(field);
    Check((encoded & 1) || !encoded, "unexpected unfrozen pointer");
    return encoded ? reinterpret_cast<const std::byte*>(
        reinterpret_cast<std::intptr_t>(field) + (encoded >> 1)) : nullptr;
}

inline void Link(std::byte* field, const void* data) {
    const auto distance = reinterpret_cast<std::intptr_t>(data) - reinterpret_cast<std::intptr_t>(field);
    Write<std::intptr_t>(field, data ? (distance * 2 + 1) : 0);
}

inline void Borrow(std::byte* dst, const std::byte* src, int bytes) {
    for (int off = 0; off < bytes; off += 16) {
        const auto n = Read<unsigned>(src + off + 8);
        const auto* data = Payload(src + off);
        Check(n == Read<unsigned>(src + off + 12) && n < 65536 && (!n || data), "invalid array size");
        Link(dst + off, data);
        Write(dst + off + 8, n);
        Write(dst + off + 12, n);
    }
}

// Frozen TSparseArray entries are contiguous in cooked tables. Preserve all
// existing indexes and bucket chains, including any additions by other packs.
class Image {
    std::vector<std::byte> entries_, data_;
    std::vector<unsigned> bits_, buckets_;
    std::array<std::byte, 0x58> original_{};
    Table table_{};
    unsigned count_{};
    int arrays_{};
    HashName hash_{};
    bool published_{};

    void Point(std::byte* dest, const void* data, unsigned count) {
        Link(dest, data);
        Write(dest + 8, count);
        Write(dest + 12, count);
    }
public:
    Image() = default;
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;

    void Start(Table input, int arrays, unsigned extra, HashName hash) {
        Check(!published_ && input.memory && input.size >= 0x58 && hash, "missing data object");
        auto* b = input.memory;
        const auto count = Read<unsigned>(b + 8);
        const auto buckets = Read<unsigned>(b + 0x30);
        Check(count && count < 65536 && count + extra <= 65536 && buckets &&
              !(buckets & (buckets-1)) && buckets <= 65536 && Read<unsigned>(b + 0x24) == 0 &&
              count == Read<unsigned>(b + 0x18) && buckets <= input.size/4 && input.Find(Read<Name>(b + 0x58)),
              "unsupported frozen data object");
        const auto* chain = Payload(b + 0x28);
        const auto* rows = Payload(b + 0x48);
        Check(chain >= b && chain <= b + input.size - 4 * buckets && rows >= chain + 4 * buckets,
              "bad bucket bounds");
        table_ = input;
        count_ = count;
        hash_ = hash;
        arrays_ = arrays;
        std::memcpy(original_.data(), b, original_.size());
        buckets_.resize(buckets);
        std::memcpy(buckets_.data(), chain, buckets * 4);
        entries_.resize((count + extra) * 20);
        data_.resize((count + extra) * input.stride);
        std::memcpy(entries_.data(), b + 0x58, count * 20);
        for (unsigned i = 0; i < count; ++i) {
            const auto* entry = entries_.data() + i * 20;
            Check(Read<unsigned>(entry+8) < count && Read<unsigned>(entry+16) < buckets,
                  "unexpected table index");
            Copy(Row(i), rows + i * input.stride);
        }
    }

    void Copy(std::byte* to, const std::byte* from) {
        Borrow(to, from, arrays_);
        std::memcpy(to + arrays_, from + arrays_, table_.stride - arrays_);
    }

    std::byte* Row(unsigned i) { return data_.data() + i * table_.stride; }
    unsigned Count() const { return count_; }

    std::byte* Find(Name key) {
        if (!key) return nullptr;
        auto h = hash_(key) & (buckets_.size() - 1);
        auto i = buckets_[h];
        for (unsigned n = 0; i != ~0u; ++n) {
            Check(i < count_ && n < count_, "invalid bucket chain");
            auto* entry = entries_.data() + i * 20;
            if (Read<Name>(entry) == key) return Row(Read<unsigned>(entry + 8));
            i = Read<unsigned>(entry + 12);
        }
        return nullptr;
    }

    std::byte* Add(Name key, const std::byte* from) {
        Check(key && from && !Find(key) && count_ < entries_.size()/20, "duplicate or invalid weapon key");
        const auto h = hash_(key) & static_cast<unsigned>(buckets_.size() - 1);
        auto* entry = entries_.data() + count_ * 20;
        Write(entry, key);
        Write(entry + 8, count_);
        Write(entry + 12, buckets_[h]);
        Write(entry + 16, h);
        buckets_[h] = count_;
        auto* row = Row(count_++);
        Copy(row, from);
        return row;
    }

    void Finish() {
        bits_.assign((count_ + 31)/32, ~0u);
        if (count_ % 32) bits_.back() = (1u << (count_ % 32)) - 1;
        Check(!published_ && !std::memcmp(table_.memory, original_.data(), original_.size()),
              "resident table changed during registration");
    }

    // The owner retains its allocation. Its property schema at +0x38 and
    // allocation address never change. Publish only after all three builds pass.
    void Publish() noexcept {
        auto* b = table_.memory;
        Point(b, entries_.data(), count_);
        Point(b + 0x10, bits_.data(), count_);
        Link(b + 0x28, buckets_.data());
        Point(b + 0x48, data_.data(), count_);
        published_ = true;
    }

    void Restore() noexcept {
        if (published_) std::memcpy(table_.memory, original_.data(), original_.size());
        published_ = false;
    }
};

struct Registration {
    const outfit_effects::WeaponSkin* skin{};
    std::string identity; // SHA-256 of plugin, character, and profile ID.
    std::string row;
    Name name{};
    unsigned unique{};
};

inline std::string Node(const std::string& weapon, int group, int child) {
    return weapon + "_0" + char('0' + group) + "_000" + char('0' + child);
}

class Registry {
    std::set<unsigned> itemIds_, nodeIds_;
    std::vector<std::wstring> labels_;

    static void Label(std::byte* field, const std::wstring& label) {
        const auto count = static_cast<unsigned>(label.size()+1);
        Link(field, label.c_str());
        Write(field+8, count);
        Write(field+12, count);
    }

    void AddNodes(Key key, const Registration& entry, const std::string& base) {
        const auto& profile = entry.skin->profile;
        for (int i = 0; i < 10; ++i) {
            Name parent{};
            for (int j = 0; j < 7; ++j) {
                const auto old = key(Node(base, i, j).c_str());
                const auto* original = upgrades.Find(old);
                if (!original && j == 6) continue;
                Check(original && Read<Name>(original + 0xb8) == key(base.c_str()), "missing weapon upgrade");
                const auto id = key(Node(entry.row, i, j).c_str());
                auto* dst = upgrades.Add(id, original);
                if (!j) parent = id;
                else Write(dst+0xa0, parent);
                Write(dst+0xb8, entry.name);
                unsigned uid = 0x70000000u + entry.unique * 100 + i * 7 + j;
                Check(nodeIds_.insert(uid).second, "upgrade ID collision");
                Write(dst+0xc0, uid);
                if (i < static_cast<int>(profile.skills.size()) && j < 2) {
                    auto source = profile.skills[i];
                    if (!j) source.back() = '0';
                    const auto* src = upgrades.Find(key(source.c_str()));
                    Check(src && (j ? Read<unsigned char>(src+0xcc)==3 :
                          Read<unsigned char>(src+0xcc)<=2), "unknown skill");
                    Borrow(dst, src, 0xa0);
                    if (!j) {
                        dst[0xcd] = src[0xcd]; // Core icon and automatic selection preferences
                        std::memcpy(dst+0xd1, src+0xd1, 3);
                    }
                }
                // Type 115 advances the slot modification array. Clear just
                // these automatic effects for explicit, fixed Materia layouts.
                if (profile.materiaSlots && j > 1 && Read<unsigned>(dst+0x58) == 1 &&
                    Read<int>(Payload(dst+0x50)) == 115) {
                    std::memset(dst, 0, 0xa0);
                }
            }
        }
    }

public:
    Image items, equipment, upgrades;
    void Prepare(Table it, Table eq, Table up, Key key, HashName hash, std::vector<Registration>& entries) {
        Check(it.stride == 0x178 && eq.stride == 0x210 && up.stride == 0xd8 && key &&
              !entries.empty() && entries.size() <= 512, "invalid registration input");
        const auto n = static_cast<unsigned>(entries.size());
        items.Start(it, 0x110, n, hash);
        equipment.Start(eq, 0x140, n, hash);
        upgrades.Start(up, 0xa0, n * 70, hash);
        labels_.reserve(n);
        for (unsigned i=0; i<items.Count(); ++i) itemIds_.insert(Read<unsigned>(items.Row(i)+0x144));
        for (unsigned i=0; i<upgrades.Count(); ++i) nodeIds_.insert(Read<unsigned>(upgrades.Row(i)+0xc0));
        for (auto& entry : entries) {
            Check(entry.skin && entry.identity.size()==64, "missing registration");
            const auto& skin = *entry.skin;
            const auto* base = Template(skin);
            Check(base && skin.profile.skills.size() <= 10, "invalid weapon template");
            const auto& profile = skin.profile;
            const auto id = key(base->id);
            const auto* item = items.Find(id);
            const auto* gear = equipment.Find(id);
            Check(item && gear && Read<int>(item+0x144)==base->uniqueId &&
                  Read<Name>(gear+0x180)==id && Read<Name>(gear+0x158)==key(base->ability),
                  "weapon template mismatch");
            entry.row = std::string(base->id,6) + "RF" + entry.identity.substr(0,16);
            entry.name = key(entry.row.c_str());
            const auto seed = std::stoul(entry.identity.substr(0,8), nullptr, 16);
            entry.unique = 1053 + seed % 947;
            // Item IDs are transient. Only the stable identity and skill
            // positions cross the save boundary. Skip occupied numbers.
            for (unsigned tries=0; !itemIds_.insert(entry.unique).second; ++tries) {
                Check(tries < 947, "no free weapon IDs");
                entry.unique = entry.unique == 1999 ? 1053 : entry.unique+1;
            }
            auto* newItem = items.Add(entry.name, item);
            Write(newItem+0x144, entry.unique);
            labels_.push_back(skin.family.empty() ? skin.name : skin.family);
            Label(newItem+0x100, labels_.back());
            auto* newGear = equipment.Add(entry.name, gear);
            Write(newGear+0x180, entry.name);
            if (profile.attack >= 0) Write(newGear+0x1f8, profile.attack);
            if (profile.magicAttack >= 0) Write(newGear+0x18c, profile.magicAttack);
            if (profile.materiaSlots) {
                const auto layout = *profile.materiaSlots;
                Check(2 * layout.linkedPairs + layout.single <= 6, "too many Materia slots");
                Write(newGear+0x206, layout.linkedPairs);
                Write(newGear+0x207, layout.single);
                std::memset(newGear+0xd0, 0, 16);
            }
            if (!profile.ability.empty()) {
                const std::byte* src{};
                for (const auto& w : stock_weapons::weapons)
                    if (w.player == skin.player && profile.ability == w.ability) src = equipment.Find(key(w.id));
                Check(src && Read<Name>(src+0x158)==key(profile.ability.c_str()), "unknown weapon ability");
                // SkillTextLabel_Array contains the localized battle help,
                // separate from the ability key and the proficiency hint.
                for (int offset : {0x00, 0x70, 0xf0, 0x110, 0x120, 0x130}) Borrow(newGear+offset, src+offset, 16);
                std::memcpy(newGear+0x158, src+0x158, 16);
                std::memcpy(newGear+0x178, src+0x178, 8);
                std::memcpy(newGear+0x1f0, src+0x1f0, 4);
            }
            AddNodes(key, entry, base->id);
        }
        items.Finish();
        equipment.Finish();
        upgrades.Finish();
    }
    void Publish() noexcept { upgrades.Publish(); equipment.Publish(); items.Publish(); }
    void Restore() noexcept { items.Restore(); equipment.Restore(); upgrades.Restore(); }
};

} // namespace weapon_data
