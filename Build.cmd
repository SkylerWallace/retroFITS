@echo off
setlocal
cd /d "%~dp0"
set "RETROFITS_VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%RETROFITS_VSWHERE%" (
    for /f "usebackq tokens=*" %%I in (`"%RETROFITS_VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "RETROFITS_VS=%%I"
)
if not defined RETROFITS_VS (
    echo Visual Studio C++ build tools were not found.
    exit /b 1
)
call "%RETROFITS_VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist "build" mkdir "build"
rc /nologo /fo "build\retroFITS.res" "src\retroFITS.rc"
if errorlevel 1 exit /b 1
set "RETROFITS_STOCK_RESOURCE="
if /i "%~1"=="--with-local-stock-recipes" (
    rc /nologo /fo "build\StockFitRecipes.res" "private\src\StockFitRecipes.rc"
    if errorlevel 1 exit /b 1
    set "RETROFITS_STOCK_RESOURCE=StockFitRecipes.res"
)
pushd "build" || exit /b 1
rem RebirthUI, the shared equipment-row framework (third_party\RebirthUI): this copy reports library 1.3.1 (RebirthUI v1.3.1).
set "RETROFITS_RUI=..\third_party\RebirthUI"
cl /nologo /std:c++17 /EHsc /O2 /MT /W4 /wd4191 /LD ^
    /I"%RETROFITS_RUI%\include" /I"%RETROFITS_RUI%\src" /DRUI_LIB_MAJOR=1 /DRUI_LIB_MINOR=3 /DRUI_LIB_PATCH=1 ^
    ..\src\retroFITS.cpp ..\src\CustomModelImport.cpp ..\src\DresscodeCatalog.cpp ^
    ..\src\ModContainers.cpp ..\src\MeshCompatibility.cpp ..\src\OutfitEffects.cpp ..\src\ShopOwnership.cpp ^
    ..\src\AddressMap.cpp ..\src\third_party\rebirth_addr\rebirth_addr.cpp retroFITS.res %RETROFITS_STOCK_RESOURCE% ^
    "%RETROFITS_RUI%\src\rui_connect.cpp" "%RETROFITS_RUI%\src\rui_impl.cpp" "%RETROFITS_RUI%\src\rui_hooks.cpp" ^
    "%RETROFITS_RUI%\src\rui_screen.cpp" "%RETROFITS_RUI%\src\rui_left.cpp" "%RETROFITS_RUI%\src\rui_chain.cpp" ^
    "%RETROFITS_RUI%\src\rui_probe.cpp" "%RETROFITS_RUI%\src\rui_build.cpp" "%RETROFITS_RUI%\src\rui_sites.cpp" ^
    "%RETROFITS_RUI%\src\rui_page.cpp" "%RETROFITS_RUI%\src\rui_names.cpp" ^
    "%RETROFITS_RUI%\src\rui_game.cpp" "%RETROFITS_RUI%\src\rui_game_install.cpp" ^
    "%RETROFITS_RUI%\src\rui_x64.cpp" "%RETROFITS_RUI%\src\rui_resolve.cpp" "%RETROFITS_RUI%\src\rui_resolve_names.cpp" ^
    "%RETROFITS_RUI%\src\rui_layout.cpp" "%RETROFITS_RUI%\src\rui_addr.cpp" ^
    /link bcrypt.lib runtimeobject.lib user32.lib windowsapp.lib /OUT:D3DCompiler_43.dll /IMPLIB:D3DCompiler_43.lib
set "RETROFITS_RESULT=%errorlevel%"
popd
exit /b %RETROFITS_RESULT%
