; the-damn-small-bili NSIS installer
; Runs on Windows 7 SP1+ (32/64-bit), installs per-machine into Program Files.
Unicode true
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "nsDialogs.nsh"

!define APP_NAME "the-damn-small-bili"
!define APP_DISPLAY "the-damn-small-bili（该死的小哔哩）"
!define APP_VER "gui-51"
!define APP_EXE "the-damn-small-bili-win.exe"
!define APP_PUB "xiaowu152"
!define APP_URL "https://github.com/xiaowu152/the-damn-small-bili"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\the-damn-small-bili"
Var HAS_DS
Var LAVCheck
Var LAVCheckState
Var DidInstall

Name "${APP_DISPLAY}"
OutFile "the-damn-small-bili-setup-gui-51.exe"
InstallDir "$PROGRAMFILES\the-damn-small-bili"
InstallDirRegKey HKLM "Software\${APP_NAME}" "InstallDir"
RequestExecutionLevel admin
SetCompressor /SOLID lzma

Icon "app.ico"
UninstallIcon "app.ico"

VIProductVersion "0.0.51.0"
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
!define LAV_URL "https://gh-proxy.org/https://github.com/Nevcairiel/LAVFilters/releases/download/0.83/LAVFilters-0.83-Installer.exe"

!define MUI_WELCOMEPAGE_TITLE "${APP_DISPLAY}"
!define MUI_WELCOMEPAGE_TEXT "本软件未取得中国大陆互联网电视牌照（互联网电视集成 / 内容服务许可）。我们不推荐在中国大陆地区安装本软件；电视版、手机版和 Windows 版均正常安装，不按 IP 地区强制拦截。非中国大陆地区可正常安装使用，请遵守当地法律法规。$\r$\n$\r$\n继续安装即表示你已知悉以上提示。"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
; LAV prompt removed: gui-49 uses built-in Media Foundation hardware decode by default.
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

LangString LAV_TITLE ${LANG_SIMPCHINESE} "推荐安装 LAV Filters 解码器"
LangString LAV_TITLE ${LANG_TRADCHINESE} "推薦安裝 LAV Filters 解碼器"
LangString LAV_TITLE ${LANG_ENGLISH} "Recommended: LAV Filters decoder"

LangString LAV_SUBTITLE ${LANG_SIMPCHINESE} "未检测到可用的 DirectShow 播放解码器"
LangString LAV_SUBTITLE ${LANG_TRADCHINESE} "未偵測到可用的 DirectShow 播放解碼器"
LangString LAV_SUBTITLE ${LANG_ENGLISH} "No usable DirectShow playback decoder was detected"

LangString LAV_BODY ${LANG_SIMPCHINESE} "本程序不内置视频解码器以保持极小体积。未检测到可用的 DirectShow 解码器（LAV/K-Lite/ffdshow 等）时，播放可能回退到 Media Foundation 并出现卡顿。$\n$\n推荐下载安装 LAV Filters（约 16 MB），安装后本程序会优先用 DirectShow + LAV 播放。"
LangString LAV_BODY ${LANG_TRADCHINESE} "本程式不內建視訊解碼器以保持極小體積。未偵測到可用的 DirectShow 解碼器（LAV/K-Lite/ffdshow 等）時，播放可能回退到 Media Foundation 並出現卡頓。$\n$\n推薦下載安裝 LAV Filters（約 16 MB），安裝後本程式會優先使用 DirectShow + LAV 播放。"
LangString LAV_BODY ${LANG_ENGLISH} "This app does not bundle video decoders to stay tiny. No usable DirectShow decoder (LAV/K-Lite/ffdshow etc.) was detected, so playback may fall back to Media Foundation and stutter.$\n$\nInstalling LAV Filters (~16 MB) is recommended; this app will then prefer DirectShow + LAV."

LangString LAV_DL ${LANG_SIMPCHINESE} "安装完成后打开 LAV Filters 下载页（推荐，约 16 MB）"
LangString LAV_DL ${LANG_TRADCHINESE} "安裝完成後開啟 LAV Filters 下載頁（推薦，約 16 MB）"
LangString LAV_DL ${LANG_ENGLISH} "Open the LAV Filters download page after install (recommended, ~16 MB)"

LangString LAV_YES ${LANG_SIMPCHINESE} "检测到可用的 DirectShow 解码器，将不再提示安装 LAV Filters。"
LangString LAV_YES ${LANG_TRADCHINESE} "偵測到可用的 DirectShow 解碼器，將不再提示安裝 LAV Filters。"
LangString LAV_YES ${LANG_ENGLISH} "A usable DirectShow decoder was detected; LAV Filters prompt is skipped."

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

Function DetectDSDecoder
  StrCpy $HAS_DS 0
  ; LAV Video Decoder CLSID (same fast path as gui.c ds_ext_available)
  ReadRegStr $0 HKCR "CLSID\{EE30215D-164F-4A92-A4EB-9D4C13390F9F}\InprocServer32" ""
  ${If} $0 != ""
    StrCpy $HAS_DS 1
    Return
  ${EndIf}
  ; ffdshow Video Decoder CLSID
  ReadRegStr $0 HKCR "CLSID\{04FE9017-F873-410E-871E-AB91661A4EF7}\InprocServer32" ""
  ${If} $0 != ""
    StrCpy $HAS_DS 1
    Return
  ${EndIf}
FunctionEnd

Function lavPage
  ${If} $HAS_DS == 1
    Abort
  ${EndIf}
  !insertmacro MUI_HEADER_TEXT "$(LAV_TITLE)" "$(LAV_SUBTITLE)"
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 0 100% 44u "$(LAV_BODY)"
  Pop $0
  ${NSD_CreateCheckbox} 0 56u 100% 20u "$(LAV_DL)"
  Pop $LAVCheck
  ${NSD_Check} $LAVCheck
  nsDialogs::Show
FunctionEnd

Function lavPageLeave
  StrCpy $LAVCheckState 0
  ${If} $LAVCheck != 0
    ${NSD_GetState} $LAVCheck $LAVCheckState
  ${EndIf}
FunctionEnd

Function .onGUIEnd
  ${If} $DidInstall == 1
  ${AndIf} $LAVCheckState == 1
    ExecShell "open" "${LAV_URL}"
  ${EndIf}
FunctionEnd

Function .onInit
  StrCpy $LAVCheckState 0
  StrCpy $DidInstall 0
  Call DetectDSDecoder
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
  StrCpy $DidInstall 1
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