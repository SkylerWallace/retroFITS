@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist build\cache-tests mkdir build\cache-tests
cl /nologo /std:c++17 /EHsc /MT /W4 /UNDEBUG /Fo:build\cache-tests\ /Fe:build\OutfitCache.exe tests\OutfitCacheTests.cpp src\OutfitCache.cpp src\CacheMaintenance.cpp src\Startup.cpp src\ModContainers.cpp src\MeshCompatibility.cpp bcrypt.lib user32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /MT /W4 /UNDEBUG /Fo:build\cache-tests\ /Fe:build\FitsCache.exe tests\FitsCache.cpp
if errorlevel 1 exit /b 1
build\FitsCache.exe || exit /b 1
build\OutfitCache.exe %*
exit /b %errorlevel%
