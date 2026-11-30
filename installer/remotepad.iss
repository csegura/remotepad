; RemotePad installer (Inno Setup 6)
; Build with: tools\release.ps1 -Installer   (or ISCC.exe installer\remotepad.iss)
; Requires the Release binaries in build\vs2022-x64\Release.

#ifndef AppVersion
  #define AppVersion "2.0.0-beta"
#endif
; Windows version resources accept numbers only; the beta suffix stays in the displayed name and file name.
#define AppVersionNumeric "2.0.0.0"

#define AppName "RemotePad"
#define AppPublisher "Carlos Segura"
#define AppURL "https://github.com/csegura/remotepad"
#define BuildDir "..\build\vs2022-x64\Release"

[Setup]
AppId={{456635FF-572C-444F-8056-52D8B9A65C08}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}
AppUpdatesURL={#AppURL}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
LicenseFile=..\LICENSE
OutputBaseFilename=RemotePad-Setup-{#AppVersion}
SetupIconFile=..\assets\remotepad.ico
UninstallDisplayIcon={app}\remotepad-gui.exe
UninstallDisplayName={#AppName}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
VersionInfoVersion={#AppVersionNumeric}
VersionInfoProductName={#AppName}

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Crear acceso directo en el escritorio"; GroupDescription: "Accesos directos:"; Flags: unchecked

[Files]
Source: "{#BuildDir}\remotepad-gui.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\remotepad.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\readme.md"; DestDir: "{app}"; Flags: ignoreversion isreadme

[Dirs]
; Working directory of the shortcuts: screenshots and an optional .env live here
; because Program Files is read-only for normal users. Public Documents is writable by all users.
Name: "{commondocs}\{#AppName}\screenshots"

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\remotepad-gui.exe"; WorkingDir: "{commondocs}\{#AppName}"; IconFilename: "{app}\remotepad-gui.exe"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\remotepad-gui.exe"; WorkingDir: "{commondocs}\{#AppName}"; IconFilename: "{app}\remotepad-gui.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\remotepad-gui.exe"; Description: "Iniciar {#AppName}"; WorkingDir: "{commondocs}\{#AppName}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
; Stop a running GUI session before the files are removed.
Filename: "{cmd}"; Parameters: "/c taskkill /IM remotepad-gui.exe /F"; Flags: runhidden; RunOnceId: "StopRemotePadGui"

[Messages]
spanish.WelcomeLabel2=Este asistente instalará [name/ver] en su equipo.%n%nLa aplicación permite dibujar sobre una ventana de Windows desde una tablet o un móvil de la misma red.


