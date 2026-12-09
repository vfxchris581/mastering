; AURUM Master — Windows installer (Inno Setup 6)
;   ISCC.exe /DAppVersion=1.0.0 /DBuildDir=<...\AurumMaster_artefacts\Release> AurumMaster.iss

#define AppName "AURUM Master"
#define AppPublisher "VFX Audio"
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\..\build\AurumMaster_artefacts\Release"
#endif

[Setup]
AppId={{6E0B2C61-6B7E-4E43-9C55-2A3F0E9B7A11}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL=https://github.com/vfxchris581/mastering
DefaultDirName={autopf}\{#AppPublisher}\{#AppName}
DefaultGroupName={#AppPublisher}
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
PrivilegesRequired=admin
OutputBaseFilename=AURUM-Master-{#AppVersion}-Windows-x64-Setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\AURUM Master.exe
MinVersion=10.0

[Types]
Name: "full"; Description: "Standalone application and VST3 plug-in"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "standalone"; Description: "AURUM Master standalone application"; Types: full custom
Name: "vst3"; Description: "VST3 plug-in (C:\Program Files\Common Files\VST3)"; Types: full custom

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Components: standalone; Flags: unchecked

[Files]
Source: "{#BuildDir}\Standalone\AURUM Master.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "{#BuildDir}\VST3\AURUM Master.vst3\*"; DestDir: "{commoncf64}\VST3\AURUM Master.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\AURUM Master.exe"; Components: standalone
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\AURUM Master.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\AURUM Master.exe"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent; Components: standalone

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\AURUM Master.vst3"
