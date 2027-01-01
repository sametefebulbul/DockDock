; DockDock Windows installer (Inno Setup 6)
; Per-user install, no UAC prompt: {localappdata}\Programs\DockDock

#ifndef SourceDir
  #define SourceDir "../../dist/DockDock"
#endif
#ifndef AppVersion
  #define AppVersion "0.1.0"
#endif

[Setup]
AppId={{6C7D2B4E-4F1A-4A8E-9E2B-7D0D0C0C1A11}
AppName=DockDock
AppVersion={#AppVersion}
AppPublisher=DockDock
VersionInfoVersion={#AppVersion}.0
VersionInfoProductName=DockDock
VersionInfoProductVersion={#AppVersion}
DefaultDirName={localappdata}\Programs\DockDock
DefaultGroupName=DockDock
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=../../dist
OutputBaseFilename=DockDock-Setup
SetupIconFile=../assets/dockdock.ico
UninstallDisplayIcon={app}\dockdock.exe
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no
SetupLogging=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
#if FileExists(AddBackslash(CompilerPath) + "Languages\Turkish.isl")
Name: "turkish"; MessagesFile: "compiler:Languages\Turkish.isl"
#endif

[CustomMessages]
english.AutostartTask=Start DockDock when Windows starts
english.LaunchDockDock=Launch DockDock
#if FileExists(AddBackslash(CompilerPath) + "Languages\Turkish.isl")
turkish.AutostartTask=DockDock'u Windows başlatıldığında başlat
turkish.LaunchDockDock=DockDock'u başlat
#endif

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "autostart"; Description: "{cm:AutostartTask}"; GroupDescription: "Startup"; Flags: checkedonce

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\DockDock"; Filename: "{app}\dockdock.exe"; WorkingDir: "{app}"
Name: "{group}\{cm:UninstallProgram,DockDock}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\DockDock"; Filename: "{app}\dockdock.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "DockDock"; ValueData: """{app}\dockdock.exe"""; Flags: uninsdeletevalue; Tasks: autostart

[Run]
Filename: "{app}\dockdock.exe"; Description: "{cm:LaunchDockDock}"; Flags: nowait postinstall skipifsilent
