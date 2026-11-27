@echo off
cd /d "%~dp0"

echo Running check_scene_data.ps1 ...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0check_scene_data.ps1"

echo.
echo Finished. Press any key to close...
pause > nul
