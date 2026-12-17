@echo off
setlocal enabledelayedexpansion
title KongStroke_Standalone v1.1.3 - One-Click Installer

:: Self-elevate to Administrator cleanly using $env: and [char]34 (zero quoting bugs)
net session >nul 2>&1
if not %errorlevel% equ 0 (
    set "SELF_BAT=%~f0"
    echo Requesting Administrator permission to install KongStroke_Standalone v1.1.3...
    powershell -NoProfile -ExecutionPolicy Bypass -Command "$q = [char]34; Start-Process -FilePath 'cmd.exe' -Verb RunAs -ArgumentList ('/c ' + $q + $env:SELF_BAT + $q)"
    exit /b 0
)

echo ============================================================
echo   KongStroke_Standalone v1.1.3 - Native Windows 11 TSF IME
echo   100%% Standalone - Zero Rime / Zero Weasel Required
echo ============================================================
echo.

set "SRC=%~dp0"
set "APPDIR=%ProgramFiles%\KongStroke_Standalone"
set "MEMDIR=%USERPROFILE%\Documents\KongStroke_UserData"

:: Step 1: Stop any running KongStroke_Settings instance
echo [Step 1/5] Preparing install folder...
taskkill /F /IM KongStroke_Settings.exe >nul 2>&1
ping -n 2 127.0.0.1 >nul
if not exist "%APPDIR%" mkdir "%APPDIR%"
if not exist "%MEMDIR%" mkdir "%MEMDIR%"
del /F /Q "%APPDIR%\*.old*" >nul 2>&1
echo   [OK] Target folder: "%APPDIR%"
echo   [OK] Memory folder: "%MEMDIR%"

:: Step 2: Copy standalone binaries and dictionary (with safe unique .old rename if DLL is locked in use)
echo.
echo [Step 2/5] Installing KongStroke_Standalone v1.1.3 files...
set "COPY_ERR=0"
set "NEED_REBOOT=0"
for %%F in (KongStrokeIME64.dll KongStrokeIME32.dll kongstroke.dat kongstroke.ico mode_mix_dark.ico mode_mix_light.ico mode_zh_dark.ico mode_en_dark.ico mode_zh_light.ico mode_en_light.ico KongStroke_Settings.exe uninstall.bat) do (
    if exist "%SRC%%%F" (
        copy /Y "%SRC%%%F" "%APPDIR%\%%F" >nul 2>&1
        if errorlevel 1 (
            move /Y "%APPDIR%\%%F" "%APPDIR%\%%F.old.!RANDOM!" >nul 2>&1
            copy /Y "%SRC%%%F" "%APPDIR%\%%F" >nul 2>&1
            if errorlevel 1 (
                echo   [ERROR] Failed to copy %%F - close open apps and try again
                set "COPY_ERR=1"
            ) else (
                echo   [OK] %%F [updated in-place - sign out or reboot to reload]
                set "NEED_REBOOT=1"
            )
        ) else (
            echo   [OK] %%F
        )
    ) else (
        echo   [MISSING] %%F
        set "COPY_ERR=1"
    )
)

if "%COPY_ERR%"=="1" (
    echo.
    echo Please extract the ENTIRE ZIP first and run install.bat again.
    pause
    exit /b 1
)

:: Strip Mark-of-the-Web (Zone.Identifier) so Windows never pops up Security Warning on launch
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-ChildItem -LiteralPath $env:APPDIR -File | ForEach-Object { try { Unblock-File -LiteralPath $_.FullName -ErrorAction SilentlyContinue } catch {}; try { Remove-Item -LiteralPath $_.FullName -Stream Zone.Identifier -Force -ErrorAction SilentlyContinue } catch {} }" >nul 2>&1
echo   [OK] Unblocked installed files [no Windows Security Warning popup]

:: Step 3: Grant UWP / AppContainer permissions on Program Files, UserData, and HKCU Registry
echo.
echo [Step 3/5] Configuring Windows 10/11 UWP and AppContainer permissions...
icacls "%APPDIR%" /grant "*S-1-15-2-1:(OI)(CI)RX" /T /Q >nul 2>&1
icacls "%APPDIR%" /grant "*S-1-15-2-2:(OI)(CI)RX" /T /Q >nul 2>&1
icacls "%MEMDIR%" /grant "*S-1-15-2-1:(OI)(CI)M" /T /Q >nul 2>&1
icacls "%MEMDIR%" /grant "*S-1-15-2-2:(OI)(CI)M" /T /Q >nul 2>&1
echo   [OK] Granted ALL APPLICATION PACKAGES access to Program Files and UserData

:: Step 4: Register native Windows TSF IME (64-bit + 32-bit)
echo.
echo [Step 4/5] Registering native Windows TSF IME [64-bit + 32-bit]...
if exist "%SystemRoot%\System32\regsvr32.exe" (
    "%SystemRoot%\System32\regsvr32.exe" /s "%APPDIR%\KongStrokeIME64.dll"
    if errorlevel 1 (
        echo   [WARN] 64-bit TSF registration returned an error
    ) else (
        echo   [OK] Registered 64-bit TSF IME: KongStrokeIME64.dll
    )
)
if exist "%SystemRoot%\SysWOW64\regsvr32.exe" (
    "%SystemRoot%\SysWOW64\regsvr32.exe" /s "%APPDIR%\KongStrokeIME32.dll"
    if errorlevel 1 (
        echo   [WARN] 32-bit TSF registration returned an error
    ) else (
        echo   [OK] Registered 32-bit TSF IME: KongStrokeIME32.dll
    )
)

