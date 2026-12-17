; =============================================================================
; KongStroke_Input — Single-File Windows 10/11 NSIS Installer
; Builds cleanly on Linux (Ubuntu/Debian) via: makensis -DVERSION=x.y.z ...
; =============================================================================

Unicode True
SetCompressor /SOLID lzma
RequestExecutionLevel admin
ManifestDPIAware true

!ifndef VERSION
  !define VERSION "1.1.3"
!endif
!ifndef DISTDIR
  !define DISTDIR "../dist"
!endif
!ifndef OUTFILE
  !define OUTFILE "${DISTDIR}/KongStroke_Input_Setup_v${VERSION}.exe"
!endif

!define APP_NAME "港筆輸入法"
!define APP_ENG_NAME "KongStroke_Input"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\KongStroke_Input"

!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"

Name "${APP_NAME} (${APP_ENG_NAME}) v${VERSION}"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES64\KongStroke_Standalone"
BrandingText "港筆－香港中文筆劃輸入法 v${VERSION}"

Var NeedReboot
Var OldIdx
Var MemDir
Var FinishMsg

; Modern UI configuration
!define MUI_ABORTWARNING
!define MUI_ICON "../src/icons/kongstroke.ico"
!define MUI_UNICON "../src/icons/kongstroke.ico"

; Welcome Page
!define MUI_WELCOMEPAGE_TITLE "歡迎安裝 港筆輸入法 v${VERSION}"
!define MUI_WELCOMEPAGE_TEXT "港筆－香港中文筆劃輸入法（中英混合輸入）$\r$\n$\r$\n• 原生 Windows 10 / 11 輸入法，免裝小狼毫／Rime$\r$\n• 中英混合直打、偏旁部首模式、離線雙語英文聯想$\r$\n• 升級安裝會自動保留所有個人設定與打字記憶$\r$\n$\r$\n請按「下一步」開始安裝。"

; Finish Page
!define MUI_PAGE_CUSTOMFUNCTION_PRE FinishPagePre
!define MUI_FINISHPAGE_TITLE "港筆輸入法 v${VERSION} 安裝完成"
!define MUI_FINISHPAGE_TEXT "$FinishMsg"

; Uninstaller Welcome/Finish
!define MUI_UNCONFIRMPAGE_TEXT_TOP "即將從此電腦移除 港筆輸入法（KongStroke_Input）。$\r$\n你的個人設定備份與打字記憶（文件\KongStroke_UserData）將會完整保留。"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "TradChinese"

VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=${LANG_TRADCHINESE} "ProductName" "港筆－香港中文筆劃輸入法"
VIAddVersionKey /LANG=${LANG_TRADCHINESE} "CompanyName" "KongStroke (will99091)"
VIAddVersionKey /LANG=${LANG_TRADCHINESE} "FileDescription" "港筆輸入法 v${VERSION} 一鍵安裝程式"
VIAddVersionKey /LANG=${LANG_TRADCHINESE} "FileVersion" "${VERSION}.0"
VIAddVersionKey /LANG=${LANG_TRADCHINESE} "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=${LANG_TRADCHINESE} "LegalCopyright" "MIT License"

; Safely overwrite a file even if a DLL/EXE is currently locked in use
!macro SafeInstallFile SRCFILE DESTNAME
  IntOp $OldIdx $OldIdx + 1
  ClearErrors
  Delete "$INSTDIR\${DESTNAME}"
  ${If} ${FileExists} "$INSTDIR\${DESTNAME}"
    System::Call 'kernel32::GetTickCount()i.r0'
    Rename "$INSTDIR\${DESTNAME}" "$INSTDIR\${DESTNAME}.old.$0.$OldIdx"
    Delete /REBOOTOK "$INSTDIR\${DESTNAME}.old.$0.$OldIdx"
    StrCpy $NeedReboot "1"
    DetailPrint "舊版 ${DESTNAME} 正被使用中，已安全排程更新（建議重新登入或重開機）"
  ${EndIf}
  File "/oname=${DESTNAME}" "${SRCFILE}"
!macroend

Function .onInit
  StrCpy $NeedReboot "0"
  StrCpy $OldIdx "0"
  SetShellVarContext current
  ${If} ${RunningX64}
    SetRegView 64
    StrCpy $INSTDIR "$PROGRAMFILES64\KongStroke_Standalone"
  ${Else}
    StrCpy $INSTDIR "$PROGRAMFILES\KongStroke_Standalone"
  ${EndIf}
  StrCpy $MemDir "$DOCUMENTS\KongStroke_UserData"
FunctionEnd

