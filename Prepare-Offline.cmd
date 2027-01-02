@echo off
setlocal
if /I "%~1"=="/list" (
  "%~dp0Start.exe" --list-tools
  if errorlevel 1 exit /b 1
  echo Open Local\Download-tools.html to download the missing archives in a browser.
  exit /b 0
)
set "mode=--download-tools"
if /I "%~1"=="/local" (
  set "mode=--local-tools"
  if not "%~2"=="" set "SDX_PACKAGE_CACHE=%~f2"
) else if not "%~1"=="" set "SDX_PACKAGE_CACHE=%~f1"
echo Preparing the SDX offline tools. No game files are needed.
"%~dp0Start.exe" %mode%
if errorlevel 1 (
  echo Could not finish. Check Local\setup.log.
  if exist "%~dp0Local\Download-tools.html" echo Open Local\Download-tools.html for manual downloads. Keep certificate checks enabled.
  pause
  exit /b 1
)
echo Verified. Copy the Offline folder beside Start.exe on the gaming PC.
pause
exit /b 0
