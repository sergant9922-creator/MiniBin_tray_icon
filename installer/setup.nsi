Target amd64-unicode
Unicode true
!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "FileFunc.nsh"
!include "Sections.nsh"

Var machine
Var elevated
Var allRadio
Var currentRadio
Var scopeDialog

Name "MiniBin 1.0"
OutFile "1.0\SetupW64.exe"
InstallDir "$LOCALAPPDATA\Programs\MiniBin"
RequestExecutionLevel user
SetCompressor /SOLID lzma
VIProductVersion "1.0.0.1"
VIAddVersionKey "ProductName" "MiniBin"
VIAddVersionKey "ProductVersion" "1.0"
VIAddVersionKey "FileVersion" "1.0.0.1"
VIAddVersionKey "FileDescription" "MiniBin 1.0 Setup (x64)"
!define APPKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\MiniBin.Tray"
!define RUNKEY "Software\Microsoft\Windows\CurrentVersion\Run"
!define MUI_ICON "icons\light\025.ico"
!define MUI_UNICON "icons\light\025.ico"
!define MUI_ABORTWARNING
!define MUI_COMPONENTSPAGE_NODESC
!define MUI_COMPONENTSPAGE_TEXT_TOP "Выберите, где создать ярлыки MiniBin. Можно снять обе галочки."
!define MUI_COMPONENTSPAGE_TEXT_COMPLIST "Ярлыки"
!define MUI_PAGE_CUSTOMFUNCTION_PRE SkipElevated
!define MUI_WELCOMEPAGE_TEXT "MiniBin добавит значок корзины в область уведомлений Windows.$\r$\n$\r$\nВыберите пользователей, папку установки и ярлыки.$\r$\n$\r$\nПри первом запуске MiniBin включает автозапуск. Его можно отключить в меню «Настройки»."
!insertmacro MUI_PAGE_WELCOME
Page custom ScopePage ScopeLeave
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE CheckDirectory
!insertmacro MUI_PAGE_DIRECTORY
!define MUI_PAGE_HEADER_TEXT "Ярлыки MiniBin"
!define MUI_PAGE_HEADER_SUBTEXT "Выберите расположение ярлыков."
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\MiniBin.exe"
!define MUI_PAGE_CUSTOMFUNCTION_SHOW FinishShow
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

Function SkipElevated
  StrCmp $elevated 1 0 +2
    Abort
FunctionEnd

Function FinishShow
  ; An elevated wizard must not start MiniBin under the administrator's account.
  StrCmp $machine 1 0 +3
    ShowWindow $mui.FinishPage.Run ${SW_HIDE}
    ${NSD_Uncheck} $mui.FinishPage.Run
FunctionEnd

Function ScopePage
  Call SkipElevated
  !insertmacro MUI_HEADER_TEXT "Для кого установить MiniBin?" "Выберите, кому будет доступно приложение."
  nsDialogs::Create 1018
  Pop $scopeDialog
  ${NSD_CreateRadioButton} 0 12u 100% 14u "Только для меня"
  Pop $currentRadio
  ${NSD_CreateLabel} 12u 30u 96% 24u "Установка в личную папку без прав администратора."
  Pop $0
  ${NSD_CreateRadioButton} 0 62u 100% 14u "Для всех пользователей этого компьютера"
  Pop $allRadio
  ${NSD_CreateLabel} 12u 80u 96% 32u "Потребуются права администратора. У каждого пользователя будут свои настройки."
  Pop $0
  ${If} $machine == 1
    ${NSD_Check} $allRadio
  ${Else}
    ${NSD_Check} $currentRadio
  ${EndIf}
  nsDialogs::Show
FunctionEnd

Function ScopeLeave
  ${NSD_GetState} $allRadio $0
  ${If} $0 == ${BST_CHECKED}
    UserInfo::GetAccountType
    Pop $1
    ${If} $1 != "Admin"
      ClearErrors
      ExecShell "runas" "$EXEPATH" "/AllUsers"
      IfErrors 0 +2
        Abort
      Quit
    ${EndIf}
    ${If} $machine != 1
      StrCpy $machine 1
      StrCpy $INSTDIR "$PROGRAMFILES64\MiniBin"
      SetShellVarContext all
    ${EndIf}
  ${ElseIf} $machine == 1
    SetShellVarContext current
    StrCpy $machine 0
    StrCpy $INSTDIR "$LOCALAPPDATA\Programs\MiniBin"
  ${EndIf}
FunctionEnd

Function CheckDirectory
  ${If} $machine == 1
    ReadRegStr $0 HKCU "${APPKEY}" "InstallLocation"
  ${Else}
    ReadRegStr $0 HKLM "${APPKEY}" "InstallLocation"
  ${EndIf}
  ${If} $0 == $INSTDIR
    MessageBox MB_OK|MB_ICONEXCLAMATION "Эта папка используется MiniBin в другом режиме установки. Выберите другую папку." /SD IDOK
    Abort
  ${EndIf}
  ReadRegStr $0 SHCTX "${APPKEY}" "InstallLocation"
  ${If} $0 != $INSTDIR
    ${If} ${FileExists} "$INSTDIR\Uninstall.exe"
    ${OrIf} ${FileExists} "$INSTDIR\README.md"
    ${OrIf} ${FileExists} "$INSTDIR\MiniBin.exe"
      MessageBox MB_OK|MB_ICONEXCLAMATION "В этой папке уже есть файлы с такими именами. Выберите отдельную папку для MiniBin." /SD IDOK
      Abort
    ${EndIf}
  ${EndIf}
FunctionEnd

