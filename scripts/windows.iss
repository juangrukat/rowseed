[Setup]
AppName=Rowseed
AppVersion=2.10.0
DefaultDirName={localappdata}\Programs\Rowseed
PrivilegesRequired=lowest
OutputDir=..\build\windows
OutputBaseFilename=Rowseed-2.10.0-windows-x64
SetupIconFile=..\resources\images\icons\rowseed.ico
UninstallDisplayIcon={app}\Rowseed.exe
ArchitecturesAllowed=x64compatible
Compression=lzma2
[Files]
Source: "..\build\windows\dist\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"
Source: "..\NOTICE"; DestDir: "{app}"
[Icons]
Name: "{autoprograms}\Rowseed"; Filename: "{app}\Rowseed.exe"