Function FinishPagePre
  ${If} $NeedReboot == "1"
    StrCpy $FinishMsg "港筆輸入法 v${VERSION} 已成功升級安裝！$\r$\n$\r$\n• 按 Win + Space 選擇「中文（繁體，香港）— 港筆輸入法」$\r$\n• 按 Ctrl + Alt + K 或右鍵點擊工作列圖示開啟「港筆設定」$\r$\n• 所有個人設定與打字記憶均已完整保留$\r$\n$\r$\n【重要提示】偵測到舊版檔案正被 Chrome 或檔案總管使用，建議登出或重新開機一次以完整載入新版。"
  ${Else}
    StrCpy $FinishMsg "港筆輸入法 v${VERSION} 已安裝完成！$\r$\n$\r$\n• 按 Win + Space 選擇「中文（繁體，香港）— 港筆輸入法」即可使用$\r$\n• 輕按 Shift 切換「混／中／英」模式$\r$\n• 按 Ctrl + Alt + K 或右鍵點擊工作列圖示開啟「港筆設定」$\r$\n• 日後可於「港筆設定」按「檢查更新」一鍵升級"
  ${EndIf}
FunctionEnd

Section "Install"
  SetOutPath "$INSTDIR"

  ; Step 1: Stop running settings app and prepare directories
  DetailPrint "[1/5] 準備安裝目錄與個人記憶資料夾..."
  nsExec::ExecToLog 'taskkill /F /IM KongStroke_Settings.exe'
  Sleep 500
  CreateDirectory "$INSTDIR"
  CreateDirectory "$MemDir"
  Delete "$INSTDIR\*.old*"

  ; Step 2: Extract binaries, dictionary, icons, and helper files
  DetailPrint "[2/5] 安裝港筆輸入法 v${VERSION} 程式檔與字庫..."
  !insertmacro SafeInstallFile "${DISTDIR}/KongStrokeIME64.dll" "KongStrokeIME64.dll"
  !insertmacro SafeInstallFile "${DISTDIR}/KongStrokeIME32.dll" "KongStrokeIME32.dll"
  !insertmacro SafeInstallFile "${DISTDIR}/kongstroke.dat" "kongstroke.dat"
  !insertmacro SafeInstallFile "${DISTDIR}/KongStroke_Settings.exe" "KongStroke_Settings.exe"
  !insertmacro SafeInstallFile "${DISTDIR}/kongstroke.ico" "kongstroke.ico"
  !insertmacro SafeInstallFile "${DISTDIR}/mode_mix_dark.ico" "mode_mix_dark.ico"
  !insertmacro SafeInstallFile "${DISTDIR}/mode_mix_light.ico" "mode_mix_light.ico"
  !insertmacro SafeInstallFile "${DISTDIR}/mode_zh_dark.ico" "mode_zh_dark.ico"
  !insertmacro SafeInstallFile "${DISTDIR}/mode_zh_light.ico" "mode_zh_light.ico"
  !insertmacro SafeInstallFile "${DISTDIR}/mode_en_dark.ico" "mode_en_dark.ico"
  !insertmacro SafeInstallFile "${DISTDIR}/mode_en_light.ico" "mode_en_light.ico"
  !insertmacro SafeInstallFile "${DISTDIR}/uninstall.bat" "uninstall.bat"

  WriteUninstaller "$INSTDIR\Uninstall.exe"

  ; Step 3: Configure Windows 10/11 UWP & AppContainer permissions
  DetailPrint "[3/5] 設定 Windows 10 / 11 UWP 與 AppContainer 存取權限..."
  nsExec::ExecToLog 'icacls "$INSTDIR" /grant "*S-1-15-2-1:(OI)(CI)RX" /T /Q'
  nsExec::ExecToLog 'icacls "$INSTDIR" /grant "*S-1-15-2-2:(OI)(CI)RX" /T /Q'
  nsExec::ExecToLog 'icacls "$MemDir" /grant "*S-1-15-2-1:(OI)(CI)M" /T /Q'
  nsExec::ExecToLog 'icacls "$MemDir" /grant "*S-1-15-2-2:(OI)(CI)M" /T /Q'

  ; Step 4: Register native Windows TSF IME (64-bit + 32-bit)
  DetailPrint "[4/5] 註冊原生 Windows TSF 輸入法（64-bit + 32-bit）..."
  ${If} ${RunningX64}
    ${DisableX64FSRedirection}
    nsExec::ExecToLog '"$WINDIR\System32\regsvr32.exe" /s "$INSTDIR\KongStrokeIME64.dll"'
    ${EnableX64FSRedirection}
    nsExec::ExecToLog '"$WINDIR\SysWOW64\regsvr32.exe" /s "$INSTDIR\KongStrokeIME32.dll"'
  ${Else}
    nsExec::ExecToLog '"$WINDIR\System32\regsvr32.exe" /s "$INSTDIR\KongStrokeIME32.dll"'
  ${EndIf}

  ; Step 5: Preserve/restore user settings, Registry ACL, shortcuts, and Add/Remove Programs entry
  DetailPrint "[5/5] 保留個人設定、建立捷徑與註冊應用程式資訊..."
  InitPluginsDir
  File "/oname=$PLUGINSDIR\setup_settings.ps1" "setup_settings.ps1"
  nsExec::ExecToLog 'powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$PLUGINSDIR\setup_settings.ps1" -AppDir "$INSTDIR" -MemDir "$MemDir" -Version "${VERSION}"'

  ; Create clean Start Menu & Desktop shortcuts
  CreateShortCut "$DESKTOP\港筆設定.lnk" "$INSTDIR\KongStroke_Settings.exe" "" "$INSTDIR\kongstroke.ico" 0
  CreateShortCut "$SMPROGRAMS\港筆設定.lnk" "$INSTDIR\KongStroke_Settings.exe" "" "$INSTDIR\kongstroke.ico" 0

  ; Register in Windows Settings -> Apps -> Installed Apps
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "${APP_NAME} (${APP_ENG_NAME})"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "KongStroke (will99091)"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\kongstroke.ico"
  WriteRegStr HKLM "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegStr HKLM "${UNINST_KEY}" "URLInfoAbout" "https://github.com/will99091/KongStroke_Input"
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "EstimatedSize" "$0"
SectionEnd

