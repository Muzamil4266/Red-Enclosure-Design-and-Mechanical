; Inno Setup 6 - per-user install, no UAC
#define AppName "Red Enclosure"
#define AppVersion "1.0.0"
#define AppPublisher "Muzamil Khan"
#define AppExe "Red Enclosure.exe"

[Setup]
AppId={{B7E2C1A4-5D3F-4E8A-9C61-3ED3C1051E01}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={localappdata}\Programs\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
DisableDirPage=yes
PrivilegesRequired=lowest
AllowCancelDuringInstall=yes
CloseApplications=yes
RestartApplications=no
SetupIconFile=app_icon.ico
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}
OutputDir=dist
OutputBaseFilename=Red_Enclosure_Setup
Compression=lzma2/normal
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Files]
Source: "dist\{#AppName}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"; IconFilename: "{app}\{#AppExe}"; WorkingDir: "{app}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; IconFilename: "{app}\{#AppExe}"; WorkingDir: "{app}"

[Run]
Filename: "{app}\{#AppExe}"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent

; User data in %LOCALAPPDATA%\Red Enclosure is NOT touched by uninstall/update.

[Code]
// Remove the broken entry left by the old self-installer, so only ONE
// "Red Enclosure" shows in Installed apps (the Inno one, which uninstalls properly).
procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssInstall then
  begin
    RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\RedEnclosure');
    DeleteFile(ExpandConstant('{app}\uninstall.ps1'));
  end;
end;
