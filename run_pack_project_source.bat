@echo off
cd /d "%~dp0"

echo Running pack_project_source.ps1 ...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0pack_project_source.ps1"

echo.
echo Finished. Press any key to close...
pause > nul
