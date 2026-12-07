!pragma codepage 65001
Unicode true
!include "MUI2.nsh"

!ifndef PROJECT_ROOT
  !error "PROJECT_ROOT must identify the MINIDORA-BETA repository root"
!endif
!ifndef PRODUCT_VERSION
  !define PRODUCT_VERSION "0.1.0-dev.C90"
!endif
!ifndef SOURCE_COMMIT
  !define SOURCE_COMMIT "unknown"
!endif
!ifndef SOURCE_SHORT
  !define SOURCE_SHORT "unknown"
!endif

!define PRODUCT_NAME "MINIDORA C17"
!define PRODUCT_KEY "Software\MINIDORA\C17"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\MINIDORA-C17"

Name "${PRODUCT_NAME} ${PRODUCT_VERSION}"
OutFile "${PROJECT_ROOT}\c\dist\MINIDORA-C-${PRODUCT_VERSION}-${SOURCE_SHORT}-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\MINIDORA C17"
InstallDirRegKey HKCU "${PRODUCT_KEY}" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_FINISHPAGE_RUN "$INSTDIR\bin\minidora.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Start MINIDORA C17"
!define MUI_FINISHPAGE_RUN_PARAMETERS "--state $\"$LOCALAPPDATA\MINIDORA\conversation.jsonl$\""
VIProductVersion "0.1.0.90"
VIAddVersionKey "ProductName" "${PRODUCT_NAME}"
VIAddVersionKey "ProductVersion" "${PRODUCT_VERSION}"
VIAddVersionKey "FileDescription" "MINIDORA C17 installer"
VIAddVersionKey "FileVersion" "0.1.0.90"
VIAddVersionKey "LegalCopyright" "Copyright 2026 がっちむち♂"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Japanese"

Section "MINIDORA C17" SEC_MAIN
  SetOutPath "$INSTDIR\bin"
  File "${PROJECT_ROOT}\c\build\minidora.exe"

  SetOutPath "$INSTDIR\data\knowledge"
  File /r "${PROJECT_ROOT}\c\data\knowledge\*"

  SetOutPath "$INSTDIR\docs"
  File "${PROJECT_ROOT}\c\README.md"
  File "${PROJECT_ROOT}\c\NOTICE"
  File "${PROJECT_ROOT}\LICENSE"
  File "${PROJECT_ROOT}\c\docs\USER_GUIDE_EN.md"
  File "${PROJECT_ROOT}\c\docs\USER_GUIDE_JA.md"
  File "${PROJECT_ROOT}\c\dist\BUILD-INFO-${SOURCE_SHORT}.txt"
  File /oname=NSIS-COPYING.txt "${NSIS_ROOT}\COPYING"

  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  CreateDirectory "$LOCALAPPDATA\MINIDORA"
  WriteRegStr HKCU "${PRODUCT_KEY}" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "${PRODUCT_NAME} ${PRODUCT_VERSION}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${PRODUCT_VERSION}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
  CreateDirectory "$SMPROGRAMS\MINIDORA C17"
  SetOutPath "$INSTDIR\bin"
  CreateShortCut "$SMPROGRAMS\MINIDORA C17\MINIDORA.lnk" "$INSTDIR\bin\minidora.exe" '--state "$LOCALAPPDATA\MINIDORA\conversation.jsonl"'
  CreateShortCut "$SMPROGRAMS\MINIDORA C17\English Guide.lnk" "$INSTDIR\docs\USER_GUIDE_EN.md"
  CreateShortCut "$SMPROGRAMS\MINIDORA C17\Japanese Guide.lnk" "$INSTDIR\docs\USER_GUIDE_JA.md"
SectionEnd

Section "Uninstall"
  Delete "$SMPROGRAMS\MINIDORA C17\MINIDORA.lnk"
  Delete "$SMPROGRAMS\MINIDORA C17\English Guide.lnk"
  Delete "$SMPROGRAMS\MINIDORA C17\Japanese Guide.lnk"
  RMDir "$SMPROGRAMS\MINIDORA C17"
  DeleteRegKey HKCU "${UNINSTALL_KEY}"
  DeleteRegKey HKCU "${PRODUCT_KEY}"
  Delete "$INSTDIR\uninstall.exe"
  RMDir /r "$INSTDIR"
SectionEnd
