@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist build mkdir build
pushd build || exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /WX /I"..\src" "..\tests\FrameworkArchives.cpp" || exit /b 1
FrameworkArchives.exe || exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /WX /I"..\src" "..\tests\RetroFitsPreferences.cpp" || exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /WX /I"..\src" "..\tests\OutfitEditor.cpp" "..\src\OutfitEffects.cpp" runtimeobject.lib windowsapp.lib || exit /b 1
OutfitEditor.exe "%CD%\outfits-%RANDOM%-%RANDOM%.txt" || exit /b 1
powershell.exe -NoProfile -File "..\tests\AccessoryCatalog.ps1" || exit /b 1
RetroFitsPreferences.exe "%CD%\preferences-%RANDOM%-%RANDOM%.ini"
exit /b %errorlevel%
