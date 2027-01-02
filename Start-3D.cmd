@echo off
setlocal
cd /d "%~dp0Local" || exit /b 1
set "LINDBERGH_STEREO=1"
rem Strength is in Pit stop, under 3D, camera and Photo Mode.
start "" "win64\OutRun-Launcher.exe"
