#ifndef AppVersion
  #define AppVersion "0.1.0"
#endif

#ifndef BuildDir
  #define BuildDir "..\build"
#endif

#ifndef OutputDir
  #define OutputDir "..\dist"
#endif

[Setup]
AppId={{7A6D4E52-3F8B-4B9E-A82C-9E5C1D2B4F01}
AppName=Ponpon
AppVersion={#AppVersion}
AppPublisher=Ponpon
DefaultDirName={autopf}\Ponpon
DefaultGroupName=Ponpon
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename=ponpon-setup
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no
UninstallDisplayIcon={app}\PonponNative.exe
#ifdef IconFile
SetupIconFile={#IconFile}
#endif

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "autostart"; Description: "Launch Ponpon automatically when Windows starts"; GroupDescription: "Startup:"

[Files]
Source: "{#BuildDir}\PonponNative.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\shaders\ponpon.hlsl"; DestDir: "{app}\shaders"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Ponpon"; Filename: "{app}\PonponNative.exe"
Name: "{autodesktop}\Ponpon"; Filename: "{app}\PonponNative.exe"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "PonponNative"; ValueData: """{app}\PonponNative.exe"""; Flags: uninsdeletevalue; Tasks: autostart

[Run]
Filename: "{app}\PonponNative.exe"; Description: "Launch Ponpon"; Flags: nowait postinstall skipifsilent
