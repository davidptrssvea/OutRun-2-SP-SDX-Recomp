@echo off
setlocal
cd /d "%~dp0Local" || exit /b 1
set "LINDBERGH_STEREO=1"
set "OR2_VR=1"
rem World size: bigger = you feel bigger. 1 = life size.
set "OR2_VR_SCALE=1"
rem Move your seat in metres: up, and back from the car.
set "OR2_VR_UP=0"
set "OR2_VR_BACK=0"
start "" "win64\OutRun-Launcher.exe"
