; Inno Setup 6 Script for PreVerb v1.0.0 (Windows 64-bit)

#define MyAppName "PreVerb"
#define MyAppVersion "2.0.0"
#define MyAppPublisher "PreVerb"
#define MyAppExeName "PreVerb.exe"

[Setup]
AppId={{8F3B6D1A-2C4E-4B9A-9D7E-5A1C3E8F2B04}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
LicenseFile=..\LICENSE
OutputDir=..\release
OutputBaseFilename=PreVerb-Setup-v{#MyAppVersion}-win64
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#MyAppName} {#MyAppVersion}

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "Full installation (VST3 + Standalone)"
Name: "vst3only"; Description: "VST3 plugin only"
Name: "custom"; Description: "Custom installation"; Flags: iscustom

[Components]
Name: "vst3"; Description: "PreVerb VST3 Plugin (64-bit, for FL Studio & VST3 hosts)"; Types: full vst3only custom; Flags: fixed
Name: "standalone"; Description: "PreVerb Standalone App (64-bit)"; Types: full custom

[Files]
Source: "..\build\PreVerb_artefacts\Release\VST3\PreVerb.vst3\*"; DestDir: "{commoncf64}\VST3\PreVerb.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\PreVerb_artefacts\Release\Standalone\PreVerb.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Components: standalone
Name: "{group}\Uninstall {#MyAppName}"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Launch PreVerb Standalone"; Components: standalone; Flags: nowait postinstall skipifsilent unchecked
