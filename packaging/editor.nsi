Unicode true
ManifestDPIAware true
RequestExecutionLevel user
SetCompressor /SOLID lzma
!include "MUI2.nsh"
!include "x64.nsh"
Name "OpenBHD Mission Editor"
OutFile "OpenBHD-Editor-Setup-x64.exe"
InstallDir "$LOCALAPPDATA\Programs\OpenBHD-Editor"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenBHD-Editor"
!define MUI_ICON "editor.ico"
!define MUI_UNICON "editor.ico"
!insertmacro MUI_PAGE_LICENSE "OpenBHD-Editor\LICENSE"
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "OpenBHD Mission Editor requires 64-bit Windows." /SD IDOK
    Abort
  ${EndIf}
FunctionEnd
Section "Editor"
  SetShellVarContext current
  SetRegView 64
  !include "install.nsh"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\OpenBHD Mission Editor.lnk" "$INSTDIR\dist\OpenBHD-Editor.exe"
  WriteRegStr HKCU "${KEY}" "DisplayName" "OpenBHD Mission Editor"
  WriteRegStr HKCU "${KEY}" "DisplayVersion" "0.2.0"
  WriteRegStr HKCU "${KEY}" "Publisher" "OpenBHD"
  WriteRegStr HKCU "${KEY}" "DisplayIcon" "$INSTDIR\dist\OpenBHD-Editor.exe"
  WriteRegStr HKCU "${KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKCU "${KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${KEY}" "NoRepair" 1
SectionEnd
Section "Uninstall"
  SetShellVarContext current
  SetRegView 64
  Delete "$SMPROGRAMS\OpenBHD Mission Editor.lnk"
  !include "uninstall.nsh"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "${KEY}"
SectionEnd
