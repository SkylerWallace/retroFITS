#define NOMINMAX
#include "../src/CacheLocation.h"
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
    auto game = root / "End", other = root / "Other";
    fs::create_directories(game / "Binaries/Win64");
    fs::create_directories(Archives(game));
    fs::create_directories(Pictures(game));
    fs::create_directory(other);
    std::ofstream(Archives(game) / "test") << "data";
    fs::create_directories(Pictures(game) / "portraits/slot");
    std::ofstream(Pictures(game) / "portraits/slot/picture") << "image";
    Location state{game,game,{},0};
    assert(BrowseFolder(game,1)==Archives(game) && BrowseFolder(game,2)==Pictures(game));
    try { BrowseFolder(game,3); assert(false); } catch (const std::runtime_error&) {}
    state.Stage(1,other);
    assert(state.active == game && fs::exists(Archives(game) / "test"));
    state.Start();
    assert(!state.action && state.active != game && !fs::exists(Archives(game) / "test"));
    assert(fs::exists(Archives(state.active) / "test") && fs::exists(Pictures(state.active) / "portraits/slot/picture"));
    assert(!fs::exists(Pictures(game) / "portraits/slot"));
    assert(BrowseFolder(state.active,1)==Archives(other / "retroFITS-Cache"));
    state.Stage(3);
    std::ofstream(Archives(game) / "test") << "different";
    try { state.Start(); assert(false); } catch (const std::runtime_error&) {}
    assert(state.active != game && fs::exists(Archives(state.active) / "test"));
    state.Stage(0);
    state.Start();
    assert(!state.action && state.active != game);
    state.Stage(4);
    state.Start();
    assert(state.active == game && fs::exists(Archives(other / "retroFITS-Cache") / "test"));
    fs::remove_all(root);
    std::cout << "FITS cache checks passed\n";
}
