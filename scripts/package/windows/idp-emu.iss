#ifndef SourceDir
  #error SourceDir must point to the staged release tree
#endif
#ifndef AppVersion
  #error AppVersion must be supplied
#endif
#ifndef OutputDir
  #error OutputDir must be supplied
#endif

[Setup]
AppId={{24E76C43-F23B-4F68-A8E9-A73334043392}
AppName=Iskra Delta Partner Emulator
AppVersion={#AppVersion}
AppPublisher=Iskra Delta Emulator Project
DefaultDirName={autopf}\Iskra Delta Partner Emulator
DefaultGroupName=Iskra Delta Partner Emulator
DisableProgramGroupPage=yes
OutputDir={#OutputDir}
OutputBaseFilename=Iskra-Delta-Partner-{#AppVersion}-Windows-x86_64-Setup
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
SetupIconFile=..\..\..\assets\icons\partner.ico
UninstallDisplayIcon={app}\partner.exe
ChangesEnvironment=no

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[InstallDelete]
; v0.0.2 accidentally installed copies of the build runner's Windows system
; DLLs. Remove those and obsolete pre-flat layouts before installing the clean
; static build. Writable media lives under the user's application-data folder.
Type: files; Name: "{app}\*.dll"
Type: files; Name: "{app}\idp-emu.exe"
Type: filesandordirs; Name: "{app}\bin"
Type: filesandordirs; Name: "{app}\shared"
; Remove README files left by older packages. Release packages intentionally
; contain no README on any supported platform.
Type: files; Name: "{app}\README.md"
Type: files; Name: "{app}\README.txt"
Type: files; Name: "{app}\docs\README.md"
Type: files; Name: "{app}\docs\README.txt"
; Retire the old ambiguously named shortcuts when upgrading an installation.
Type: files; Name: "{autoprograms}\partner.lnk"
Type: files; Name: "{autoprograms}\partnerg.lnk"
Type: files; Name: "{autodesktop}\partner.lnk"
Type: files; Name: "{autodesktop}\partnerg.lnk"
Type: files; Name: "{autoprograms}\partner-classic.lnk"
Type: files; Name: "{autoprograms}\partner-graphical.lnk"
Type: files; Name: "{autodesktop}\partner-classic.lnk"
Type: files; Name: "{autodesktop}\partner-graphical.lnk"
Type: files; Name: "{app}\partner-classic.bat"
Type: files; Name: "{app}\partner-graphical.bat"

[Icons]
Name: "{autoprograms}\partnerp"; Filename: "{app}\partnerp.bat"; WorkingDir: "{app}"; IconFilename: "{app}\partner.exe"
Name: "{autoprograms}\partnerg"; Filename: "{app}\partnerg.bat"; WorkingDir: "{app}"; IconFilename: "{app}\partner.exe"
Name: "{autodesktop}\partnerp"; Filename: "{app}\partnerp.bat"; WorkingDir: "{app}"; IconFilename: "{app}\partner.exe"; Tasks: desktopicon
Name: "{autodesktop}\partnerg"; Filename: "{app}\partnerg.bat"; WorkingDir: "{app}"; IconFilename: "{app}\partner.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create &desktop shortcuts"; GroupDescription: "Additional icons:"; Flags: unchecked

[Run]
Filename: "{app}\partnerp.bat"; WorkingDir: "{app}"; Description: "Launch partnerp"; Flags: nowait postinstall skipifsilent
