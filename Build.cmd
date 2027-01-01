@echo off
setlocal DisableDelayedExpansion
cd /d "%~dp0" || exit /b 1
"%SystemRoot%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /noconfig /nologo /target:winexe /platform:x64 /optimize+ /codepage:65001 /out:SetupHost.exe /r:System.dll /r:System.Core.dll /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.IO.Compression.dll /r:System.Runtime.Serialization.dll /r:System.Xml.dll src\Kit.cs src\Setup.cs src\Updates.cs
if errorlevel 1 exit /b 1
if not defined SDX_GCC set "SDX_GCC=gcc.exe"
for %%G in ("%SDX_GCC%") do if exist "%%~fG" set "PATH=%%~dpG;%PATH%"
"%SDX_GCC%" -m64 -Os -s -municode -mwindows -static-libgcc src\entry.c -o Start.exe -lole32 -luuid
if errorlevel 1 (
  echo Set SDX_GCC to your MinGW-w64 x64 gcc.exe and run Build.cmd again.
  exit /b 1
)
echo Built Start.exe and SetupHost.exe. Open Start.exe to choose your own files.
