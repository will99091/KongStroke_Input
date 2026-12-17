param(
    [string]$AppDir = "$env:ProgramFiles\KongStroke_Standalone",
    [string]$MemDir = (Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'KongStroke_UserData'),
    [string]$Version = "1.1.3"
)

$ErrorActionPreference = 'SilentlyContinue'

# 1. Strip Mark-of-the-Web (Zone.Identifier) from installed files
if (Test-Path -LiteralPath $AppDir) {
    Get-ChildItem -LiteralPath $AppDir -File | ForEach-Object {
        try { Unblock-File -LiteralPath $_.FullName -ErrorAction SilentlyContinue } catch {}
        try { Remove-Item -LiteralPath $_.FullName -Stream Zone.Identifier -Force -ErrorAction SilentlyContinue } catch {}
    }
}

# 2. Ensure UserData directory exists
if (-not (Test-Path -LiteralPath $MemDir)) {
    New-Item -Path $MemDir -ItemType Directory -Force | Out-Null
}

# 3. Preserve / restore HKCU settings and INI backup
$rk = 'HKCU:\Software\KongStroke_Standalone'
if (-not (Test-Path $rk)) {
    New-Item -Path $rk -Force | Out-Null
}

$iniPath = Join-Path $MemDir 'kongstroke_settings.ini'
$ini = @{}
if (Test-Path -LiteralPath $iniPath) {
    foreach ($line in (Get-Content -LiteralPath $iniPath -ErrorAction SilentlyContinue)) {
        $t = $line.Trim()
        if ($t -and -not $t.StartsWith('[') -and -not $t.StartsWith('#') -and -not $t.StartsWith(';')) {
            $idx = $t.IndexOf('=')
            if ($idx -gt 0) {
                $k = $t.Substring(0, $idx).Trim()
                $v = $t.Substring($idx + 1).Trim()
                if ($k -and $v) { $ini[$k] = $v }
            }
        }
    }
}

$defaults = [ordered]@{
    'EnableModeMixed'   = 'on'
    'EnableModeChinese' = 'on'
    'EnableModeEnglish' = 'on'
    'PunctMode'         = 'auto'
    'SelKeys'           = '12345'
    'StrokeLayout'      = 'uiojkl'
    'RadicalMode'       = 'off'
    'MemoryMode'        = 'on'
    'AssocMemoryMode'   = 'on'
    'EngTypoSuggest'    = 'on'
    'EngAutoCorrect'    = 'off'
    'EscMode'           = 'clear'
}

$cur = Get-ItemProperty -Path $rk -ErrorAction SilentlyContinue
foreach ($k in $defaults.Keys) {
    $existing = $null
    if ($cur -and ($cur.PSObject.Properties.Name -contains $k)) {
        $existing = [string]$cur.$k
    }
    if ([string]::IsNullOrWhiteSpace($existing)) {
        $val = if ($ini.ContainsKey($k)) { $ini[$k] } else { $defaults[$k] }
        Set-ItemProperty -Path $rk -Name $k -Value $val
    }
}

if (-not ($cur -and ($cur.PSObject.Properties.Name -contains 'SettingsVersion'))) {
    Set-ItemProperty -Path $rk -Name 'SettingsVersion' -Value 1 -Type DWord
}

if (-not (Test-Path -LiteralPath $iniPath)) {
    $cur2 = Get-ItemProperty -Path $rk -ErrorAction SilentlyContinue
    $lines = @('[KongStroke_Standalone]', "Version=$Version")
    foreach ($k in $defaults.Keys) {
        $v = if ($cur2 -and ($cur2.PSObject.Properties.Name -contains $k)) { [string]$cur2.$k } else { $defaults[$k] }
        $lines += ($k + '=' + $v)
    }
    Set-Content -LiteralPath $iniPath -Value $lines -Encoding UTF8
}

# 4. Grant UWP / AppContainer Registry ACL on HKCU\Software\KongStroke_Standalone
try {
    $acl = Get-Acl $rk
    foreach ($sidStr in @('S-1-15-2-1', 'S-1-15-2-2')) {
        $sid = New-Object System.Security.Principal.SecurityIdentifier($sidStr)
        $rule = New-Object System.Security.AccessControl.RegistryAccessRule(
            $sid, 'FullControl', 'ContainerInherit,ObjectInherit', 'None', 'Allow'
        )
        $acl.SetAccessRule($rule)
    }
    Set-Acl -Path $rk -AclObject $acl
} catch {}

# 5. Clean up legacy tray auto-start entries & old shortcut names
try {
    $runKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
    Remove-ItemProperty -Path $runKey -Name 'KongStrokeStandaloneTray' -ErrorAction SilentlyContinue
    Remove-ItemProperty -Path $runKey -Name 'KongStrokeSettingsTray' -ErrorAction SilentlyContinue
} catch {}

$oldRimeExe = Join-Path $env:APPDATA 'Rime\KongStroke_Settings.exe'
if (Test-Path -LiteralPath $oldRimeExe) {
    Remove-Item -LiteralPath $oldRimeExe -Force -ErrorAction SilentlyContinue
}

$desk = [Environment]::GetFolderPath('Desktop')
$prog = [Environment]::GetFolderPath('Programs')
foreach ($oldLnk in @(
    (Join-Path $desk 'KongStroke Standalone Settings.lnk'),
    (Join-Path $prog 'KongStroke Standalone Settings.lnk')
)) {
    if (Test-Path -LiteralPath $oldLnk) {
        Remove-Item -LiteralPath $oldLnk -Force -ErrorAction SilentlyContinue
    }
}
