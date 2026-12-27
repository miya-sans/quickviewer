@echo off
setlocal
rem Builds QuickViewer when its source changed since the last build (tools\build-windows.ps1),
rem then installs it into C:\Program Files\QuickViewer.
rem - Administrator rights are asked only for the installation.
rem - QuickViewer is closed first like with its close button, so it saves its settings and captions,
rem   and it is started again afterwards if it was running.
rem - The previous version is kept in "C:\Program Files\QuickViewer.previous".
rem - The settings (%APPDATA%\QuickViewer\quickviewer.ini) are not touched.
rem It runs from the repository (tools) or from a copy in build\package; without a repository next to it,
rem it installs the QuickViewer folder next to it.
rem   /quiet  never waits for a key (for unattended runs; Windows still asks for administrator rights)

set "DEST=%ProgramFiles%\QuickViewer"
set "REPO="
if exist "%~dp0..\QVproject.pro" set "REPO=%~dp0.."
if exist "%~dp0..\..\QVproject.pro" set "REPO=%~dp0..\.."
if defined REPO for %%I in ("%REPO%") do set "REPO=%%~fI"
set "SRC=%~dp0QuickViewer"
if defined REPO set "SRC=%REPO%\build\package\QuickViewer"

set "QUIET="
set "PAUSE=pause"
for %%A in (%*) do if /i "%%~A"=="/quiet" set "QUIET=/quiet"
if defined QUIET set "PAUSE=rem"
if /i "%~1"=="/install" goto install

if not defined REPO goto check
echo Checking the source of QuickViewer in "%REPO%"
powershell -NoProfile -ExecutionPolicy Bypass -File "%REPO%\tools\build-windows.ps1"
if errorlevel 1 (
    echo.
    echo The build failed, so QuickViewer was not installed.
    %PAUSE%
    exit /b 1
)

:check
if not exist "%SRC%\QuickViewer.exe" (
    echo There is no QuickViewer to install in "%SRC%"
    %PAUSE%
    exit /b 1
)
fc /b "%SRC%\QuickViewer.exe" "%DEST%\QuickViewer.exe" >nul 2>&1
if not errorlevel 1 fc /b "%SRC%\imageformats\qavif6.dll" "%DEST%\imageformats\qavif6.dll" >nul 2>&1
if not errorlevel 1 (
    echo This build is already installed in "%DEST%".
    %PAUSE%
    exit /b 0
)

set "RESTART="
tasklist /FI "IMAGENAME eq QuickViewer.exe" | find /I "QuickViewer.exe" >nul && set "RESTART=1"
echo Installing into "%DEST%" (Windows asks for administrator rights)
powershell -NoProfile -Command "try { $p = Start-Process -FilePath '%~f0' -ArgumentList '/install %QUIET%' -Verb RunAs -Wait -PassThru; exit $p.ExitCode } catch { exit 1 }"
if errorlevel 1 (
    echo QuickViewer was not installed.
    %PAUSE%
    exit /b 1
)
echo QuickViewer is installed in "%DEST%".
if defined RESTART start "" "%DEST%\QuickViewer.exe"
%PAUSE%
exit /b 0

:install
rem (as administrator, in its own window. It does not inherit the variables of the window that started it)
tasklist /FI "IMAGENAME eq QuickViewer.exe" | find /I "QuickViewer.exe" >nul
if not errorlevel 1 (
    echo Closing QuickViewer...
    taskkill /IM QuickViewer.exe >nul 2>&1
)
for /l %%i in (1,1,15) do (
    tasklist /FI "IMAGENAME eq QuickViewer.exe" | find /I "QuickViewer.exe" >nul || goto closed
    timeout /t 1 /nobreak >nul
)
echo QuickViewer is still running. Close it, then run this file again.
%PAUSE%
exit /b 1

:closed
if exist "%DEST%\QuickViewer.exe" (
    echo Keeping the previous version in "%DEST%.previous"
    if exist "%DEST%.previous" rmdir /s /q "%DEST%.previous"
    robocopy "%DEST%" "%DEST%.previous" /E /R:2 /W:1 /NFL /NDL /NJH /NJS /NP >nul
)
echo Copying to "%DEST%"
robocopy "%SRC%" "%DEST%" /E /R:2 /W:1 /NFL /NDL /NJH /NJS /NP
if errorlevel 8 (
    echo Copying failed.
    %PAUSE%
    exit /b 1
)
exit /b 0
