@echo off
cd /d "%~dp0"

echo Running clean_clone.ps1 ...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0clean_clone.ps1"

echo.
echo Finished. Press any key to close...
pause > nul