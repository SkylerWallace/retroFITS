@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist build\weapon-tests mkdir build\weapon-tests
cl /nologo /std:c++17 /EHsc /MT /W4 /UNDEBUG /Fo:build\weapon-tests\ /Fe:build\WeaponProfiles.exe tests\WeaponProfiles.cpp src\OutfitEffects.cpp runtimeobject.lib windowsapp.lib
if errorlevel 1 exit /b 1
build\WeaponProfiles.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /MT /W4 /UNDEBUG /Fo:build\weapon-tests\ /Fe:build\WeaponData.exe tests\WeaponData.cpp
if errorlevel 1 exit /b 1
build\WeaponData.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /MT /W4 /UNDEBUG /Fo:build\weapon-tests\ /Fe:build\WeaponInventory.exe tests\WeaponInventory.cpp
if errorlevel 1 exit /b 1
build\WeaponInventory.exe
exit /b %errorlevel%
