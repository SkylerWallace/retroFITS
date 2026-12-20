#pragma once

#include "third_party/rebirth_addr/rebirth_addr.h"
#include <array>

namespace optional_bindings {

struct Sites {
    rebirth_addr::Result path, notification, input;
    rebirth_addr::Result quickRemove, fieldMenu;
    std::array<rebirth_addr::Result, 2> hover;
};

// Resolve the optional features together before installing any of them.
// Each installer still validates the result and can independently decline it.
template<class Scan = decltype(&rebirth_addr::run_rules)>
Sites Resolve(bool legacy, bool guestEquipment, Scan scan = rebirth_addr::run_rules) {
    constexpr auto path =
        "PE8 ?? ?? ?? ?? 48 8D 4C 24 40 83 78 50 01 41 0F 9E C0 33 D2 "
        "E8 ?? ?? ?? ?? 48 8B 4C 24 40 48 85 C9 74 05 E8 ?? ?? ?? ?? 48 8B CB E8|Tt";
    constexpr auto notification =
        "WHighResScreenshotSavedAs|R|-3|?4C 8D 0D ?? ?? ?? ?? 4C 8D 05 ?? ?? ?? ?? 48 8D 15"
        "|+C2|?E8 ?? ?? ?? ?? 4C 8D 45 E0 48 8B C8 48 8D 54 24 40 E8 ?? ?? ?? ?? 48 8D 4C 24 40 E8"
        "|+11|Tt";
    constexpr auto input =
        "P48 8D 05 ?? ?? ?? ?? 41 83 C8 FF 48 89 86 18 01 00 00 4C 89 A6 20 01 00 00|@3|Tr";
    constexpr auto quickRemove =
        "P83 F8 FF 0F 84 ?? ?? ?? ?? 8A CB E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? "
        "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 41 8A ?? 8A CB E8|Tt";
    constexpr auto fieldMenu =
        "PE8 ?? ?? ?? ?? 88 83 BC 03 00 00 84 C0 74 09 33 D2 B1 01 E8 ?? ?? ?? ??|Tt";
    // Both button delegates independently choose BtnHover or its disabled
    // counterpart. The reverse animation has a different call site on 1.005.
    constexpr auto enter =
        "PE8 ?? ?? ?? ?? 48 8B CB 84 C0 74 0E E8 ?? ?? ?? ?? "
        "48 8B 15 ?? ?? ?? ?? EB 0C E8 ?? ?? ?? ?? 48 8B 15 ?? ?? ?? ?? C5 FA 10 05 ?? ?? ?? ?? "
        "C5 FA 11 44 24 28 41 B9 01 00 00 00 C7 44 24 20 00 00 00 00 C5 E8 57 D2 48 8B C8 E8|+11|Tt";
    constexpr auto leave104 =
        "PE8 ?? ?? ?? ?? 48 8B CB 84 C0 74 0E E8 ?? ?? ?? ?? "
        "48 8B 15 ?? ?? ?? ?? EB 0C E8 ?? ?? ?? ?? 48 8B 15 ?? ?? ?? ?? C5 FA 10 05 ?? ?? ?? ?? "
        "C5 FA 11 44 24 28 41 B9 01 00 00 00 C7 44 24 20 01 00 00 00 C5 E8 57 D2 48 8B C8 E8|+11|Tt";
    constexpr auto leave105 =
        "PE8 ?? ?? ?? ?? 48 8B CB 84 C0 74 0E E8 ?? ?? ?? ?? "
        "48 8B 15 ?? ?? ?? ?? EB 0C E8 ?? ?? ?? ?? 48 8B 15 ?? ?? ?? ?? C5 FA 10 05 ?? ?? ?? ?? "
        "41 B9 01 00 00 00 48 8B C8 C5 FA 11 44 24 28 C5 E8 57 D2 44 89 4C 24 20 E8|+11|Tt";
    const char* rules[]{path, notification, input, quickRemove, fieldMenu, enter, legacy ? leave104 : leave105};
    constexpr std::size_t portraits = 3;
    rebirth_addr::Result results[std::size(rules)]{};
    scan(rules, guestEquipment ? std::size(rules) : portraits, results);
    return {results[0], results[1], results[2], results[3], results[4], {results[5], results[6]}};
}

} // namespace optional_bindings
