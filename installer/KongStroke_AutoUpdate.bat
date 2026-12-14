@echo off
setlocal enabledelayedexpansion
title KongStroke_Standalone - One-Click Auto Updater

:: Self-elevate to Administrator cleanly using $env: and [char]34 (zero quoting bugs)
net session >nul 2>&1
if not %errorlevel% equ 0 (
    set "SELF_BAT=%~f0"
    echo Requesting Administrator permission to update KongStroke_Standalone...
    powershell -NoProfile -ExecutionPolicy Bypass -Command "$q = [char]34; Start-Process -FilePath 'cmd.exe' -Verb RunAs -ArgumentList ('/c ' + $q + $env:SELF_BAT + $q)"
    exit /b 0
)

echo ============================================================
echo   KongStroke_Standalone - One-Click Auto Updater
echo   Downloads the latest release and installs automatically
echo ============================================================
echo.

set "FILE_ID=1F7jf4dTJz4dxEYF2WysHVl3Dq0UKx7E4"
set "WORKDIR=%TEMP%\KongStroke_AutoUpdate"
set "ZIP_PATH=%WORKDIR%\KongStroke_Standalone_Latest.zip"
set "EXT_DIR=%WORKDIR%\extracted"

if exist "%WORKDIR%" rmdir /S /Q "%WORKDIR%" >nul 2>&1
mkdir "%WORKDIR%" >nul 2>&1
mkdir "%EXT_DIR%" >nul 2>&1

echo [1/3] Downloading latest KongStroke_Standalone from Google Drive...
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ProgressPreference = 'SilentlyContinue'; [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12; $urls = @('https://drive.usercontent.google.com/download?id=' + $env:FILE_ID + '&export=download&confirm=t', 'https://drive.google.com/uc?export=download&confirm=t&id=' + $env:FILE_ID); $ok = $false; foreach ($u in $urls) { try { Invoke-WebRequest -Uri $u -OutFile $env:ZIP_PATH -UseBasicParsing -MaximumRedirection 10; if (Test-Path -LiteralPath $env:ZIP_PATH) { $fi = Get-Item -LiteralPath $env:ZIP_PATH; if ($fi.Length -gt 1000000) { $fs = [IO.File]::OpenRead($env:ZIP_PATH); $b0 = $fs.ReadByte(); $b1 = $fs.ReadByte(); $fs.Close(); if ($b0 -eq 80 -and $b1 -eq 75) { $ok = $true; break } } } } catch {} }; if (-not $ok) { exit 1 }"
if errorlevel 1 (
    echo.
    echo   [ERROR] Download failed or received an invalid ZIP file.
    echo   Please check your internet connection and try again.
    echo.
    pause
    exit /b 1
)
echo   [OK] Downloaded latest package cleanly.

echo.
echo [2/3] Extracting latest package...
powershell -NoProfile -ExecutionPolicy Bypass -Command "try { Unblock-File -LiteralPath $env:ZIP_PATH -ErrorAction SilentlyContinue } catch {}; Expand-Archive -LiteralPath $env:ZIP_PATH -DestinationPath $env:EXT_DIR -Force; Get-ChildItem -LiteralPath $env:EXT_DIR -Recurse -File | ForEach-Object { try { Unblock-File -LiteralPath $_.FullName -ErrorAction SilentlyContinue } catch {}; try { Remove-Item -LiteralPath $_.FullName -Stream Zone.Identifier -Force -ErrorAction SilentlyContinue } catch {} }"
set "INST_BAT="
if exist "%EXT_DIR%\install.bat" (
    set "INST_BAT=%EXT_DIR%\install.bat"
) else (
    for /r "%EXT_DIR%" %%I in (install.bat) do (
        if not defined INST_BAT set "INST_BAT=%%~fI"
    )
)
if not defined INST_BAT (
    echo   [ERROR] install.bat not found inside the downloaded package.
    pause
    exit /b 1
)
echo   [OK] Extracted cleanly.

echo.
echo [3/3] Running installer...
echo.
call "%INST_BAT%"
set "INST_ERR=%errorlevel%"

if exist "%WORKDIR%" rmdir /S /Q "%WORKDIR%" >nul 2>&1
exit /b %INST_ERR%
