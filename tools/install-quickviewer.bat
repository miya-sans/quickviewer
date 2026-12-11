@echo off
setlocal
rem Installs the QuickViewer folder next to this file into C:\Program Files\QuickViewer.
rem Asks for administrator rights, closes QuickViewer, keeps the previous version in "QuickViewer.previous".
rem The settings (%APPDATA%\QuickViewer\quickviewer.ini) are not touched.

set "SRC=%~dp0QuickViewer"
set "DEST=%ProgramFiles%\QuickViewer"

if not exist "%SRC%\QuickViewer.exe" (
    echo There is no QuickViewer folder next to this file: "%SRC%"
    pause
    exit /b 1
)

rem Program Files needs administrator rights
net session >nul 2>&1
if errorlevel 1 (
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

rem QuickViewer is closed like with its close button, so it saves its settings and captions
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
pause
exit /b 1

:closed
if exist "%DEST%\QuickViewer.exe" (
    echo Keeping the previous version in "%DEST%.previous"
    if exist "%DEST%.previous" rmdir /s /q "%DEST%.previous"
    robocopy "%DEST%" "%DEST%.previous" /E /NFL /NDL /NJH /NJS /NP >nul
)
echo Copying to "%DEST%"
robocopy "%SRC%" "%DEST%" /E /NFL /NDL /NJH /NJS /NP
if errorlevel 8 (
    echo Copying failed.
    pause
    exit /b 1
)
echo QuickViewer is installed in "%DEST%".
pause
