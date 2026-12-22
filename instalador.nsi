Unicode true
!include MUI2.nsh
!include LogicLib.nsh
!include FileFunc.nsh
!ifndef VERSAO
  !define VERSAO "2.0.0"
!endif
!define REG "Software\Microsoft\Windows\CurrentVersion\Uninstall\LaudaNativo"

Name "Lauda"
OutFile "saida\Lauda-Instalador-${VERSAO}.exe"
InstallDir "$LOCALAPPDATA\Programs\Lauda"
InstallDirRegKey HKCU "Software\Lauda" "Pasta"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ManifestDPIAware true
VIProductVersion "${VERSAO}.0"
VIAddVersionKey /LANG=1046 "ProductName" "Lauda"
VIAddVersionKey /LANG=1046 "FileDescription" "Instalador do Lauda"
VIAddVersionKey /LANG=1046 "FileVersion" "${VERSAO}"
VIAddVersionKey /LANG=1046 "LegalCopyright" "Alejandro Monezzi Scarani"

!define MUI_ICON "nativo\icone.ico"
!define MUI_UNICON "nativo\icone.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\Lauda.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Abrir o Lauda"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "PortugueseBR"

; A versão 1 (Electron) tem desinstalador próprio: é ele que sabe quais arquivos são dela.
!macro TirarVersao1
  StrCpy $0 0
  ${Do}
    EnumRegKey $1 HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall" $0
    ${If} $1 == ""
      ${ExitDo}
    ${EndIf}
    IntOp $0 $0 + 1
    ReadRegStr $2 HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\$1" "DisplayName"
    StrCpy $3 $2 7
    ${If} $3 == "Lauda 1"
      ReadRegStr $4 HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\$1" "UninstallString"
      ReadRegStr $5 HKCU "Software\$1" "InstallLocation"
      ${If} $5 == ""
        StrCpy $5 "$LOCALAPPDATA\Programs\Lauda"
      ${EndIf}
      ${If} ${FileExists} "$5\Uninstall Lauda.exe"
        InitPluginsDir
        CopyFiles /SILENT "$5\Uninstall Lauda.exe" "$PLUGINSDIR\tira.exe"
        ExecWait '"$PLUGINSDIR\tira.exe" /S /currentuser _?=$5'
        Delete "$5\Uninstall Lauda.exe"
      ${EndIf}
      ${ExitDo}
    ${EndIf}
  ${Loop}
!macroend

Section
  !insertmacro TirarVersao1
  SetOutPath "$INSTDIR"
  ; Espera o Lauda fechar quando a atualização parte dele mesmo.
  StrCpy $0 0
  ${DoWhile} $0 < 40
    ClearErrors
    ${If} ${FileExists} "$INSTDIR\Lauda.exe"
      FileOpen $1 "$INSTDIR\Lauda.exe" a
      ${If} ${Errors}
        Sleep 250
        IntOp $0 $0 + 1
        ${Continue}
      ${EndIf}
      FileClose $1
    ${EndIf}
    ${ExitDo}
  ${Loop}
  File "saida\Lauda.exe"
  WriteUninstaller "$INSTDIR\Desinstalar.exe"
  CreateShortcut "$SMPROGRAMS\Lauda.lnk" "$INSTDIR\Lauda.exe"
  ${GetParameters} $R0
  ${GetOptions} $R0 "/ABRIR=" $R1
  ${If} $R1 != "1"
    CreateShortcut "$DESKTOP\Lauda.lnk" "$INSTDIR\Lauda.exe"
  ${EndIf}

  WriteRegStr HKCU "Software\Lauda" "Pasta" "$INSTDIR"
  WriteRegStr HKCU "Software\Classes\Lauda.md" "" "Documento Markdown"
  WriteRegStr HKCU "Software\Classes\Lauda.md\DefaultIcon" "" "$INSTDIR\Lauda.exe,0"
  WriteRegStr HKCU "Software\Classes\Lauda.md\shell\open\command" "" '"$INSTDIR\Lauda.exe" "%1"'
  WriteRegStr HKCU "Software\Classes\Applications\Lauda.exe\shell\open\command" "" '"$INSTDIR\Lauda.exe" "%1"'
  WriteRegStr HKCU "Software\Classes\Applications\Lauda.exe" "FriendlyAppName" "Lauda"
  WriteRegStr HKCU "Software\Classes\.md\OpenWithProgids" "Lauda.md" ""
  WriteRegStr HKCU "Software\Classes\.markdown\OpenWithProgids" "Lauda.md" ""
  WriteRegStr HKCU "Software\Lauda\Capabilities" "ApplicationName" "Lauda"
  WriteRegStr HKCU "Software\Lauda\Capabilities" "ApplicationDescription" "Editor de Markdown"
  WriteRegStr HKCU "Software\Lauda\Capabilities\FileAssociations" ".md" "Lauda.md"
  WriteRegStr HKCU "Software\Lauda\Capabilities\FileAssociations" ".markdown" "Lauda.md"
  WriteRegStr HKCU "Software\RegisteredApplications" "Lauda" "Software\Lauda\Capabilities"

  WriteRegStr HKCU "${REG}" "DisplayName" "Lauda"
  WriteRegStr HKCU "${REG}" "DisplayVersion" "${VERSAO}"
  WriteRegStr HKCU "${REG}" "Publisher" "Alejandro Monezzi Scarani"
  WriteRegStr HKCU "${REG}" "DisplayIcon" "$INSTDIR\Lauda.exe"
  WriteRegStr HKCU "${REG}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${REG}" "UninstallString" '"$INSTDIR\Desinstalar.exe"'
  WriteRegStr HKCU "${REG}" "QuietUninstallString" '"$INSTDIR\Desinstalar.exe" /S'
  WriteRegDWORD HKCU "${REG}" "EstimatedSize" 600
  WriteRegDWORD HKCU "${REG}" "NoModify" 1
  WriteRegDWORD HKCU "${REG}" "NoRepair" 1
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
  ${If} $R1 == "1"
    Exec '"$INSTDIR\Lauda.exe"'
  ${EndIf}
SectionEnd

Section Uninstall
  Delete "$INSTDIR\Lauda.exe"
  Delete "$INSTDIR\Desinstalar.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Lauda.lnk"
  Delete "$DESKTOP\Lauda.lnk"
  DeleteRegKey HKCU "${REG}"
  DeleteRegKey HKCU "Software\Classes\Lauda.md"
  DeleteRegKey HKCU "Software\Classes\Applications\Lauda.exe"
  DeleteRegValue HKCU "Software\Classes\.md\OpenWithProgids" "Lauda.md"
  DeleteRegValue HKCU "Software\Classes\.markdown\OpenWithProgids" "Lauda.md"
  DeleteRegValue HKCU "Software\RegisteredApplications" "Lauda"
  DeleteRegKey HKCU "Software\Lauda"
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd
