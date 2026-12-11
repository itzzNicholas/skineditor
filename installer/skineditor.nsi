; SkinEditor installer. Build with:  makensis -DVERSION=1.1.0 -DEXE=path\to\SkinEditor.exe installer/skineditor.nsi
; Per-user install (no administrator rights needed).
Unicode true
!ifndef VERSION
  !define VERSION "0.0.0"
!endif
!ifndef EXE
  !define EXE "..\build-win\SkinEditor.exe"
!endif

!define APPNAME "SkinEditor"
!define UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\SkinEditor"

Name "${APPNAME}"
OutFile "SkinEditor-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\SkinEditor"
InstallDirRegKey HKCU "Software\SkinEditor" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
BrandingText "SkinEditor ${VERSION} - free and open source"

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "SkinEditor"
VIAddVersionKey "FileDescription" "SkinEditor installer"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "AGPL-3.0"

!include "MUI2.nsh"
!define MUI_ICON "..\assets\icon.ico"
!define MUI_UNICON "..\assets\icon.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\SkinEditor.exe"
!define MUI_FINISHPAGE_RUN_TEXT "$(RUNAPP)"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Italian"

LangString RUNAPP ${LANG_ENGLISH} "Start SkinEditor now"
LangString RUNAPP ${LANG_ITALIAN} "Avvia SkinEditor ora"
LangString DESKICON ${LANG_ENGLISH} "Desktop shortcut"
LangString DESKICON ${LANG_ITALIAN} "Collegamento sul desktop"

Section "SkinEditor" SecMain
  SectionIn RO
  SetOutPath "$INSTDIR"
  File "/oname=SkinEditor.exe" "${EXE}"
  File "..\LICENSE"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  CreateDirectory "$SMPROGRAMS\SkinEditor"
  CreateShortcut "$SMPROGRAMS\SkinEditor\SkinEditor.lnk" "$INSTDIR\SkinEditor.exe"
  CreateShortcut "$SMPROGRAMS\SkinEditor\Uninstall SkinEditor.lnk" "$INSTDIR\Uninstall.exe"

  ; .skineditor files open with SkinEditor
  WriteRegStr HKCU "Software\Classes\.skineditor" "" "SkinEditor.Project"
  WriteRegStr HKCU "Software\Classes\SkinEditor.Project" "" "SkinEditor project"
  WriteRegStr HKCU "Software\Classes\SkinEditor.Project\DefaultIcon" "" "$INSTDIR\SkinEditor.exe,0"
  WriteRegStr HKCU "Software\Classes\SkinEditor.Project\shell\open\command" "" '"$INSTDIR\SkinEditor.exe" "%1"'

  WriteRegStr HKCU "Software\SkinEditor" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayName" "SkinEditor"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTKEY}" "Publisher" "SkinEditor"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayIcon" "$INSTDIR\SkinEditor.exe"
  WriteRegStr HKCU "${UNINSTKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoRepair" 1
SectionEnd

Section "$(DESKICON)" SecDesktop
  CreateShortcut "$DESKTOP\SkinEditor.lnk" "$INSTDIR\SkinEditor.exe"
SectionEnd

Section "Uninstall"
  Delete "$INSTDIR\SkinEditor.exe"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\SkinEditor\SkinEditor.lnk"
  Delete "$SMPROGRAMS\SkinEditor\Uninstall SkinEditor.lnk"
  RMDir "$SMPROGRAMS\SkinEditor"
  Delete "$DESKTOP\SkinEditor.lnk"
  DeleteRegKey HKCU "Software\Classes\.skineditor"
  DeleteRegKey HKCU "Software\Classes\SkinEditor.Project"
  DeleteRegKey HKCU "Software\SkinEditor"
  DeleteRegKey HKCU "${UNINSTKEY}"
  ; Your skins and settings (in %APPDATA%/%LOCALAPPDATA%\SkinEditor) are never touched.
SectionEnd
