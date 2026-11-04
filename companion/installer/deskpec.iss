#define MyAppName "deskpec"
#define MyAppVersion "0.3.3"
#define MyAppExeName "deskpec.exe"

[Setup]
AppId={{BC24B058-5EF3-48A2-9D5C-2B43C5E8E64D}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher=deskpec
DefaultDirName={localappdata}\Programs\deskpec
DefaultGroupName=deskpec
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
OutputDir=output
OutputBaseFilename=deskpec-setup-unsigned
SetupIconFile=..\DeskStatsCompanion\deskpec.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
CloseApplications=yes
RestartApplications=no
AppMutex=deskpec.Companion.SingleInstance
VersionInfoVersion={#MyAppVersion}
VersionInfoProductName={#MyAppName}
VersionInfoDescription=deskpec Windows companion installer

[Files]
Source: "..\publish\{#MyAppExeName}"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\deskpec"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Launch deskpec"; Flags: nowait postinstall skipifsilent
