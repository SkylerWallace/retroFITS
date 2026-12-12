@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist build\save-tests mkdir build\save-tests
cl /nologo /std:c++17 /EHsc /MT /UNDEBUG /Fo:build\save-tests\ /Fe:build\SaveState.exe tests\SaveState.cpp src\ShopOwnership.cpp bcrypt.lib
if errorlevel 1 exit /b 1
build\SaveState.exe
exit /b %errorlevel%
