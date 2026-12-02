Unicode true
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "x64.nsh"
Name "Levoria"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\Programs\Levoria"
InstallDirRegKey HKCU "Software\Levoria" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ICON "${ICON}"
!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${STAGE}\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\levoria.exe"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "Levoria requires 64-bit Windows."
    Abort
  ${EndIf}
FunctionEnd
!macro EnsureLauncherStopped Prefix
Function ${Prefix}EnsureLauncherStopped
  IfFileExists "$INSTDIR\levoria.exe" 0 done
  System::Call 'kernel32::CreateFileW(w "$INSTDIR\levoria.exe", i 0x40000000, i 0, p 0, i 3, i 0, p 0) p .r0'
  ${If} $0 == -1
    MessageBox MB_ICONEXCLAMATION|MB_OK "Close Levoria before continuing. If it is already closed, check that you have permission to change the installation folder." /SD IDOK
    SetErrorLevel 2
    Abort
  ${EndIf}
  System::Call 'kernel32::CloseHandle(p r0)'
done:
FunctionEnd
!macroend
!insertmacro EnsureLauncherStopped ""
!insertmacro EnsureLauncherStopped "un."
Section "Levoria" SEC_MAIN
  Call EnsureLauncherStopped
  SetShellVarContext current
  SetOutPath "$INSTDIR"
  File /r "${STAGE}\*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "Software\Levoria" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Levoria" "DisplayName" "Levoria"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Levoria" "DisplayVersion" "2.0.0"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Levoria" "DisplayIcon" "$INSTDIR\levoria.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Levoria" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Levoria" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Levoria" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Levoria" "NoRepair" 1
  CreateShortcut "$SMPROGRAMS\Levoria.lnk" "$INSTDIR\levoria.exe"
  CreateShortcut "$DESKTOP\Levoria.lnk" "$INSTDIR\levoria.exe"
SectionEnd
Section "Uninstall"
  Call un.EnsureLauncherStopped
  SetShellVarContext current
  ; Delete only files shipped by this build. Never recursively delete the install
  ; folder: a user may have put worlds or a portable profile alongside the app.
  !include "${STAGE}\uninstall-files.nsh"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Levoria.lnk"
  Delete "$DESKTOP\Levoria.lnk"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Levoria"
  DeleteRegKey HKCU "Software\Levoria"
SectionEnd