Function un.onInit
  SetShellVarContext current
  ${If} ${RunningX64}
    SetRegView 64
  ${EndIf}
FunctionEnd

Section "Uninstall"
  DetailPrint "正在關閉港筆設定視窗..."
  nsExec::ExecToLog 'taskkill /F /IM KongStroke_Settings.exe'
  Sleep 500

  DetailPrint "正在取消註冊原生 Windows TSF 輸入法..."
  ${If} ${RunningX64}
    ${DisableX64FSRedirection}
    ${If} ${FileExists} "$INSTDIR\KongStrokeIME64.dll"
      nsExec::ExecToLog '"$WINDIR\System32\regsvr32.exe" /u /s "$INSTDIR\KongStrokeIME64.dll"'
    ${EndIf}
    ${EnableX64FSRedirection}
    ${If} ${FileExists} "$INSTDIR\KongStrokeIME32.dll"
      nsExec::ExecToLog '"$WINDIR\SysWOW64\regsvr32.exe" /u /s "$INSTDIR\KongStrokeIME32.dll"'
    ${EndIf}
  ${Else}
    ${If} ${FileExists} "$INSTDIR\KongStrokeIME32.dll"
      nsExec::ExecToLog '"$WINDIR\System32\regsvr32.exe" /u /s "$INSTDIR\KongStrokeIME32.dll"'
    ${EndIf}
  ${EndIf}

  ; Clean legacy startup entries
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "KongStrokeStandaloneTray"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "KongStrokeSettingsTray"

  ; Remove shortcuts (new & legacy)
  Delete "$DESKTOP\港筆設定.lnk"
  Delete "$SMPROGRAMS\港筆設定.lnk"
  Delete "$DESKTOP\KongStroke Standalone Settings.lnk"
  Delete "$SMPROGRAMS\KongStroke Standalone Settings.lnk"

  ; Remove program files (with /REBOOTOK for any locked in-use DLLs)
  Delete /REBOOTOK "$INSTDIR\KongStrokeIME64.dll"
  Delete /REBOOTOK "$INSTDIR\KongStrokeIME32.dll"
  Delete /REBOOTOK "$INSTDIR\kongstroke.dat"
  Delete /REBOOTOK "$INSTDIR\KongStroke_Settings.exe"
  Delete /REBOOTOK "$INSTDIR\kongstroke.ico"
  Delete /REBOOTOK "$INSTDIR\mode_mix_dark.ico"
  Delete /REBOOTOK "$INSTDIR\mode_mix_light.ico"
  Delete /REBOOTOK "$INSTDIR\mode_zh_dark.ico"
  Delete /REBOOTOK "$INSTDIR\mode_zh_light.ico"
  Delete /REBOOTOK "$INSTDIR\mode_en_dark.ico"
  Delete /REBOOTOK "$INSTDIR\mode_en_light.ico"
  Delete /REBOOTOK "$INSTDIR\uninstall.bat"
  Delete /REBOOTOK "$INSTDIR\*.old*"
  Delete /REBOOTOK "$INSTDIR\Uninstall.exe"
  RMDir /REBOOTOK "$INSTDIR"

  ; Remove Add/Remove Programs registry entry
  DeleteRegKey HKLM "${UNINST_KEY}"

  DetailPrint "已移除程式檔。你的個人打字記憶（文件\KongStroke_UserData）已完整保留。"
SectionEnd
