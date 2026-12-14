@echo off
setlocal enabledelayedexpansion
title KongStroke_Standalone v1.0.10 - Uninstaller

net session >nul 2>&1
if not %errorlevel% equ 0 (
    set "SELF_BAT=%~f0"
    echo Requesting Administrator permission to uninstall KongStroke_Standalone...
    powershell -NoProfile -ExecutionPolicy Bypass -Command "$q = [char]34; Start-Process -FilePath 'cmd.exe' -Verb RunAs -ArgumentList ('/c ' + $q + $env:SELF_BAT + $q)"
    exit /b 0
)

echo ============================================================
echo   KongStroke_Standalone v1.0.10 - Uninstaller
echo   Your typing memory in Documents\KongStroke_UserData is kept
echo ============================================================
echo.

set "APPDIR=%ProgramFiles%\KongStroke_Standalone"

taskkill /F /IM KongStroke_Settings.exe >nul 2>&1
ping -n 2 127.0.0.1 >nul

if exist "%APPDIR%\KongStrokeIME64.dll" (
    "%SystemRoot%\System32\regsvr32.exe" /u /s "%APPDIR%\KongStrokeIME64.dll"
    echo   [OK] Unregistered 64-bit TSF IME
)
if exist "%APPDIR%\KongStrokeIME32.dll" (
    "%SystemRoot%\SysWOW64\regsvr32.exe" /u /s "%APPDIR%\KongStrokeIME32.dll"
    echo   [OK] Unregistered 32-bit TSF IME
)

reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Run" /v "KongStrokeStandaloneTray" /f >nul 2>&1
reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Run" /v "KongStrokeSettingsTray" /f >nul 2>&1
powershell -NoProfile -ExecutionPolicy Bypass -Command "foreach ($p in @((Join-Path ([Environment]::GetFolderPath('Desktop')) 'KongStroke Standalone Settings.lnk'), (Join-Path ([Environment]::GetFolderPath('Programs')) 'KongStroke Standalone Settings.lnk'))) { if (Test-Path $p) { Remove-Item -Force $p } }" >nul 2>&1

if exist "%APPDIR%" (
    rmdir /S /Q "%APPDIR%" >nul 2>&1
    echo   [OK] Removed program folder [any in-use DLLs clear after sign-out]
)

echo.
echo [DONE] KongStroke_Standalone uninstalled.
echo Your personal memory file in Documents\KongStroke_UserData was preserved.
echo.
pause
endlocal
exit /b 0
