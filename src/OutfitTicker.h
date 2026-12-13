#pragma once

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

namespace outfit_ticker {

// A cut falls between UTF-16 characters. Keep combining marks and joined
// emoji with their base when shortening a localized or imported name.
inline bool CanCut(const std::wstring& name, std::size_t at) {
    const wchar_t next = name[at];
    if (IS_LOW_SURROGATE(next) || next == 0x200D || name[at - 1] == 0x200D ||
        (next >= 0xFE00 && next <= 0xFE0F)) return false;
    WORD kind{};
    return !GetStringTypeW(CT_CTYPE3, &next, 1, &kind) ||
           !(kind & (C3_NONSPACING | C3_DIACRITIC | C3_VOWELMARK));
}

// Measure complete candidates, including the periods, with the row's own
// font and kerning. The full text stays available for the scrolling label.
template<class Measure>
std::wstring Shorten(const std::wstring& name, float width, float available, Measure measure) {
    if (name.empty() || width <= available) return name;
    std::size_t low = 0, high = name.size();
    while (low + 1 < high) {
        const auto mid = low + (high - low) / 2;
        auto cut = mid;
        while (cut > low && !CanCut(name, cut)) --cut;
        if (cut == low) {
            cut = mid;
            while (cut < high && !CanCut(name, cut)) ++cut;
            if (cut == high) break;
        }
        if (measure(name.substr(0, cut) + L"...") <= available) low = cut;
        else high = cut;
    }
    while (low && name[low - 1] == L' ') --low;
    return name.substr(0, low) + L"...";
}

struct Motion {
    std::optional<std::uint64_t> entered;

    // Hold both ends so quick navigation doesn't cause motion and the last
    // word stays readable before repeating. Distances are in Slate units.
    std::optional<float> Offset(bool highlighted, float overflow, std::uint64_t now) {
        if (!highlighted || !(overflow > 0)) {
            entered.reset();
            return {};
        }
        if (!entered) entered = now;
        constexpr double speed = 0.075; // 75 units per second
        constexpr double start = 500, end = 1200;
        const auto elapsed = now - *entered;
        if (elapsed < start) return {};
        const auto phase = std::fmod(static_cast<double>(elapsed), start + overflow / speed + end);
        return std::clamp(static_cast<float>((phase - start) * speed), 0.0f, overflow);
    }
};

}
