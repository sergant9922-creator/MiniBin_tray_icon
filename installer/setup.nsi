Target amd64-unicode
Unicode true
!include "MUI2.nsh"

Name "MiniBin 1.0"
OutFile "1.0\SetupW64.exe"
InstallDir "$LOCALAPPDATA\Programs\MiniBin"
RequestExecutionLevel user
SetCompressor /SOLID lzma
VIProductVersion "1.0.0.0"
VIAddVersionKey "ProductName" "MiniBin"
VIAddVersionKey "ProductVersion" "1.0"
VIAddVersionKey "FileVersion" "1.0.0.0"
VIAddVersionKey "FileDescription" "MiniBin 1.0 Setup (x64)"
!define APPKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\MiniBin.Tray"
!define RUNKEY "Software\Microsoft\Windows\CurrentVersion\Run"
!define MUI_ICON "icons\light\025.ico"
!define MUI_UNICON "icons\light\025.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TEXT "MiniBin добавит значок корзины в область уведомлений Windows.$\r$\n$\r$\nУстановка для текущего пользователя в $INSTDIR.$\r$\n$\r$\nПри первом запуске MiniBin включает автозапуск. Его можно отключить в меню «Настройки»."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\MiniBin.exe"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH
!insertmacro MUI_LANGUAGE "Russian"

!macro CheckRunning
  FindWindow $0 "MiniBin.TrayWindow"
  StrCmp $0 0 ready
  MessageBox MB_OK|MB_ICONEXCLAMATION "Завершите MiniBin через меню «Выход» и повторите попытку." /SD IDOK
  SetErrorLevel 2
  Abort
  ready:
!macroend

Section
  !insertmacro CheckRunning
  SetShellVarContext current
  SetOutPath "$INSTDIR"
  File "MiniBin.exe"
  File "README.md"
  SetOverwrite off
  File "MiniBin.ini"
  SetOverwrite on
  SetOutPath "$INSTDIR\icons\light"
  File "icons\light\*.ico"
  SetOutPath "$INSTDIR\icons\dark"
  File "icons\dark\*.ico"
  SetOutPath "$INSTDIR"
  ClearErrors
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\MiniBin.lnk" "$INSTDIR\MiniBin.exe"
  WriteRegStr HKCU "${APPKEY}" "DisplayName" "MiniBin"
  WriteRegStr HKCU "${APPKEY}" "DisplayVersion" "1.0"
  WriteRegStr HKCU "${APPKEY}" "DisplayIcon" "$INSTDIR\MiniBin.exe"
  WriteRegStr HKCU "${APPKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${APPKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${APPKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${APPKEY}" "NoRepair" 1
  IfErrors 0 done
    MessageBox MB_OK|MB_ICONSTOP "Не удалось завершить установку MiniBin." /SD IDOK
    SetErrorLevel 1
    Abort
  done:
SectionEnd

!macro RemoveTheme theme
  Delete "$INSTDIR\icons\${theme}\000.ico"
  Delete "$INSTDIR\icons\${theme}\025.ico"
  Delete "$INSTDIR\icons\${theme}\050.ico"
  Delete "$INSTDIR\icons\${theme}\075.ico"
  Delete "$INSTDIR\icons\${theme}\100.ico"
  RMDir "$INSTDIR\icons\${theme}"
!macroend

Section "Uninstall"
  !insertmacro CheckRunning
  SetShellVarContext current
  ReadRegStr $0 HKCU "${RUNKEY}" "MiniBin.Tray"
  StrCmp $0 '"$INSTDIR\MiniBin.exe"' 0 +2
    DeleteRegValue HKCU "${RUNKEY}" "MiniBin.Tray"
  Delete "$SMPROGRAMS\MiniBin.lnk"
  Delete "$INSTDIR\MiniBin.exe"
  Delete "$INSTDIR\README.md"
  !insertmacro RemoveTheme "light"
  !insertmacro RemoveTheme "dark"
  RMDir "$INSTDIR\icons"
  DeleteRegKey HKCU "${APPKEY}"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
