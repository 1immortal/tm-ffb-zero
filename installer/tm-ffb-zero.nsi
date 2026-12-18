; TM FFB ZERO - Windows Installer (NSIS, Modern UI 2)
; Per-user install (no UAC) into $LOCALAPPDATA\Programs\TM FFB ZERO
; Unofficial community tool - not affiliated with Thrustmaster (Guillemot Corporation).

Unicode true
!include "MUI2.nsh"
!include "Sections.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"

!ifndef APP_VERSION
  !define APP_VERSION "2.2.0"
!endif

!define APP_NAME "TM FFB ZERO"
!define APP_EXE "TM-FFB-Zero.exe"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\TM-FFB-Zero"
!define RUN_KEY "Software\Microsoft\Windows\CurrentVersion\Run"

Name "${APP_NAME} ${APP_VERSION}"
OutFile "..\..\TM-FFB-Zero-v${APP_VERSION}-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\TM FFB ZERO"
RequestExecutionLevel user
SetCompressor /SOLID lzma
BrandingText "TM FFB ZERO - Unofficial community tool (not affiliated with Thrustmaster)"

!define MUI_ICON "..\assets\icon.ico"
!define MUI_UNICON "..\assets\icon.ico"
!define MUI_ABORTWARNING

!define MUI_WELCOMEPAGE_TITLE "Welcome to ${APP_NAME} ${APP_VERSION} Setup"
!define MUI_WELCOMEPAGE_TEXT "This will install ${APP_NAME}, an unofficial Force Feedback killswitch for Thrustmaster wheels, for your Windows user account.$\r$\n$\r$\nNo administrator rights are required. Existing settings and game presets (tm-ffb-zero.ini) are kept when upgrading.$\r$\n$\r$\nUNOFFICIAL COMMUNITY TOOL - Not affiliated with, endorsed by, or connected to Thrustmaster (Guillemot Corporation)."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "Launch TM FFB ZERO"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Section "!Core application (required)" SecCore
  SectionIn RO
  nsExec::ExecToLog 'taskkill /IM ${APP_EXE} /F'
  SetOutPath "$INSTDIR"
  File "..\TM-FFB-Zero.exe"
  File "..\README.md"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  CreateDirectory "$SMPROGRAMS\TM FFB ZERO"
  CreateShortcut "$SMPROGRAMS\TM FFB ZERO\TM FFB ZERO.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
  CreateShortcut "$SMPROGRAMS\TM FFB ZERO\Uninstall TM FFB ZERO.lnk" "$INSTDIR\Uninstall.exe"

  WriteRegStr HKCU "${UNINST_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKCU "${UNINST_KEY}" "Publisher" "1immortal (Unofficial Community Tool)"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\${APP_EXE},0"
  WriteRegStr HKCU "${UNINST_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegStr HKCU "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINST_KEY}" "URLInfoAbout" "https://github.com/1immortal/tm-ffb-zero"
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  WriteRegDWORD HKCU "${UNINST_KEY}" "EstimatedSize" "$0"
SectionEnd

Section "Desktop shortcut" SecDesktop
  CreateShortcut "$DESKTOP\TM FFB ZERO.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
SectionEnd

Section /o "Start with Windows (minimized to tray)" SecStartup
  WriteRegStr HKCU "${RUN_KEY}" "TM FFB ZERO" '"$INSTDIR\${APP_EXE}" --minimized'
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecCore} "TM FFB ZERO application and README (required)."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "Create a TM FFB ZERO shortcut on your desktop."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecStartup} "Launch TM FFB ZERO minimized to the system tray when you sign in to Windows."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  nsExec::ExecToLog 'taskkill /IM ${APP_EXE} /F'
  Delete "$INSTDIR\${APP_EXE}"
  Delete "$INSTDIR\README.md"
  Delete "$INSTDIR\Uninstall.exe"
  Delete "$DESKTOP\TM FFB ZERO.lnk"
  Delete "$SMPROGRAMS\TM FFB ZERO\TM FFB ZERO.lnk"
  Delete "$SMPROGRAMS\TM FFB ZERO\Uninstall TM FFB ZERO.lnk"
  RMDir "$SMPROGRAMS\TM FFB ZERO"
  DeleteRegKey HKCU "${UNINST_KEY}"
  DeleteRegValue HKCU "${RUN_KEY}" "TM FFB ZERO"

  ; Keep settings/presets by default; ask only in interactive uninstalls.
  IfSilent keep_ini
  IfFileExists "$INSTDIR\tm-ffb-zero.ini" 0 keep_ini
  MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "Also remove your saved TM FFB ZERO settings and game presets (tm-ffb-zero.ini)?" IDNO keep_ini
  Delete "$INSTDIR\tm-ffb-zero.ini"
  keep_ini:
  RMDir "$INSTDIR"
SectionEnd
