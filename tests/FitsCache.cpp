#define NOMINMAX
#include "../src/FitsCache.h"
#include <cassert>
#include <iostream>

int main() {
    using namespace fits_cache;
    auto root = fs::temp_directory_path() / (L"fits-test-" + std::to_wstring(GetTickCount64()));
    assert(fs::create_directory(root));
    auto pngs = root / L"native-portraits";
    fs::create_directory(pngs);
    auto png = pngs / (std::wstring(40, L'a') + L".png");
    auto fresh = pngs / (std::wstring(40, L'b') + L".png");
    std::ofstream(png) << "old";
    std::ofstream(pngs / "custom.png") << "keep";
    std::wstring name = L"RetroFITSGenerated_abcdef123456";
    auto pack = root / "portraits" / name;
    auto data = pack / "Content/Paks/WindowsNoEditor";
    fs::create_directories(data);
    std::ofstream(pack / "ready") << "";
    std::ofstream(data / (name + L"End-WindowsNoEditor.ucas")) << "old";
    assert(RequestClear(root) && !RequestClear(root) && fs::exists(png));
    std::ofstream(fresh) << "new";
    fs::last_write_time(fresh, fs::last_write_time(ClearMarker(root)) + std::chrono::seconds(5));
    ClearBeforeMount(root);
    assert(!fs::exists(pack) && !fs::exists(png) && !fs::exists(ClearMarker(root)));
    assert(fs::exists(fresh) && fs::exists(pngs / "custom.png"));
    fs::remove_all(root);
    std::cout << "FITS cache checks passed\n";
}
