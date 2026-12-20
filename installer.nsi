; the-damn-small-bili NSIS installer
; Runs on Windows 7 SP1+ (32/64-bit), installs per-machine into Program Files.
Unicode true
!include "MUI2.nsh"
!include "LogicLib.nsh"

!define APP_NAME "the-damn-small-bili"
!define APP_DISPLAY "the-damn-small-bili（该死的小哔哩哔）"
!define APP_VER "gui-22"
!define APP_EXE "the-damn-small-bili-win.exe"
!define APP_PUB "xiaowu152"
!define APP_URL "https://github.com/xiaowu152/the-damn-small-bili"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\the-damn-small-bili"

Name "${APP_DISPLAY}"
OutFile "the-damn-small-bili-setup-gui-22.exe"
InstallDir "$PROGRAMFILES\the-damn-small-bili"
InstallDirRegKey HKLM "Software\${APP_NAME}" "InstallDir"
RequestExecutionLevel admin
SetCompressor /SOLID lzma

Icon "app.ico"
UninstallIcon "app.ico"

VIProductVersion "0.0.22.0"
VIAddVersionKey /LANG=2052 "ProductName" "${APP_DISPLAY}"
VIAddVersionKey /LANG=2052 "FileDescription" "${APP_DISPLAY} 安装程序"
VIAddVersionKey /LANG=2052 "FileVersion" "${APP_VER}"
VIAddVersionKey /LANG=2052 "ProductVersion" "${APP_VER}"
VIAddVersionKey /LANG=2052 "CompanyName" "${APP_PUB}"
VIAddVersionKey /LANG=2052 "LegalCopyright" "${APP_PUB}"
VIAddVersionKey /LANG=1033 "ProductName" "${APP_NAME}"
VIAddVersionKey /LANG=1033 "FileDescription" "${APP_NAME} Setup"
VIAddVersionKey /LANG=1033 "FileVersion" "${APP_VER}"
VIAddVersionKey /LANG=1033 "ProductVersion" "${APP_VER}"
VIAddVersionKey /LANG=1033 "CompanyName" "${APP_PUB}"
VIAddVersionKey /LANG=1033 "LegalCopyright" "${APP_PUB}"

!define MUI_ICON "app.ico"
!define MUI_UNICON "app.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "$(RUN_APP)"
!define MUI_FINISHPAGE_LINK "$(LINK_PROJECT)"
!define MUI_FINISHPAGE_LINK_LOCATION "${APP_URL}"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "SimpChinese"
!insertmacro MUI_LANGUAGE "TradChinese"
!insertmacro MUI_LANGUAGE "English"

LangString RUN_APP ${LANG_SIMPCHINESE} "立即运行 the-damn-small-bili"
LangString RUN_APP ${LANG_TRADCHINESE} "立即執行 the-damn-small-bili"
LangString RUN_APP ${LANG_ENGLISH} "Run the-damn-small-bili now"

LangString LINK_PROJECT ${LANG_SIMPCHINESE} "项目主页（GitHub）"
LangString LINK_PROJECT ${LANG_TRADCHINESE} "專案首頁（GitHub）"
LangString LINK_PROJECT ${LANG_ENGLISH} "Project homepage (GitHub)"

LangString SHORTCUT_NAME ${LANG_SIMPCHINESE} "the-damn-small-bili"
LangString SHORTCUT_NAME ${LANG_TRADCHINESE} "the-damn-small-bili"
LangString SHORTCUT_NAME ${LANG_ENGLISH} "the-damn-small-bili"

LangString SHORTCUT_UNINST ${LANG_SIMPCHINESE} "卸载 the-damn-small-bili"
LangString SHORTCUT_UNINST ${LANG_TRADCHINESE} "解除安裝 the-damn-small-bili"
LangString SHORTCUT_UNINST ${LANG_ENGLISH} "Uninstall the-damn-small-bili"

