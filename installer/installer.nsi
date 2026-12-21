; Steam Controller Just Works - one-click installer
; Build: makensis -DBUILD_DIR=<dir with SCJustWorks.exe, SDL3.dll, ViGEmBus_Setup.exe> installer.nsi

Unicode true
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "x64.nsh"

!ifndef BUILD_DIR
  !define BUILD_DIR "..\build"
!endif
!ifndef OUT_FILE
  !define OUT_FILE "SCJustWorks-Setup.exe"
!endif

!define APPNAME   "Steam Controller Just Works"
!define APPKEY    "SCJustWorks"
!ifndef VERSION
  !define VERSION "0.0.0"
!endif
!define UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPKEY}"
!define RUNKEY    "Software\Microsoft\Windows\CurrentVersion\Run"

Name "${APPNAME}"
OutFile "${OUT_FILE}"
; Per-user install: the app can update itself later without admin prompts.
InstallDir "$LOCALAPPDATA\Programs\${APPNAME}"
RequestExecutionLevel user
SetCompressor /SOLID lzma
BrandingText "${APPNAME} ${VERSION}"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${APPNAME}"
VIAddVersionKey "CompanyName" "mcmahaaj"
VIAddVersionKey "LegalCopyright" "Copyright (c) 2026 mcmahaaj. MIT License."
VIAddVersionKey "FileDescription" "${APPNAME} installer"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"

!define MUI_ICON "..\res\app.ico"
!define MUI_UNICON "..\res\app.ico"
!define MUI_WELCOMEPAGE_TITLE "Make your Steam Controller just work"
!define MUI_WELCOMEPAGE_TEXT "This makes your Steam Controller work like an Xbox controller in every game: Game Pass, Epic, GOG, emulators, anything.$\r$\n$\r$\nIt works over the USB cable, the wireless puck and Bluetooth. It starts by itself with Windows, so you set it up once and forget about it.$\r$\n$\r$\nIt also keeps itself up to date automatically.$\r$\n$\r$\nClick Install. Windows will ask once for permission to install the controller driver: say Yes."
!define MUI_FINISHPAGE_TITLE "Done. Your controller is ready."
!define MUI_FINISHPAGE_TEXT "Turn on your Steam Controller (press the Steam button), or plug it in. Before or after this app starts doesn't matter.$\r$\n$\r$\nA small controller icon sits next to the clock (you may need to click the ^ arrow to see it). A green dot on it means it's working. You never need to open it."
!define MUI_ABORTWARNING

!define MUI_WELCOMEFINISHPAGE_BITMAP_NOSTRETCH
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "Sorry, this needs 64-bit Windows 10 or 11."
    Abort
  ${EndIf}
  SetRegView 64
  SetShellVarContext current
FunctionEnd

Function un.onInit
  SetRegView 64
FunctionEnd

!macro StopApp
  nsExec::Exec 'taskkill /f /im SCJustWorks.exe'
  Pop $0
  Sleep 500
!macroend

Section "Install"
  SetShellVarContext current
  !insertmacro StopApp

  SetOutPath "$INSTDIR"
  File "${BUILD_DIR}\SCJustWorks.exe"
  File "${BUILD_DIR}\SDL3.dll"
  File "${BUILD_DIR}\ViGEmBus_Setup.exe"
  File "..\THIRD_PARTY_NOTICES.txt"

  ; ---- Controller driver (ViGEmBus). Lets the controller show up as an Xbox controller. ----
  ; Ask the app itself whether the driver really works (a leftover registry entry isn't enough).
  ExecWait '"$INSTDIR\SCJustWorks.exe" --check-driver' $0
  ${If} $0 != 0
    DetailPrint "Installing the controller driver (Windows will ask for permission)..."
    ; Only this step needs admin rights. It also cleans up broken old copies first.
    ExecShellWait "runas" "$INSTDIR\SCJustWorks.exe" "--install-driver" SW_HIDE
    ExecWait '"$INSTDIR\SCJustWorks.exe" --check-driver' $0
    ${If} $0 != 0
      StrCpy $R9 "restart"
      DetailPrint "Driver installed; Windows needs a restart to finish."
    ${Else}
      DetailPrint "Controller driver ready."
    ${EndIf}
  ${Else}
    DetailPrint "Controller driver already installed and working."
  ${EndIf}

  ; ---- Start with Windows (for the user running the installer) ----
  WriteRegStr HKCU "${RUNKEY}" "${APPKEY}" '"$INSTDIR\SCJustWorks.exe" --startup'

  ; ---- Start menu shortcut ----
  CreateShortcut "$SMPROGRAMS\${APPNAME}.lnk" "$INSTDIR\SCJustWorks.exe"

  Delete "$INSTDIR\*.old"
  Delete "$INSTDIR\*.new"

  ; ---- Uninstaller ----
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayName" "${APPNAME}"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTKEY}" "Publisher" "${APPNAME}"
  WriteRegStr HKCU "${UNINSTKEY}" "URLInfoAbout" "https://github.com/mcmahaaj/steam-controller-just-works"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayIcon" "$INSTDIR\SCJustWorks.exe"
  WriteRegStr HKCU "${UNINSTKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${UNINSTKEY}" "InstallLocation" "$INSTDIR"
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoRepair" 1

  ; ---- Start it now ----
  Exec '"$INSTDIR\SCJustWorks.exe" --startup'
  ${If} $R9 == "restart"
    MessageBox MB_YESNO|MB_ICONQUESTION "Almost done: Windows needs a restart to finish installing the controller driver.$\r$\n$\r$\nRestart now?" IDNO +2
      Reboot
  ${EndIf}
SectionEnd

Section "Uninstall"
  SetShellVarContext current
  !insertmacro StopApp
  DeleteRegValue HKCU "${RUNKEY}" "${APPKEY}"
  DeleteRegKey HKCU "Software\SCJustWorks"
  Delete "$SMPROGRAMS\${APPNAME}.lnk"
  Delete "$INSTDIR\SCJustWorks.exe"
  Delete "$INSTDIR\SDL3.dll"
  Delete "$INSTDIR\*.old"
  Delete "$INSTDIR\*.new"
  Delete "$INSTDIR\ViGEmBus_Setup.exe"
  Delete "$INSTDIR\THIRD_PARTY_NOTICES.txt"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "${UNINSTKEY}"
  ; ViGEmBus is left installed on purpose: other apps (DS4Windows, Steamless, etc.) use it too.
  ; It can be removed from Settings > Apps if you want.
SectionEnd
