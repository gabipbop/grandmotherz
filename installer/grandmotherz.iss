; Installateur Windows de GRANDMOTHERZ (VST3), compilé par .github/workflows/windows.yml.
; ISCC /DAppVersion=x.y.z /DVst3Dir=<dossier Grandmotherz.vst3> grandmotherz.iss
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

[Setup]
AppId={{6F1B2C3D-9A4E-4B7F-8C21-5D0E7A9B3F42}
AppName=GRANDMOTHERZ
AppVersion={#AppVersion}
AppPublisher=Raw Powa Studio
DefaultDirName={commoncf64}\VST3\Grandmotherz.vst3
DisableDirPage=yes
DisableProgramGroupPage=yes
UninstallFilesDir={commonpf64}\GRANDMOTHERZ
UninstallDisplayName=GRANDMOTHERZ
OutputBaseFilename=GRANDMOTHERZ-Setup-{#AppVersion}
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern

[Languages]
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "{#Vst3Dir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