:: Step 5: Shortcuts, preserve/restore HKCU settings + INI backup + AppContainer ACL, remove legacy tray auto-start
echo.
echo [Step 5/5] Setting up shortcuts and preserving user settings...
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ws = New-Object -ComObject WScript.Shell; $exe = Join-Path $env:APPDIR 'KongStroke_Settings.exe'; $ico = (Join-Path $env:APPDIR 'kongstroke.ico') + ',0'; $desk = [Environment]::GetFolderPath('Desktop'); $prog = [Environment]::GetFolderPath('Programs'); foreach ($p in @((Join-Path $desk 'KongStroke Standalone Settings.lnk'), (Join-Path $prog 'KongStroke Standalone Settings.lnk'))) { $lnk = $ws.CreateShortcut($p); $lnk.TargetPath = $exe; $lnk.IconLocation = $ico; $lnk.WorkingDirectory = $env:APPDIR; $lnk.Save() }; $rk = 'HKCU:\Software\KongStroke_Standalone'; if (-not (Test-Path $rk)) { New-Item -Path $rk -Force | Out-Null }; $iniPath = Join-Path $env:MEMDIR 'kongstroke_settings.ini'; $ini = @{}; if (Test-Path -LiteralPath $iniPath) { foreach ($line in (Get-Content -LiteralPath $iniPath -ErrorAction SilentlyContinue)) { $t = $line.Trim(); if ($t -and -not $t.StartsWith('[') -and -not $t.StartsWith('#') -and -not $t.StartsWith(';')) { $idx = $t.IndexOf('='); if ($idx -gt 0) { $k = $t.Substring(0, $idx).Trim(); $v = $t.Substring($idx + 1).Trim(); if ($k -and $v) { $ini[$k] = $v } } } } }; $defaults = [ordered]@{ 'EnableModeMixed'='on'; 'EnableModeChinese'='on'; 'EnableModeEnglish'='on'; 'PunctMode'='auto'; 'SelKeys'='12345'; 'StrokeLayout'='uiojkl'; 'RadicalMode'='off'; 'MemoryMode'='on'; 'AssocMemoryMode'='on'; 'EngTypoSuggest'='on'; 'EngAutoCorrect'='off'; 'EscMode'='clear' }; $cur = Get-ItemProperty -Path $rk -ErrorAction SilentlyContinue; foreach ($k in $defaults.Keys) { $existing = $null; if ($cur -and ($cur.PSObject.Properties.Name -contains $k)) { $existing = [string]$cur.$k }; if ([string]::IsNullOrWhiteSpace($existing)) { $val = if ($ini.ContainsKey($k)) { $ini[$k] } else { $defaults[$k] }; Set-ItemProperty -Path $rk -Name $k -Value $val } }; if (-not ($cur -and ($cur.PSObject.Properties.Name -contains 'SettingsVersion'))) { Set-ItemProperty -Path $rk -Name 'SettingsVersion' -Value 1 -Type DWord }; if (-not (Test-Path -LiteralPath $iniPath)) { $cur2 = Get-ItemProperty -Path $rk -ErrorAction SilentlyContinue; $lines = @('[KongStroke_Standalone]', 'Version=1.1.3'); foreach ($k in $defaults.Keys) { $v = if ($cur2 -and ($cur2.PSObject.Properties.Name -contains $k)) { [string]$cur2.$k } else { $defaults[$k] }; $lines += ($k + '=' + $v) }; Set-Content -LiteralPath $iniPath -Value $lines -Encoding UTF8 }; try { $acl = Get-Acl $rk; foreach ($sidStr in @('S-1-15-2-1','S-1-15-2-2')) { $sid = New-Object System.Security.Principal.SecurityIdentifier($sidStr); $rule = New-Object System.Security.AccessControl.RegistryAccessRule($sid, 'FullControl', 'ContainerInherit,ObjectInherit', 'None', 'Allow'); $acl.SetAccessRule($rule) }; Set-Acl -Path $rk -AclObject $acl } catch {}" >nul 2>&1
echo   [OK] Preserved existing user settings and typing memory

:: Remove legacy background tray startup entries (Standalone + old Rime version)
reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Run" /v "KongStrokeStandaloneTray" /f >nul 2>&1
reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Run" /v "KongStrokeSettingsTray" /f >nul 2>&1
if exist "%APPDATA%\Rime\KongStroke_Settings.exe" del /F /Q "%APPDATA%\Rime\KongStroke_Settings.exe" >nul 2>&1
echo   [OK] Cleaned up legacy startup tray entries [no duplicate tray icon]

echo.
echo ============================================================
echo   [DONE] KongStroke_Standalone v1.1.3 installed successfully
echo.
echo   - Native Windows 11 Light/Dark Theme + Per-Monitor DPI Scaling
echo   - Press Win+Space to select KongStroke [Chinese HK]
echo   - Press Shift to cycle mode: Mixed / Chinese-Only / English-Only
echo   - iPhone-like English QuickType bar [English mode] + Spacebar outputs space only
echo   - Taskbar indicator follows Light/Dark mode [Left=Cycle, Right=Menu]
echo   - Press Esc anytime to clear uncommitted letters
echo   - Press Ctrl+Alt+K or Right-Click the taskbar icon for Settings
echo   - All existing settings and typing memory were preserved
echo   - IMPORTANT: Sign out or Reboot once so Chrome and File Explorer
echo     reload the updated v1.1.3 DLL cleanly
echo ============================================================
echo.
pause
endlocal
exit /b 0
