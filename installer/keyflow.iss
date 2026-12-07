; KeyFlow installer — Inno Setup 6 script (Windows only).
; Build on Windows:  iscc keyflow.iss
;   (Inno Setup 6 must be installed; see build/WINDOWS_BUILD.md.)
; Preferred route (Milestone 8): run build/build-installer.ps1 once —
; it builds the DLL, publishes the settings app, then runs this
; script. Or let GitHub Actions do it: .github/workflows/windows-build.yml
; builds the same way on a Windows runner and uploads the Setup exe.
; Requires admin rights: a TSF text service must be registered with
; regsvr32, which writes to HKLM / HKCR. Run the installer as admin.
; Code signing: the installer is NOT signed in v1. Windows SmartScreen
; will warn on first install until a code-signing certificate is bought
; and added (SignTool). That is a packaging decision for Phase 10, not
; a blocker for testing — see PROJECT_STATUS.md "Known issues".
; Milestone 7 (voice typing) adds NO new files to ship: the pipeline
; reuses the phonetic table, SAPI is part of Windows, and the
; Bengali/English speech packs are Windows optional features the user
; installs from Settings — the installer must not bundle them.
; Milestone 8 audit note: the JSON data files shipped below are the
; data sources for the Python twins and for reference. The TSF DLL
; currently uses its built-in tables (PhoneticEngine /
; PredictionEngine / TextExpansion default constructors) and does
; NOT load these JSON files at runtime — see PROJECT_STATUS.md
; Known issue #24. They are still shipped so the installed folder
; stays complete and a future file-loading path has its data.

#define MyAppName "KeyFlow"
#define MyAppVersion "1.1.0"
#define MyAppPublisher "KeyFlow"
#define MyAppExeName "KeyFlow.Settings.exe"

[Setup]
AppId={{B12183D5-5F6C-40A1-AD18-8967293DA984}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\KeyFlow
DefaultGroupName=KeyFlow
UninstallDisplayIcon={app}\{#MyAppExeName}
PrivilegesRequired=admin
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
OutputDir=..\release
OutputBaseFilename=KeyFlow-Setup-{#MyAppVersion}
Compression=lzma
SolidCompression=yes
WizardStyle=modern
; .NET 8 desktop runtime is required by the settings app. The [Code]
; section below checks for it and warns (it does not silently
; continue): for an offline install the runtime installer must be
; bundled separately — see build/WINDOWS_BUILD.md Step 0.

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: checkedonce

[Files]
; TSF DLL (x64 Release) — registered below with regsvr32.
Source: "..\src\tsf\x64\Release\KeyFlowTSF.dll"; DestDir: "{app}"; Flags: ignoreversion
; Data files — see the Milestone 8 audit note at the top of this file:
; shipped as the data sources / reference copies, not loaded by the
; DLL at runtime in v1.1.0.
Source: "..\src\common\phonetic\bengali_phonetic.json"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\src\common\prediction\word_frequency.json"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\src\common\prediction\personal_dictionary.json"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\src\common\expansion\emoji.json"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\src\common\expansion\snippets.json"; DestDir: "{app}"; Flags: ignoreversion
; Settings app (published with `dotnet publish -c Release -r win-x64`).
Source: "..\src\app\bin\Release\net8.0-windows\win-x64\publish\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{group}\KeyFlow Settings"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Uninstall KeyFlow"; Filename: "{uninstallexe}"
Name: "{autodesktop}\KeyFlow Settings"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
; Register the TSF text service. /s = silent. If this fails, the
; installer must fail too — a KeyFlow install without a registered
; IME is not a working install. The [Code] section verifies the
; registration afterwards (CLSID key present) and warns loudly if
; it is missing, instead of silently finishing.
Filename: "{sys}\regsvr32.exe"; Parameters: "/s ""{app}\KeyFlowTSF.dll"""; StatusMsg: "Registering KeyFlow keyboard..."; Flags: runhidden
Filename: "{app}\{#MyAppExeName}"; Description: "Open KeyFlow Settings"; Flags: nowait postinstall skipifsilent

[UninstallRun]
; Unregister first, then delete files. The acceptance checklist step 5
; verifies the language profiles are gone from Windows settings.
Filename: "{sys}\regsvr32.exe"; Parameters: "/s /u ""{app}\KeyFlowTSF.dll"""; Flags: runhidden

[UninstallDelete]
Type: filesandordirs; Name: "{app}"

[Code]
{ Milestone 8: two honest checks, no silent failures.
  (1) .NET 8 Desktop Runtime: the settings app cannot open without
      it. If it is not found, warn and let the user cancel — do not
      pretend the install is complete. The keyboard DLL itself does
      not need .NET, so continuing is allowed if the user chooses it.
  (2) After install, verify the COM class key exists. If regsvr32
      failed, say so plainly instead of finishing with a green tick. }

function IsDotNet8DesktopRuntimeInstalled: Boolean;
var
  Names: TArrayOfString;
  I: Integer;
begin
  Result := False;
  if RegGetSubkeyNames(HKLM, 'SOFTWARE\dotnet\Setup\InstalledVersions\x64\sharedfx\Microsoft.WindowsDesktop.App', Names) then
  begin
    for I := 0 to GetArrayLength(Names) - 1 do
    begin
      if Copy(Names[I], 1, 2) = '8.' then
      begin
        Result := True;
        Break;
      end;
    end;
  end;
end;

function InitializeSetup(): Boolean;
begin
  Result := True;
  if not IsDotNet8DesktopRuntimeInstalled() then
  begin
    if MsgBox('KeyFlow Settings needs the .NET 8 Desktop Runtime, and it was not found on this PC.' + #13#10#13#10 +
      'The keyboard itself will still be installed, but KeyFlow Settings will not open until the runtime is installed (free, from dotnet.microsoft.com/download).' + #13#10#13#10 +
      'Continue with the install anyway?', mbConfirmation, MB_YESNO) = IDNO then
      Result := False;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    if not RegKeyExists(HKCR, 'CLSID\{{03C06D6B-BD4E-4DE3-81FA-12EAFF0CAFDE}') then
      MsgBox('Warning: KeyFlow keyboard registration was not found after install.' + #13#10#13#10 +
        'KeyFlow may not appear in Settings > Time & Language > Keyboard. ' +
        'Try running the installer again as administrator, and report this message.',
        mbError, MB_OK);
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
  begin
    if RegKeyExists(HKCR, 'CLSID\{{03C06D6B-BD4E-4DE3-81FA-12EAFF0CAFDE}') then
      MsgBox('Warning: the KeyFlow keyboard registration is still present after uninstall.' + #13#10#13#10 +
        'KeyFlow may still appear in Settings > Time & Language > Keyboard. ' +
        'Run as administrator: regsvr32 /u "C:\Program Files\KeyFlow\KeyFlowTSF.dll" — then report this message.',
        mbError, MB_OK);
  end;
end;
