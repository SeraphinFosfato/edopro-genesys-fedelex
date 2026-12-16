; Installatore Windows di Fedelex (FASE 132a, punto 2). Inno Setup 6.
; Per utente, in %LOCALAPPDATA%\Fedelex, senza diritti di amministratore: cosi'
; l'aggiornatore del launcher puo' scrivere nella cartella (il client Windows
; tiene i dati accanto all'eseguibile, vedi launcher/main.cpp data_dir).
; Compila la cartella preparata da stage_windows_installer.py:
;   ISCC.exe /DStagingDir=<cartella> /DOutDir=<uscita> /DAppVersion=<tag> fedelex.iss
#ifndef StagingDir
  #error "Passa /DStagingDir=<cartella preparata da stage_windows_installer.py>"
#endif
#ifndef OutDir
  #define OutDir "."
#endif
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

[Setup]
AppId={{8E3C5B7A-4F21-4D0B-9A66-FEDE1E7C0001}
AppName=Fedelex
AppVersion={#AppVersion}
AppPublisher=Fedelex
DefaultDirName={localappdata}\Fedelex
DefaultGroupName=Fedelex
PrivilegesRequired=lowest
OutputDir={#OutDir}
OutputBaseFilename=Fedelex-Setup-Windows
SetupIconFile=icon.ico
UninstallDisplayIcon={app}\ygopro.exe
Compression=lzma2
SolidCompression=yes
ArchitecturesInstallIn64BitMode=
WizardStyle=modern
DisableProgramGroupPage=yes

[Languages]
Name: "italian"; MessagesFile: "compiler:Languages\Italian.isl"

[Tasks]
Name: "desktopicon"; Description: "Crea un collegamento sul desktop"; Flags: checkedonce

[Files]
Source: "{#StagingDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{autoprograms}\Fedelex"; Filename: "{app}\ygopro.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\Fedelex"; Filename: "{app}\ygopro.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\ygopro.exe"; Description: "Avvia Fedelex"; Flags: nowait postinstall skipifsilent

[Code]
{ Cerca un EDOPro gia' installato e propone di COPIARE mazzi, replay e
  impostazioni (mai di scriverci sopra, mai config\configs.json: e' nostro). }
function TrovaEdopro(): String;
begin
  Result := '';
  if DirExists(ExpandConstant('{sd}\ProjectIgnis\deck')) then
    Result := ExpandConstant('{sd}\ProjectIgnis')
  else if DirExists(ExpandConstant('{localappdata}\ProjectIgnis\deck')) then
    Result := ExpandConstant('{localappdata}\ProjectIgnis');
end;

procedure CopiaSe(const Da, A: String);
var
  Codice: Integer;
begin
  if DirExists(Da) then
    Exec(ExpandConstant('{cmd}'), '/C xcopy "' + Da + '" "' + A + '" /E /I /Y /Q', '', SW_HIDE, ewWaitUntilTerminated, Codice);
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Vecchio: String;
  Codice: Integer;
begin
  if CurStep <> ssPostInstall then Exit;
  Vecchio := TrovaEdopro();
  if Vecchio = '' then Exit;
  if MsgBox('Ho trovato un EDOPro in ' + Vecchio + '.' + #13#10 +
            'Vuoi copiare qui i tuoi mazzi, i replay e le impostazioni? L''originale non viene toccato.',
            mbConfirmation, MB_YESNO) = IDNO then Exit;
  CopiaSe(Vecchio + '\deck', ExpandConstant('{app}\deck'));
  CopiaSe(Vecchio + '\replay', ExpandConstant('{app}\replay'));
  if FileExists(Vecchio + '\config\system.conf') then
    Exec(ExpandConstant('{cmd}'), '/C copy /Y "' + Vecchio + '\config\system.conf" "' + ExpandConstant('{app}\config\system.conf') + '"', '', SW_HIDE, ewWaitUntilTerminated, Codice);
end;
