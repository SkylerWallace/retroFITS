#pragma once
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace fits_cache {
namespace fs = std::filesystem;

inline bool Plain(const fs::path& path, bool directory) {
    const auto attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_REPARSE_POINT) &&
           bool(attr & FILE_ATTRIBUTE_DIRECTORY) == directory;
}

inline bool Digest(std::wstring_view text, size_t length) {
    return text.size() == length && text.find_first_not_of(L"0123456789abcdef") == text.npos;
}

inline fs::path ClearMarker(const fs::path& root) { return root / L".clear-screenshots"; }

inline bool RequestClear(const fs::path& root) {
    fs::create_directories(root);
    if (!Plain(root, true)) return false;
    const auto marker = ClearMarker(root);
    HANDLE file = CreateFileW(marker.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    return CloseHandle(file) != 0;
}

// Packs are mounted until shutdown. A replacement published after the request
// (including a reused content hash) must survive cleanup on the next launch.
inline void ClearBeforeMount(const fs::path& root) {
    const auto marker = ClearMarker(root);
    if (!Plain(root, true) || !Plain(marker, false)) return;
    const auto cutoff = fs::last_write_time(marker);
    const auto pngs = root / L"native-portraits";
    if (Plain(pngs, true)) for (const auto& entry : fs::directory_iterator(pngs)) {
        const auto& file = entry.path();
        if (Plain(file, false) && file.extension() == L".png" && Digest(file.stem().wstring(), 40) &&
            entry.last_write_time() <= cutoff) fs::remove(file);
    }
    const auto packs = root / L"portraits";
    if (Plain(packs, true)) for (const auto& entry : fs::directory_iterator(packs)) {
        const auto& pack = entry.path();
        const auto name = pack.filename().wstring();
        constexpr std::wstring_view prefix = L"RetroFITSGenerated_";
        if (name.find(prefix) || !Digest(name.substr(prefix.size()), 12) || !Plain(pack, true)) continue;
        const auto ready = pack / L"ready";
        const auto content = pack / L"Content", paks = content / L"Paks", platform = paks / L"WindowsNoEditor";
        if (!Plain(ready, false) || fs::last_write_time(ready) > cutoff ||
            !Plain(content, true) || !Plain(paks, true) || !Plain(platform, true)) continue;
        for (auto ext : {L".utoc", L".ucas", L".pak"}) {
            const auto file = platform / (name + L"End-WindowsNoEditor" + ext);
            if (Plain(file, false)) fs::remove(file);
        }
        fs::remove(pack / (name + L".uplugin"));
        fs::remove(ready);
        for (const auto& dir : {platform, paks, content, pack})
            if (fs::is_empty(dir)) fs::remove(dir);
    }
    fs::remove(marker);
}
}
