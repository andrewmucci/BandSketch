; BandSketch.iss - the recipe Inno Setup follows to make BandSketch-Setup.exe.
;
; Don't run this directly: run build-installer.ps1 (next to this file). It
; makes the Release build first, then calls Inno Setup with the right paths.
;
; What the installer does:
;   - Installs BandSketch.exe (for just you, no admin password needed; you
;     can choose "for all users" instead).
;   - Adds a Start Menu shortcut, and a desktop shortcut if you tick the box.
;   - Puts the free LivingRoom Upright piano in Documents\BandSketch\Instruments
;     (only if it isn't there already, and never removed on uninstall: your
;     instruments and songs are yours).
;   - Adds an uninstaller (Settings > Apps, or the Start Menu).

#define AppName      "BandSketch"
#define AppVersion   "1.14.0"
#define AppExe       "BandSketch.exe"

; These two are passed in by build-installer.ps1:
#ifndef ReleaseDir
  #define ReleaseDir "..\build\BandSketch_artefacts\Release"
#endif
#ifndef DrumKitDir
  #error DrumKitDir isn't set. Run build-installer.ps1 instead of compiling this file directly.
#endif
#ifndef PianoDir
  #error PianoDir isn't set. Run build-installer.ps1 instead of compiling this file directly.
#endif

[Setup]
; A fixed ID, so a newer version installs over this one instead of beside it.
AppId={{6D3F2A1C-8B4E-4C7A-9E51-BA5D5C7E2026}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppName}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
; Install for just you by default (no admin), with an option for everyone.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=Output
OutputBaseFilename={#AppName}-{#AppVersion}-Setup
SetupIconFile=BandSketch.ico
UninstallDisplayIcon={app}\{#AppExe}
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
LicenseFile=Credits.txt

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop shortcut"; GroupDescription: "Shortcuts:"

[Files]
Source: "{#ReleaseDir}\{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "Credits.txt"; DestDir: "{app}"; Flags: ignoreversion
; The piano (sound files and their licence). onlyifdoesntexist = don't overwrite
; yours; uninsneveruninstall = uninstalling BandSketch leaves it in place.
Source: "{#PianoDir}\*"; DestDir: "{userdocs}\BandSketch\Instruments\LivingRoom Upright"; \
    Flags: recursesubdirs createallsubdirs onlyifdoesntexist uninsneveruninstall
; The Acoustic Kit (recorded drums, with its licence), the same way.
Source: "{#DrumKitDir}\*"; DestDir: "{userdocs}\BandSketch\Drum Kits\Acoustic Kit"; \
    Flags: recursesubdirs createallsubdirs onlyifdoesntexist uninsneveruninstall

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; Description: "Start {#AppName} now"; Flags: nowait postinstall skipifsilent
