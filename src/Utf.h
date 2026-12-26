#pragma once
#include <windows.h>
#include <stdexcept>
#include <string>
#include <string_view>

namespace utf {
inline std::string Bytes(std::wstring_view text) {
    if (text.empty()) return {};
    if (text.size() > INT_MAX) throw std::length_error("UTF-16 input too long");
    const int size = static_cast<int>(text.size());
    const int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), size, nullptr, 0, nullptr, nullptr);
    std::string bytes(count, '\0');
    if (!count || WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), size, bytes.data(), count, nullptr, nullptr) != count)
        throw std::runtime_error("invalid UTF-16");
    return bytes;
}

inline std::wstring Wide(std::string_view bytes) {
    if (bytes.empty()) return {};
    if (bytes.size() > INT_MAX) throw std::length_error("UTF-8 input too long");
    const int size = static_cast<int>(bytes.size());
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), size, nullptr, 0);
    std::wstring text(count, L'\0');
    if (!count || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), size, text.data(), count) != count)
        throw std::runtime_error("invalid UTF-8");
    return text;
}
}