Section "-MiniBin"
  !insertmacro CheckRunning
  Call CheckDirectory
  ; An old per-user installer always created a Start shortcut.
  ReadRegStr $0 SHCTX "${APPKEY}" "InstallLocation"
  ${If} $0 == $INSTDIR
    ClearErrors
    ReadRegDWORD $1 SHCTX "${APPKEY}" "StartLink"
    ${If} ${Errors}
      WriteRegDWORD SHCTX "${APPKEY}" "StartLink" 1
    ${EndIf}
  ${EndIf}
  SetOutPath "$INSTDIR"
  File "MiniBin.exe"
  File "README.md"
  ${If} $machine == 1
    File /oname=MiniBin.defaults.ini "MiniBin.ini"
  ${Else}
    SetOverwrite off
    File "MiniBin.ini"
    SetOverwrite on
  ${EndIf}
  SetOutPath "$INSTDIR\icons\light"
  File "icons\light\*.ico"
  SetOutPath "$INSTDIR\icons\dark"
  File "icons\dark\*.ico"
  SetOutPath "$INSTDIR"
  ClearErrors
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr SHCTX "${APPKEY}" "DisplayName" "MiniBin"
  WriteRegStr SHCTX "${APPKEY}" "DisplayVersion" "1.0"
  WriteRegStr SHCTX "${APPKEY}" "DisplayIcon" "$INSTDIR\MiniBin.exe"
  WriteRegStr SHCTX "${APPKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr SHCTX "${APPKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD SHCTX "${APPKEY}" "NoModify" 1
  WriteRegDWORD SHCTX "${APPKEY}" "NoRepair" 1
  IfErrors 0 done
    MessageBox MB_OK|MB_ICONSTOP "Не удалось завершить установку MiniBin." /SD IDOK
    SetErrorLevel 1
    Abort
  done:
SectionEnd

Section "В меню «Пуск»" StartLink
SectionEnd

Section /o "На рабочем столе" DesktopLink
SectionEnd

!macro UpdateShortcut sectionId folder
  ${If} ${SectionIsSelected} ${${sectionId}}
    ClearErrors
    CreateShortcut "${folder}\MiniBin.lnk" "$INSTDIR\MiniBin.exe"
    ${If} ${Errors}
      MessageBox MB_ICONSTOP|MB_OK "Не удалось создать ярлык ${folder}\MiniBin.lnk." /SD IDOK
      SetErrorLevel 1
      Abort
    ${EndIf}
    WriteRegDWORD SHCTX "${APPKEY}" "${sectionId}" 1
  ${Else}
    ReadRegDWORD $0 SHCTX "${APPKEY}" "${sectionId}"
    ${If} $0 == 1
      Delete "${folder}\MiniBin.lnk"
    ${EndIf}
    WriteRegDWORD SHCTX "${APPKEY}" "${sectionId}" 0
  ${EndIf}
!macroend

Section "-Shortcuts"
  !insertmacro UpdateShortcut StartLink "$SMPROGRAMS"
  !insertmacro UpdateShortcut DesktopLink "$DESKTOP"
SectionEnd

Function .onInit
  SetRegView 64
  SetShellVarContext current
  StrCpy $machine 0
  StrCpy $elevated 0
  ${GetParameters} $R0
  ${GetOptions} $R0 "/AllUsers" $0
  ${IfNot} ${Errors}
    UserInfo::GetAccountType
    Pop $0
    ${If} $0 != "Admin"
      SetErrorLevel 1
      Abort
    ${EndIf}
    StrCpy $machine 1
    StrCpy $elevated 1
    StrCmp $INSTDIR "$LOCALAPPDATA\Programs\MiniBin" 0 +2
      StrCpy $INSTDIR "$PROGRAMFILES64\MiniBin"
    SetShellVarContext all
  ${EndIf}
  ${GetOptions} $R0 "/NoStartMenu" $0
  ${IfNot} ${Errors}
    !insertmacro UnselectSection ${StartLink}
  ${EndIf}
  ${GetOptions} $R0 "/Desktop" $0
  ${IfNot} ${Errors}
    !insertmacro SelectSection ${DesktopLink}
  ${EndIf}
FunctionEnd

Function un.onInit
  SetRegView 64
  SetShellVarContext current
  ReadRegStr $0 HKLM "${APPKEY}" "InstallLocation"
  ${If} $0 == $INSTDIR
    SetShellVarContext all
    UserInfo::GetAccountType
    Pop $0
    ${If} $0 != "Admin"
      ExecShell "runas" "$INSTDIR\Uninstall.exe"
      Quit
    ${EndIf}
  ${Else}
    ReadRegStr $0 HKCU "${APPKEY}" "InstallLocation"
    ${If} $0 != $INSTDIR
      SetErrorLevel 1
      Abort
    ${EndIf}
  ${EndIf}
FunctionEnd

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
  ReadRegStr $0 HKCU "${RUNKEY}" "MiniBin.Tray"
  StrCmp $0 '"$INSTDIR\MiniBin.exe"' 0 +2
    DeleteRegValue HKCU "${RUNKEY}" "MiniBin.Tray"
  ReadRegDWORD $0 SHCTX "${APPKEY}" "StartLink"
  StrCmp $0 1 0 +2
    Delete "$SMPROGRAMS\MiniBin.lnk"
  ReadRegDWORD $0 SHCTX "${APPKEY}" "DesktopLink"
  StrCmp $0 1 0 +2
    Delete "$DESKTOP\MiniBin.lnk"
  Delete "$INSTDIR\MiniBin.defaults.ini"
  Delete "$INSTDIR\MiniBin.exe"
  Delete "$INSTDIR\README.md"
  !insertmacro RemoveTheme "light"
  !insertmacro RemoveTheme "dark"
  RMDir "$INSTDIR\icons"
  DeleteRegKey SHCTX "${APPKEY}"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
