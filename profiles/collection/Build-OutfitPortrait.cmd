@echo off
setlocal
if not defined PYTHON set "PYTHON=python"
"%PYTHON%" "%~dp0build_outfit_portrait.py" %*
exit /b %ERRORLEVEL%
