@echo off
set "BLENDER_PYTHON=C:\Program Files\Blender Foundation\Blender 5.2\5.2\python\bin\python.exe"
if exist "%BLENDER_PYTHON%" (
    "%BLENDER_PYTHON%" "%~dp0uuu_capture_batch.py" %*
    goto :done
)
where py >nul 2>nul
if not errorlevel 1 (
    py -3 "%~dp0uuu_capture_batch.py" %*
) else (
    python "%~dp0uuu_capture_batch.py" %*
)
:done
pause
