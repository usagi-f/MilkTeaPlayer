; Per-user installer: needs no administrator rights.
; makensis -DDIST=<folder with the files> -DOUT=<setup.exe> installer.nsi
Unicode true
SetCompressor /SOLID lzma
!include "MUI2.nsh"

!define NAME "Milk Tea Player"
!define VERSION "1.3.0"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\MilkTeaPlayer"

Name "${NAME}"
OutFile "${OUT}"
InstallDir "$LOCALAPPDATA\Programs\MilkTeaPlayer"
InstallDirRegKey HKCU "${UNINSTALL_KEY}" "InstallLocation"
RequestExecutionLevel user
ManifestDPIAware true
VIProductVersion "1.3.0.0"
VIAddVersionKey "ProductName" "${NAME}"
VIAddVersionKey "FileDescription" "${NAME} Setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "GPL-3.0-or-later"

!define MUI_ICON "..\res\app.ico"
!define MUI_UNICON "..\res\app.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\MilkTeaPlayer.exe"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Japanese"

; An open player keeps its files locked.
!macro CheckNotRunning un
Function ${un}checkNotRunning
  retry:
    FindWindow $0 "MilkTeaPlayer"
    StrCmp $0 0 done
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "${NAME} を終了してから「再試行」を押してください。" /SD IDCANCEL IDRETRY retry
    Abort
  done:
FunctionEnd
!macroend
!insertmacro CheckNotRunning ""
!insertmacro CheckNotRunning "un."

Section
  Call checkNotRunning
  SetOutPath "$INSTDIR"
  File "${DIST}/MilkTeaPlayer.exe"
  File "${DIST}/libmpv-2.dll"
  File "${DIST}/LICENSE.txt"
  File "${DIST}/THIRD-PARTY.txt"
  File "${DIST}/はじめに.txt"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  CreateShortcut "$SMPROGRAMS\${NAME}.lnk" "$INSTDIR\MilkTeaPlayer.exe"

  ; Lets Windows offer the player for media files; the default apps stay as they are.
  ExecWait '"$INSTDIR\MilkTeaPlayer.exe" --register'

  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "${NAME}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\MilkTeaPlayer.exe"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "EstimatedSize" 119500
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  Call un.checkNotRunning
  ExecWait '"$INSTDIR\MilkTeaPlayer.exe" --unregister'
  Delete "$INSTDIR\MilkTeaPlayer.exe"
  Delete "$INSTDIR\libmpv-2.dll"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\THIRD-PARTY.txt"
  Delete "$INSTDIR\はじめに.txt"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\${NAME}.lnk"
  Delete "$APPDATA\MilkTeaPlayer\settings.ini"
  RMDir "$APPDATA\MilkTeaPlayer"
  DeleteRegKey HKCU "${UNINSTALL_KEY}"
SectionEnd
