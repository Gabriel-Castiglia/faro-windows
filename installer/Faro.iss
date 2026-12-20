; Faro installer (Inno Setup 6), in English, Japanese and Spanish.
; Built by tools/make_installer.py, which passes /DAppVersion read from src/version.h.
; Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
; Date: December 14, 2026
; SPDX-License-Identifier: GPL-2.0-only
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

[Setup]
AppId={{18FF5D40-2647-4180-BB70-663454F528BC}
AppName=Faro
AppVersion={#AppVersion}
AppVerName=Faro {#AppVersion}
AppPublisher=Gabriel Castiglia
AppPublisherURL=https://github.com/Gabriel-Castiglia/faro-windows
AppCopyright=© 2026 Gabriel Castiglia
LicenseFile=..\LICENSE
; per user by default (no administrator needed); the dialog offers all users
DefaultDirName={autopf}\Faro
DefaultGroupName=Faro
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir=..\out
OutputBaseFilename=Faro-Setup-{#AppVersion}
SetupIconFile=..\assets\app.ico
UninstallDisplayIcon={app}\faro.exe
UninstallDisplayName=Faro
WizardStyle=modern
WizardImageFile=wizard.bmp
WizardSmallImageFile=wizard-small.bmp
ShowLanguageDialog=yes
Compression=lzma2/ultra64
SolidCompression=yes
CloseApplications=yes
RestartApplications=no
VersionInfoVersion={#AppVersion}
VersionInfoProductName=Faro
VersionInfoDescription=Faro Setup

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "ja"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[CustomMessages]
en.Tagline=How much of your Claude plan is left, on every computer you use.
ja.Tagline=使っているすべてのコンピューターで、Claude プランの残りを表示します。
es.Tagline=Cuánto te queda de tu plan de Claude, en cada equipo que usas.
en.RemoveSettings=Also delete Faro's settings (the list of computers, language, theme, position)?
ja.RemoveSettings=Faro の設定（コンピューターの一覧・言語・テーマ・位置）も削除しますか？
es.RemoveSettings=¿Borrar también la configuración de Faro (la lista de equipos, idioma, tema, posición)?
en.Guide=Faro user guide
ja.Guide=Faro ユーザーガイド
es.Guide=Guía de usuario de Faro

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "..\build\faro.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
; the user guide in the setup's language
Source: "..\docs\faro_guide_en.pdf"; DestDir: "{app}"; Flags: ignoreversion; Languages: en
Source: "..\docs\faro_guide_ja.pdf"; DestDir: "{app}"; Flags: ignoreversion; Languages: ja
Source: "..\docs\faro_guide_es.pdf"; DestDir: "{app}"; Flags: ignoreversion; Languages: es

[Icons]
Name: "{autoprograms}\Faro"; Filename: "{app}\faro.exe"; Comment: "{cm:Tagline}"
Name: "{autodesktop}\Faro"; Filename: "{app}\faro.exe"; Comment: "{cm:Tagline}"; Tasks: desktopicon
Name: "{autoprograms}\{cm:Guide}"; Filename: "{app}\faro_guide_{language}.pdf"

[Run]
; Faro starts in the language chosen for the setup (and remembers it)
Filename: "{app}\faro.exe"; Parameters: "/lang:{code:AppLang}"; Description: "{cm:LaunchProgram,Faro}"; Flags: nowait postinstall skipifsilent
; Check for updates installs in silence and asks for the program to come back
Filename: "{app}\faro.exe"; Parameters: "/updated"; Flags: nowait runasoriginaluser; Check: WhRelaunch

[UninstallRun]
; Faro lives in the notification area: it is closed before its files go
Filename: "{sys}\taskkill.exe"; Parameters: "/IM faro.exe /F"; Flags: runhidden; RunOnceId: "CloseFaro"

[Code]
// Started by Faro itself (the self-installing update, src/updui.c): /WHWAITPID=<pid> waits for
// that process to finish closing before any file is replaced; /WHRELAUNCH=1 starts the program
// again when the files are in place. A silent setup keeps the previous install folder, mode,
// language and tasks (UsePrevious* default to yes).
function OpenProcess(Access: Cardinal; Inherit: Boolean; Pid: Cardinal): Cardinal;
  external 'OpenProcess@kernel32.dll stdcall';
function WaitForSingleObject(H: Cardinal; Ms: Cardinal): Cardinal;
  external 'WaitForSingleObject@kernel32.dll stdcall';
function CloseHandle(H: Cardinal): Boolean;
  external 'CloseHandle@kernel32.dll stdcall';

function InitializeSetup(): Boolean;
var
  Pid: Integer;
  H: Cardinal;
begin
  Pid := StrToIntDef(ExpandConstant('{param:WHWAITPID|0}'), 0);
  if Pid > 0 then
  begin
    H := OpenProcess($00100000, False, Pid);   // SYNCHRONIZE
    if H <> 0 then
    begin
      WaitForSingleObject(H, 60000);
      CloseHandle(H);
    end;
  end;
  Result := True;
end;

function WhRelaunch(): Boolean;
begin
  Result := ExpandConstant('{param:WHRELAUNCH|0}') = '1';
end;

// The setup's language -> the program's /lang: value.
function AppLang(Param: String): String;
begin
  if ActiveLanguage = 'ja' then Result := 'jp'
  else if ActiveLanguage = 'es' then Result := 'es'
  else Result := 'en';
end;

// The tasks of the session pings: the names and the characters are those of src/ping.c.
const
  PingTask = 'Faro session pings';
  PingUser = ' - ';
  PingBad = '\/:*?"<>|';
  PingOnce = ' - once';

function PingTaskOf(User: String): String;
var
  I: Integer;
begin
  Result := PingTask + PingUser + User;
  for I := 1 to Length(Result) do
    if (Result[I] < ' ') or (Pos(Copy(Result, I, 1), PingBad) > 0) then
      Result[I] := '_';
  I := Length(Result);
  if (Result[I] = '.') or (Result[I] = ' ') then
    Result[I] := '_';
end;

procedure DeleteTask(Name: String);
var
  Code: Integer;
begin
  Exec(ExpandConstant('{sys}\schtasks.exe'), '/Delete /TN "' + Name + '" /F', '', SW_HIDE, ewWaitUntilTerminated, Code);
end;

// This user's task, and the one earlier versions name without a user. A Faro installed for all
// users leaves none: each user's task is a file of this name in the folder of the Task Scheduler,
// which an administrator can read.
procedure DeletePingTasks();
var
  Found: TFindRec;
begin
  DeleteTask(PingTaskOf(GetUserNameString));
  DeleteTask(PingTaskOf(GetUserNameString) + PingOnce);
  DeleteTask(PingTask);
  if IsAdminInstallMode then
    if FindFirst(ExpandConstant('{sys}\Tasks\') + PingTask + PingUser + '*', Found) then
    try
      repeat
        DeleteTask(Found.Name);
      until not FindNext(Found);
    finally
      FindClose(Found);
    end;
end;

// Faro writes its own "start when I sign in" entry and the tasks of the session pings: they go
// with the program. The settings (%APPDATA%\Faro) go only if the user says so, and never in a
// silent uninstall.
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Dir: String;
begin
  if CurUninstallStep = usPostUninstall then
  begin
    RegDeleteValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Run', 'Faro');
    DeletePingTasks();
    Dir := ExpandConstant('{userappdata}\Faro');
    if DirExists(Dir) and not UninstallSilent then
      if MsgBox(CustomMessage('RemoveSettings'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
        DelTree(Dir, True, True, True);
  end;
end;
