#define AppName "VarrangerPC"
#define AppVersion "0.1.0"
[Setup]
AppId={{A75BD92C-8D2C-4BF5-B419-2D3D00A63127}
AppName={#AppName}
AppVersion={#AppVersion}
DefaultDirName={autopf}\VarrangerPC
DefaultGroupName={#AppName}
OutputDir=output
OutputBaseFilename=VarrangerPC-Setup
ArchitecturesInstallIn64BitMode=x64
Compression=lzma2
SolidCompression=yes
PrivilegesRequired=lowest
[Files]
Source: "..\build\VarrangerPC_artefacts\Release\VarrangerPC.exe"; DestDir: "{app}"; Flags: ignoreversion
[Icons]
Name: "{autoprograms}\VarrangerPC"; Filename: "{app}\VarrangerPC.exe"
Name: "{autodesktop}\VarrangerPC"; Filename: "{app}\VarrangerPC.exe"
