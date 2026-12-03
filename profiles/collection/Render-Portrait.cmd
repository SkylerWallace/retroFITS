@echo off
setlocal
if not defined BLENDER set "BLENDER=C:\Program Files\Blender Foundation\Blender 5.2\blender.exe"
"%BLENDER%" --background --factory-startup --python-exit-code 1 --python "%~dp0portrait_render.py" -- %*
exit /b %ERRORLEVEL%
