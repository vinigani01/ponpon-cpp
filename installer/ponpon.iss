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
DefaultDirName={localappdata}\Programs\Ponpon
UsePreviousAppDir=no
DefaultGroupName=Ponpon
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename=ponpon-setup
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
CloseApplicationsFilter=PonponNative.exe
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
Name: "{autoprograms}\Ponpon"; Filename: "{app}\PonponNative.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\Ponpon"; Filename: "{app}\PonponNative.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "PonponNative"; ValueData: """{app}\PonponNative.exe"""; Flags: uninsdeletevalue; Tasks: autostart

[Run]
Filename: "{app}\PonponNative.exe"; WorkingDir: "{app}"; Description: "Launch Ponpon"; Flags: nowait postinstall runasoriginaluser skipifsilent

[Code]
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ResultCode: Integer;
begin
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/IM PonponNative.exe /F', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  Result := '';
end;
