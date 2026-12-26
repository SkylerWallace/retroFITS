@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
set "RELINK=%~1"
if not defined RELINK set "RELINK=..\reFramework"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "ENDROOT=build\discovery-%RANDOM%-%RANDOM%\End"
set "BIN=%ENDROOT%\Binaries\Win64"
mkdir "%BIN%" || exit /b 1
mkdir "%ENDROOT%\Mods\retroFITS" || exit /b 1
copy /y "%RELINK%\build\DllOnly\D3DCompiler_43.dll" "%BIN%\" >nul || exit /b 1
copy /y "build\D3DCompiler_43.dll" "%ENDROOT%\Mods\retroFITS\" >nul || exit /b 1
type nul > "%BIN%\reFramework.portable"
cl /nologo /std:c++17 /EHsc /MT /W4 /I"%RELINK%\sdk" tests\ManagedDiscovery.cpp /Fo:"%ENDROOT%\ManagedDiscovery.obj" /Fe:"%BIN%\ManagedDiscovery.exe" || exit /b 1
echo Testing %BIN%
"%BIN%\ManagedDiscovery.exe" || exit /b 1
"%BIN%\ManagedDiscovery.exe" || exit /b 1
exit /b 0
