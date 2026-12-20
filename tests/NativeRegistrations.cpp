#include "../src/NativeRegistrations.h"
#include "../src/OptionalBindings.h"
#include <cassert>

using namespace native_registration;

static void CheckOptionalBindings() {
    unsigned calls = 0;
    std::array<std::string_view, 7> current{};
    for (bool legacy : {false, true}) {
        for (bool guest : {false, true}) {
            const auto before = calls;
            const auto found = optional_bindings::Resolve(legacy, guest,
                [&](const char* const* rules, std::size_t count, rebirth_addr::Result* out) {
                    ++calls;
                    assert(count == (guest ? 7u : 3u));
                    for (std::size_t i = 0; i < count; ++i) {
                        assert(rules[i] && *rules[i]);
                        if (!legacy) current[i] = rules[i];
                        else assert((current[i] == rules[i]) == (i != 6));
                        if (i == 1) continue; // The popup can fail independently.
                        out[i].address = 1 + i;
                        out[i].status = rebirth_addr::Status::Ok;
                    }
                });
            assert(calls == before + 1);
            assert(found.path.address == 1 && !found.notification && found.input.address == 3);
            assert(found.quickRemove.address == (guest ? 4u : 0u));
            assert(found.fieldMenu.address == (guest ? 5u : 0u));
            assert(found.hover[0].address == (guest ? 6u : 0u));
            assert(found.hover[1].address == (guest ? 7u : 0u));
        }
    }
}

int main() {
    CheckOptionalBindings();
    using Word = std::uintptr_t;
    std::array<std::byte, 32> code{};
    std::array<Word, 24> data{};
    const Word text = reinterpret_cast<Word>(code.data());
    const Word base = reinterpret_cast<Word>(data.data());
    const Word label = reinterpret_cast<Word>(&data[16]);
    const Image image{{text, sizeof(code)}, {base, sizeof(data)}};
    std::memcpy(&data[16], "Read\0Reader\0Ready", 18);
    data[0] = label;
    data[1] = text;
    data[2] = label;
    data[3] = text; // Same target is valid.
    data[4] = label + 5;
    data[5] = text + 8;
    data[6] = label + 12;
    data[7] = text + 16;
    data[8] = label + 12;
    data[9] = text + 24; // Different targets are ambiguous.
    data[10] = base + sizeof(data) - 1;
    data[11] = text + 8;
    data[12] = label;
    data[13] = text + 31; // In range, but too short for this wrapper.
    data[14] = label;
    data[15] = text - 1;
    data.back() = label; // No second word.

    auto accept = [](Word address, ImageSection, ImageSection) { return address; };
    auto check = [&] {
        assert(LookupPass::Find(image, "Read", 8, accept) == text);
        assert(LookupPass::Find(image, "Reader", 8, accept) == text + 8);
        assert(!LookupPass::Find(image, "Ready", 8, accept));
        assert(!LookupPass::Find(image, "Rea", 8, accept));
        assert(!LookupPass::Find(image, "read", 8, accept));
        assert(!LookupPass::Find(image, "Read", 1, accept));
        assert(!LookupPass::Find({}, "Read", 8, accept));
        assert(LookupPass::Find(image, "Ready", 8,
            [=](Word address, ImageSection, ImageSection) {
                return address == text + 24 ? address : 0;
            }) == text + 24);
    };

    check();
    {
        LookupPass pass(image);
        check();
        {
            LookupPass nested({image.code, {base, 2 * sizeof(Word)}});
            check();
        }
        check();
    }
    // Late callers must see new entries and must not reuse the startup index.
    data[10] = label;
    assert(!LookupPass::Find(image, "Read", 8, accept));
}
