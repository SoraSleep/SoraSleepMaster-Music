#define MyAppName "SoraSleep Master"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "SoraSleep"
#define MyAppExeName "SoraSleep Master Standalone.exe"
#ifndef MyRoot
#define MyRoot ".."
#endif

[Setup]
AppId={{F8DA7D9B-31F1-4F56-9C98-65B70D06B4AF}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\SoraSleep Master
DefaultGroupName=SoraSleep Master
DisableProgramGroupPage=yes
LicenseFile={#MyRoot}\LICENSE.txt
InfoBeforeFile={#MyRoot}\RELEASE_NOTES_v1.0.0.txt
OutputDir={#MyRoot}\dist\installer
OutputBaseFilename=SoraSleepMaster-Setup-1.0.0-win64
SetupIconFile={#MyRoot}\Assets\Brand\sorasleep-master.ico
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\{#MyAppExeName}

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional shortcuts:"; Flags: unchecked

[Files]
Source: "{#MyRoot}\build-vs-msbuild\SoraSleepMasterStandalone_artefacts\Release\{#MyAppExeName}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#MyRoot}\Assets\Brand\*"; DestDir: "{app}\Brand"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#MyRoot}\Docs\*"; DestDir: "{app}\Docs"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#MyRoot}\Landing\*"; DestDir: "{app}\Landing"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#MyRoot}\README_RELEASE.txt"; DestDir: "{app}"; DestName: "README.txt"; Flags: ignoreversion
Source: "{#MyRoot}\RELEASE_NOTES_v1.0.0.txt"; DestDir: "{app}"; DestName: "RELEASE_NOTES.txt"; Flags: ignoreversion
Source: "{#MyRoot}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#MyRoot}\build-vs-msbuild\SoraSleepMaster_artefacts\Release\VST3\SoraSleep Master.vst3\*"; DestDir: "{commoncf64}\VST3\SoraSleep\SoraSleep Master.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\SoraSleep Master"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\SoraSleep Master Help"; Filename: "{app}\Docs\help.html"
Name: "{group}\SoraSleep Master Download Page"; Filename: "{app}\Landing\index.html"
Name: "{group}\Uninstall SoraSleep Master"; Filename: "{uninstallexe}"
Name: "{autodesktop}\SoraSleep Master"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Launch SoraSleep Master"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\SoraSleep\SoraSleep Master.vst3"
