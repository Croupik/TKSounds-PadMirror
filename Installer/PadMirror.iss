; TKSounds PadMirror - Windows installer (Inno Setup 6).
; Build it with Installer\build_installer.ps1 (builds the plugin, then runs ISCC with the version from CMakeLists.txt):
;   ISCC.exe /DAppVersion=0.1.0 Installer\PadMirror.iss
; Output: Installer\Output\TKSounds_PadMirror_<version>_Setup.exe
;
; AppId is the permanent installation id (updates, uninstall) - never change it after a release.

#ifndef AppVersion
  #define AppVersion "0.1.0"
#endif
#define Name "TKSounds PadMirror"
#define Src "..\build\PadMirror_artefacts\Release"

[Setup]
AppId={{E2307545-01FA-4905-AB7E-DFCF2F3D34CB}
AppName={#Name}
AppVersion={#AppVersion}
AppPublisher=TKSounds
AppPublisherURL=https://github.com/Croupik/TKSounds-PadMirror
AppSupportURL=https://github.com/Croupik/TKSounds-PadMirror/issues
DefaultDirName={commonpf64}\TKSounds\PadMirror
DefaultGroupName=TKSounds
DisableProgramGroupPage=yes
LicenseFile=..\LICENSE
OutputDir=Output
OutputBaseFilename=TKSounds_PadMirror_{#AppVersion}_Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern
UninstallDisplayName={#Name} {#AppVersion}
UninstallDisplayIcon={app}\Standalone\TKSounds PadMirror.exe
CloseApplications=yes
; the FL Studio script goes to the documents of the user running the installer (an admin install by that user)
UsedUserAreasWarning=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "polish";  MessagesFile: "compiler:Languages\Polish.isl"

[Types]
Name: "full";   Description: "VST3 plugin, Standalone app and FL Studio script"
Name: "vst3";   Description: "VST3 plugin only"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "plugin";     Description: "TKSounds PadMirror (VST3)";                        Types: full vst3 custom; Flags: fixed
Name: "standalone"; Description: "TKSounds PadMirror Standalone (no DAW needed)";    Types: full
Name: "flscript";   Description: "FL Studio controller script (Play on the EP-133 starts FL recording)"; Types: full

[Files]
; VST3 goes to the shared Common Files\VST3 folder, where every host looks for plugins
Source: "{#Src}\VST3\TKSounds PadMirror.vst3\*"; DestDir: "{commoncf64}\VST3\TKSounds PadMirror.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: plugin
Source: "{#Src}\Standalone\TKSounds PadMirror.exe"; DestDir: "{app}\Standalone"; Flags: ignoreversion; Components: standalone
Source: "..\Tools\FL\TKSounds EP-133\*"; DestDir: "{userdocs}\Image-Line\FL Studio\Settings\Hardware\TKSounds EP-133"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: flscript
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.pl.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\TKSounds PadMirror"; Filename: "{app}\Standalone\TKSounds PadMirror.exe"; Components: standalone
Name: "{group}\Uninstall TKSounds PadMirror"; Filename: "{uninstallexe}"

[Run]
Filename: "https://github.com/Croupik/TKSounds-PadMirror#readme"; Description: "Open the user guide (README)"; Flags: postinstall shellexec skipifsilent unchecked
