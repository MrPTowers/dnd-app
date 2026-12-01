; NSIS installer for DnD Toolbox.
; Build (from the repo root, after installing the Windows build into <stage>):
;   makensis -DVERSION=0.1.0 -DSTAGE=<stage> -DOUTFILE=<installer.exe> packaging/windows/installer.nsi
Unicode true
!include "MUI2.nsh"

!ifndef VERSION
  !define VERSION "0.0.0"
!endif
!ifndef STAGE
  !error "Pass -DSTAGE=<folder containing DND-App.exe and assets>"
!endif
!ifndef OUTFILE
  !define OUTFILE "DnD-Toolbox-${VERSION}-setup.exe"
!endif

Name "DnD Toolbox ${VERSION}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\DnD Toolbox"
InstallDirRegKey HKCU "Software\DnD Toolbox" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma

!define MUI_ICON "${__FILEDIR__}\..\icons\dnd-toolbox.ico"
!define MUI_UNICON "${__FILEDIR__}\..\icons\dnd-toolbox.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\DND-App.exe"

!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Section "Install"
  SetOutPath "$INSTDIR"
  File /r "${STAGE}\*.*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateDirectory "$SMPROGRAMS\DnD Toolbox"
  CreateShortcut "$SMPROGRAMS\DnD Toolbox\DnD Toolbox.lnk" "$INSTDIR\DND-App.exe"
  CreateShortcut "$SMPROGRAMS\DnD Toolbox\Uninstall DnD Toolbox.lnk" "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "Software\DnD Toolbox" "InstallDir" "$INSTDIR"
  ; Apps & features entry (per-user install, no admin rights needed)
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DnD Toolbox" "DisplayName" "DnD Toolbox"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DnD Toolbox" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DnD Toolbox" "DisplayIcon" "$INSTDIR\DND-App.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DnD Toolbox" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DnD Toolbox" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DnD Toolbox" "NoRepair" 1
SectionEnd

Section "Uninstall"
  ; Settings, spell lists and logs in %APPDATA%\dnd-app are kept.
  RMDir /r "$INSTDIR\assets"
  Delete "$INSTDIR\DND-App.exe"
  Delete "$INSTDIR\README.md"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  RMDir /r "$SMPROGRAMS\DnD Toolbox"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DnD Toolbox"
  DeleteRegKey HKCU "Software\DnD Toolbox"
SectionEnd
