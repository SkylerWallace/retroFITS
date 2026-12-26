@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
if not exist build\D3DCompiler_43.dll (
    echo Run Build.cmd first.
    exit /b 1
)
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist build\import-tests mkdir build\import-tests
pushd build\import-tests || exit /b 1
dumpbin /nologo /imports ..\D3DCompiler_43.dll > retroFITS.imports || exit /b 1
findstr /i /c:"api-ms-win-core-winrt" /c:"RoGetActivationFactory" /c:"RoInitialize" retroFITS.imports
if errorlevel 2 exit /b 1
if not errorlevel 1 (
    echo Unexpected Windows Runtime dependency in retroFITS.
    exit /b 1
)
cl /nologo /std:c++17 /EHsc /MT /W4 /UNDEBUG ..\..\tests\NativeRegistrations.cpp /Fe:NativeRegistrations.exe || exit /b 1
NativeRegistrations.exe || exit /b 1
rem Rebirth imports D3DDisassemble by name. The modern SDK targets compiler 47.
echo LIBRARY D3DCompiler_43.dll>compiler.def
echo EXPORTS>>compiler.def
echo D3DDisassemble>>compiler.def
lib /nologo /machine:x64 /def:compiler.def /out:compiler.lib || exit /b 1
rem The SDK's current XInput import library targets a different version.
echo LIBRARY xinput1_3.dll>gamepad.def
echo EXPORTS>>gamepad.def
echo XInputGetState @2 NONAME>>gamepad.def
echo XInputSetState @3 NONAME>>gamepad.def
lib /nologo /machine:x64 /def:gamepad.def /out:gamepad.lib || exit /b 1
cl /nologo /std:c++17 /EHsc /MT /W4 /UNDEBUG ..\..\tests\RebirthImports.cpp gamepad.lib dxgi.lib d3d9.lib d3d11.lib compiler.lib d3dcompiler.lib dsound.lib winmm.lib dwmapi.lib hid.lib /Fe:Check.exe
if errorlevel 1 exit /b 1
set "result=0"
for %%D in (D3DCompiler_43 d3d9 d3d11 dxgi dsound xinput1_3 winmm hid dwmapi) do (
    if not exist %%D mkdir %%D
    copy /Y Check.exe %%D\Check.exe >nul || exit /b 1
    copy /Y ..\D3DCompiler_43.dll %%D\%%D.dll >nul || exit /b 1
    %%D\Check.exe %%D.dll || (
        echo %%D.dll failed
        set "result=1"
    )
)
popd
exit /b %result%
