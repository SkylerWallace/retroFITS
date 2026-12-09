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
if not defined RETROFITS_UE4SS_BUNDLE set "RETROFITS_UE4SS_BUNDLE=%~dp0build\retrofits-ue4ss.zip"
if not exist "%RETROFITS_UE4SS_BUNDLE%" (
    echo Set RETROFITS_UE4SS_BUNDLE to a compatible UE4SS runtime ZIP.
    exit /b 1
)
for %%I in ("%RETROFITS_UE4SS_BUNDLE%") do set "RETROFITS_UE4SS_BUNDLE=%%~fI"
set "RUSTFLAGS=%RUSTFLAGS% -C target-feature=+crt-static"
cargo build --release --locked --manifest-path "tools\in-game-portraits\headless\Cargo.toml" --target-dir "build\portrait-target"
if errorlevel 1 exit /b 1
rc /nologo /fo "build\retroFITS.res" "src\retroFITS.rc"
if errorlevel 1 exit /b 1
set "RETROFITS_STOCK_RESOURCE="
if /i "%~1"=="--with-local-stock-recipes" (
    rc /nologo /fo "build\StockFitRecipes.res" "private\src\StockFitRecipes.rc"
    if errorlevel 1 exit /b 1
    set "RETROFITS_STOCK_RESOURCE=StockFitRecipes.res"
)
pushd "build" || exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /MT /W4 /wd4191 /LD ^
    ..\src\retroFITS.cpp ..\src\CustomModelImport.cpp ..\src\DresscodeCatalog.cpp ^
    ..\src\ModContainers.cpp ..\src\MeshCompatibility.cpp ..\src\OutfitEffects.cpp ..\src\ShopOwnership.cpp ^
    ..\src\AddressMap.cpp ..\src\third_party\rebirth_addr\rebirth_addr.cpp retroFITS.res %RETROFITS_STOCK_RESOURCE% ^
    /link portrait-target\release\retrofits_portraits.lib bcrypt.lib runtimeobject.lib user32.lib windowsapp.lib ^
    advapi32.lib gdi32.lib kernel32.lib ntdll.lib userenv.lib ws2_32.lib dbghelp.lib ^
    /OUT:D3DCompiler_43.dll /IMPLIB:D3DCompiler_43.lib
set "RETROFITS_RESULT=%errorlevel%"
popd
exit /b %RETROFITS_RESULT%