LangString UNINST_DATA ${LANG_SIMPCHINESE} "是否同时删除配置、缓存和下载数据？$\n$\n选择“否”会保留 %APPDATA%\the-damn-small-bili 里的数据。"
LangString UNINST_DATA ${LANG_TRADCHINESE} "是否同時刪除設定、快取與下載資料？$\n$\n選擇「否」會保留 %APPDATA%\the-damn-small-bili 裡的資料。"
LangString UNINST_DATA ${LANG_ENGLISH} "Also delete settings, cache and downloads?$\n$\nChoose No to keep the data in %APPDATA%\the-damn-small-bili."

LangString EXISTING_VER ${LANG_SIMPCHINESE} "检测到已安装版本：$R0$\n将覆盖更新为 ${APP_VER}，并保留现有配置与缓存。"
LangString EXISTING_VER ${LANG_TRADCHINESE} "偵測到已安裝版本：$R0$\n將覆蓋更新為 ${APP_VER}，並保留現有設定與快取。"
LangString EXISTING_VER ${LANG_ENGLISH} "Existing installation found: $R0$\nIt will be updated to ${APP_VER}; settings and cache are kept."

Function .onInit
  ; detect old install and silently default to same directory
  ReadRegStr $R0 HKLM "${UNINST_KEY}" "DisplayVersion"
  ${If} $R0 != ""
    ReadRegStr $R1 HKLM "Software\${APP_NAME}" "InstallDir"
    ${If} $R1 != ""
      StrCpy $INSTDIR $R1
    ${EndIf}
    MessageBox MB_OK|MB_ICONINFORMATION "$(EXISTING_VER)"
  ${EndIf}
FunctionEnd

Section "the-damn-small-bili" SecMain
  SectionIn RO
  ; close a running instance so the exe is not locked
  nsExec::ExecToLog 'taskkill /F /IM ${APP_EXE}'
  SetOutPath "$INSTDIR"
  File "the-damn-small-bili-win.exe"
  File "app.ico"
  WriteUninstaller "$INSTDIR\uninstall.exe"

  SetShellVarContext all
  CreateDirectory "$SMPROGRAMS\the-damn-small-bili"
  CreateShortCut "$SMPROGRAMS\the-damn-small-bili\$(SHORTCUT_NAME).lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
  CreateShortCut "$SMPROGRAMS\the-damn-small-bili\$(SHORTCUT_UNINST).lnk" "$INSTDIR\uninstall.exe"
  CreateShortCut "$DESKTOP\$(SHORTCUT_NAME).lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0

  WriteRegStr HKLM "Software\${APP_NAME}" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "Software\${APP_NAME}" "Version" "${APP_VER}"

  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "${APP_DISPLAY}"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${APP_VER}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "${APP_PUB}"
  WriteRegStr HKLM "${UNINST_KEY}" "URLInfoAbout" "${APP_URL}"
  WriteRegStr HKLM "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\${APP_EXE},0"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKLM "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  nsExec::ExecToLog 'taskkill /F /IM ${APP_EXE}'
  ; remember current user's data folder before switching shell context
  StrCpy $R2 "$APPDATA\the-damn-small-bili"

  SetShellVarContext all
  Delete "$DESKTOP\$(SHORTCUT_NAME).lnk"
  Delete "$SMPROGRAMS\the-damn-small-bili\$(SHORTCUT_NAME).lnk"
  Delete "$SMPROGRAMS\the-damn-small-bili\$(SHORTCUT_UNINST).lnk"
  RMDir "$SMPROGRAMS\the-damn-small-bili"

  Delete "$INSTDIR\${APP_EXE}"
  Delete "$INSTDIR\app.ico"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"

  DeleteRegKey HKLM "${UNINST_KEY}"
  DeleteRegKey HKLM "Software\${APP_NAME}"

  MessageBox MB_YESNO|MB_ICONQUESTION "$(UNINST_DATA)" /SD IDNO IDNO skip_data
    RMDir /r "$R2"
  skip_data:
SectionEnd