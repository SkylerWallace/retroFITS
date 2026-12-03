@echo off
set "PY=C:\Program Files\Blender Foundation\Blender 5.2\5.2\python\bin\python.exe"
if not exist "%PY%" (echo Blender's Python executable was not found. & exit /b 1)
"%PY%" "%~dp0portrait_generate.py" %*
exit /b %ERRORLEVEL%
