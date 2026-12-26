// Run in the disposable End/Binaries/Win64 tree made by ManagedDiscovery.cmd.
// This checks the two actual DLLs without calling any Unreal entry points.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <reFramework.h>
#include <cstdio>
#include <filesystem>

namespace fs = std::filesystem;

int main() {
    wchar_t path[MAX_PATH]{};
    const auto count = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!count || count >= MAX_PATH) return 1;
    const auto bin = fs::path(path).parent_path();
    const auto client = bin.parent_path().parent_path() / "Mods/retroFITS/D3DCompiler_43.dll";
    if (!fs::is_regular_file(bin / "reFramework.portable") ||
        fs::exists(client.parent_path() / "reFramework.json")) return 2;
    constexpr DWORD flags = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32;
    auto host = LoadLibraryExW((bin / "D3DCompiler_43.dll").c_str(), nullptr, flags);
    if (!host) {
        std::printf("reLink load failed (%lu)\n", GetLastError());
        return 3;
    }
    const auto query = reinterpret_cast<RF_Query>(GetProcAddress(host, "RF_GetAPI"));
    const auto api = query ? query(RF_V1) : nullptr;
    RF_Value order{};
    if (!api || !api->read(L"retrofits", L"@order", &order) || order.type != RF_INT) {
        std::puts("Missing managed retroFITS order field");
        return 4;
    }
    if (GetModuleHandleW(client.c_str())) return 5;
    auto fits = LoadLibraryExW(client.c_str(), nullptr, flags);
    if (!fits || fits == host || GetModuleHandleW(client.c_str()) != fits ||
        !GetProcAddress(fits, "RF_StartDual")) {
        std::printf("Nested client load or identity check failed (%lu)\n", GetLastError());
        return 6;
    }
    std::puts("Embedded retroFITS discovery, managed order, and separate DLL loading passed");
}
