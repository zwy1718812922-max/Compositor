Unicode true
!include "MUI2.nsh"
!include "FileFunc.nsh"
!ifndef VERSION
 !error "Use package.py to provide the frozen version and payload."
!endif
Name "Prism Photo Studio"
OutFile "${SETUP_PATH}"
InstallDir "$LOCALAPPDATA\Programs\CompositorZH-Native"
RequestExecutionLevel user
SetCompressor /SOLID lzma
SetCompressorDictSize 16
VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=2052 "ProductName" "Prism Photo Studio"
VIAddVersionKey /LANG=2052 "FileDescription" "Prism Photo Studio 安装器"
VIAddVersionKey /LANG=2052 "FileVersion" "${VERSION}.0"
VIAddVersionKey /LANG=2052 "LegalCopyright" "Compositor contributors"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TEXT "安装独立 C++/Qt 编辑器。$\r$\n$\r$\n默认使用独立的原生版程序目录，不覆盖旧版程序。项目与用户配置保留在程序目录之外。"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${PAYLOAD_DIR}\LICENSE.txt"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SimpChinese"

Function .onInit
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/WAITPID=" $1
  IfErrors no_wait
  IntOp $1 $1 + 0
  StrCmp $1 0 no_wait
  System::Call 'kernel32::OpenProcess(i 0x00100000, i 0, i r1) p.r2'
  StrCmp $2 0 no_wait
  System::Call 'kernel32::WaitForSingleObject(p r2, i 30000)'
  System::Call 'kernel32::CloseHandle(p r2)'
  no_wait:
FunctionEnd

Function .onVerifyInstDir
 StrCmp $INSTDIR "$LOCALAPPDATA\Programs\CompositorZH-Lite" refused
 IfFileExists "$INSTDIR\WebView2Loader.dll" refused 0
 Return
 refused:
 MessageBox MB_ICONEXCLAMATION "请选择独立的原生版目录，保留已有旧版程序。"
 Abort
FunctionEnd

Section "Prism Photo Studio" SEC_MAIN
 SetShellVarContext current
 StrCmp $INSTDIR "$LOCALAPPDATA\Programs\CompositorZH-Lite" stop_install
 IfFileExists "$INSTDIR\WebView2Loader.dll" stop_install 0
 IfFileExists "$INSTDIR\PrismPhotoStudio.exe" 0 copy_files
 ClearErrors
 FileOpen $R2 "$INSTDIR\PrismPhotoStudio.exe" a
 IfErrors app_running
 FileClose $R2
 Goto copy_files
 app_running:
 IfSilent stop_install
 MessageBox MB_ICONEXCLAMATION "请先关闭该目录中的 Prism Photo Studio，然后重新运行安装器。"
 stop_install:
 SetErrorLevel 2
 Quit
 copy_files:
 !include "${PAYLOAD_INSTALL}"
 WriteUninstaller "$INSTDIR\卸载.exe"
 CreateDirectory "$SMPROGRAMS\Prism Photo Studio"
 CreateShortCut "$SMPROGRAMS\Prism Photo Studio\Prism Photo Studio.lnk" "$INSTDIR\PrismPhotoStudio.exe"
 CreateShortCut "$SMPROGRAMS\Prism Photo Studio\卸载.lnk" "$INSTDIR\卸载.exe"
 WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\CompositorZH-Native" "DisplayName" "Prism Photo Studio"
 WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\CompositorZH-Native" "DisplayIcon" "$INSTDIR\PrismPhotoStudio.exe"
 WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\CompositorZH-Native" "DisplayVersion" "${VERSION}"
 WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\CompositorZH-Native" "InstallLocation" "$INSTDIR"
 WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\CompositorZH-Native" "UninstallString" '$\"$INSTDIR\卸载.exe$\"'
 WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\CompositorZH-Native" "NoModify" 1
 WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\CompositorZH-Native" "NoRepair" 1
SectionEnd

Section "Uninstall"
 SetShellVarContext current
 IfFileExists "$INSTDIR\PrismPhotoStudio.exe" 0 remove_files
 ClearErrors
 FileOpen $R2 "$INSTDIR\PrismPhotoStudio.exe" a
 IfErrors uninst_running
 FileClose $R2
 Goto remove_files
 uninst_running:
 IfSilent stop_uninst
 MessageBox MB_ICONEXCLAMATION "请先关闭该目录中的 Prism Photo Studio，然后重新运行卸载程序。"
 stop_uninst:
 SetErrorLevel 2
 Quit
 remove_files:
 !include "${PAYLOAD_UNINSTALL}"
 Delete "$SMPROGRAMS\Prism Photo Studio\Prism Photo Studio.lnk"
 Delete "$SMPROGRAMS\Prism Photo Studio\卸载.lnk"
 RMDir "$SMPROGRAMS\Prism Photo Studio"
 Delete "$INSTDIR\卸载.exe"
 RMDir "$INSTDIR"
 DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\CompositorZH-Native"
SectionEnd
