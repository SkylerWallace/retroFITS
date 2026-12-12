@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist build\outfit-tests mkdir build\outfit-tests
cl /nologo /std:c++17 /EHsc /MT /W4 /UNDEBUG /Fo:build\outfit-tests\ /Fe:build\OutfitRoster.exe tests\OutfitRoster.cpp src\DresscodeCatalog.cpp src\OutfitEffects.cpp runtimeobject.lib windowsapp.lib
if errorlevel 1 exit /b 1
build\OutfitRoster.exe
exit /b %errorlevel%
