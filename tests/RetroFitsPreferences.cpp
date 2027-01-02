// Exercise the actual INI transactions without starting the game.
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <string>
#include "FitsOptions.h"

namespace modular_outfit {
std::wstring path;
const std::wstring& SettingsPath() { return path; }
}
using outfit_effects::SortMode;
void Log(const char*) {}
#include "FrameworkPreferences.inl"
#include "third_party/reFramework/SettingsPage.h"
#include "Version.h"
int ScreenshotAction(int action) { return action != 0; }
int CacheLocation(int choice,const wchar_t*,wchar_t*,unsigned) { return choice<0 ? 0 : choice; }
int OpenCacheFolder(int choice) { return choice==1 || choice==2; }
#include "FrameworkSettings.inl"

int wmain(int argc, wchar_t** argv) {
    assert(argc==2);
    modular_outfit::path=argv[1];
    const auto path=modular_outfit::path.c_str();
    assert(GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES);
    FitsOptions defaults{}, loaded{};
    assert(!ReadFitsPreferences(nullptr));
    assert(ReadFitsPreferences(&defaults) && defaults.sort==0 && defaults.favoritesFirst==1);
    assert(GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES);
    assert(WritePrivateProfileStringW(L"Favorites",L"Cloud",L"17",path));
    assert(CommitFitsPreferences(defaults,{1,0}));
    assert(OutfitSortMode()==SortMode::Name && !FavoritesFirst());
    assert(ReadFitsPreferences(&loaded) && loaded.sort==1 && loaded.favoritesFirst==0);
    assert(!CommitFitsPreferences(defaults,defaults)); // stale snapshot
    assert(!CommitFitsPreferences(loaded,{3,0}));
    assert(SetFileAttributesW(path,FILE_ATTRIBUTE_READONLY));
    assert(!CommitFitsPreferences(loaded,defaults));
    assert(OutfitSortMode()==SortMode::Name && !FavoritesFirst());
    assert(SetFileAttributesW(path,FILE_ATTRIBUTE_NORMAL));
    assert(CommitFitsPreferences(loaded,defaults));
    assert(ReadFitsPreferences(&loaded) && !loaded.sort && loaded.favoritesFirst);
    assert(GetPrivateProfileIntW(L"Favorites",L"Cloud",0,path)==17);
    assert(!KeepLovelessOverride() && !ReadFitsFlags());
    assert(SaveFitsSettings(defaults,defaults,0,1) && KeepLovelessOverride() && ReadFitsFlags()==1);
    assert(!SaveFitsSettings(defaults,defaults,0,0));
    assert(SaveFitsSettings(defaults,defaults,1,0) && !KeepLovelessOverride());
    assert(SaveFitsSettings(defaults,defaults,0,2) && ReadFitsFlags()==2 && !KeepLovelessOverride());
    assert(!SaveFitsSettings({1,1},defaults,2,1) && ReadFitsFlags()==2);
    assert(!UnlockModdedOutfits());
    assert(!SaveFitsSettings(defaults,defaults,2,8) && ReadFitsFlags()==2);
    assert(SaveFitsSettings(defaults,defaults,2,7) && UnlockModdedOutfits() && KeepLovelessOverride());
    assert(GetPrivateProfileIntW(L"OutfitMenu",L"UnlockModdedOutfits",0,path)==1);
    assert(!SaveFitsSettings(defaults,defaults,2,0) && ReadFitsFlags()==7);
    assert(!SaveFitsSettings({1,1},defaults,7,0) && ReadFitsFlags()==7 && UnlockModdedOutfits());
    assert(SetFileAttributesW(path,FILE_ATTRIBUTE_READONLY));
    assert(!SaveFitsSettings(defaults,defaults,7,3) && UnlockModdedOutfits());
    assert(SetFileAttributesW(path,FILE_ATTRIBUTE_NORMAL));
    assert(SaveFitsSettings(defaults,defaults,7,2) && !UnlockModdedOutfits() && ReadFitsFlags()==2);
    assert(SaveFitsSettings(defaults,defaults,2,0));
    assert(GetPrivateProfileIntW(L"Favorites",L"Cloud",0,path)==17);
    const auto& page=fitsSettings::page;
    assert(page.preferences==5 && page.count==8 && !wcscmp(page.id,L"retrofits"));
    int values[5]{};
    assert(page.read(values,5) && !values[0] && values[1] && !values[4]);
    assert(page.fields[0].count==3 && !wcscmp(page.fields[0].choices[2],L"Dresscode"));
    assert(NextSort(SortMode::Rarity)==SortMode::Name && NextSort(SortMode::Name)==SortMode::Dresscode &&
           NextSort(SortMode::Dresscode)==SortMode::Rarity);
    const int dresscode[]={2,1,0,0,0};
    assert(page.save(values,dresscode,5) && OutfitSortMode()==SortMode::Dresscode);
    wchar_t sort[16]{};
    GetPrivateProfileStringW(L"OutfitMenu",L"Sort",L"",sort,ARRAYSIZE(sort),path);
    assert(!wcscmp(sort,L"Dresscode"));
    assert(ReadFitsPreferences(&loaded) && loaded.sort==2 && loaded.favoritesFirst);
    assert(!page.save(values,values,5) && page.save(dresscode,values,5));
    assert(page.fields[4].count==3 && (page.fields[4].flags & RF_PAGE_CONFIRM_NONDEFAULT));
    const int looks[]={0,1,0,0,1};
    assert(page.save(values,looks,5) && UnlockAppearances() && !UnlockModdedOutfits());
    int readback[5]{};
    assert(page.read(readback,5) && readback[4]==1);
    assert(page.save(looks,values,5) && !UnlockAppearances());
    const int changed[]={1,0,1,1,2};
    assert(page.save(values,changed,5) && UnlockModdedOutfits() && !FavoritesFirst());
    assert(!page.save(values,values,5));
    assert(page.save(changed,values,5) && !UnlockModdedOutfits() && FavoritesFirst());
    assert(page.fields[5].action(2,nullptr,nullptr,0)==1);
    wchar_t help[256]{};
    assert(page.fields[6].action(1,L"folder",help,256)==1 && *help);
    assert(page.fields[7].action(1,nullptr,nullptr,0)==0);
    puts("Paired retroFITS INI persistence, stale edit, read-only, and reset passed");
}
