#define AppName "Snake Arena"
#define AppVersion "2.1.0"
#define AppPublisher "Le Kien"
#define AppURL "https://github.com/lkienkle11/SnakeGameCpp"
#define AppExeName "SnakeGame.exe"

[Setup]
AppId={{8E9F1C2A-3D44-4B55-9A11-5F2B8C1D7E10}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}
AppUpdatesURL={#AppURL}/releases
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
AllowNoIcons=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
MinVersion=6.1sp1
OutputDir=..\dist
OutputBaseFilename=SnakeArena-{#AppVersion}-win64-setup
SetupIconFile=..\assets\icons\app_icon.ico
UninstallDisplayIcon={app}\{#AppExeName}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: checkedonce

[Files]
Source: "..\dist\win-pkg\{#AppExeName}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\dist\win-pkg\assets\*"; DestDir: "{app}\assets"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\dist\win-pkg\*.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExeName}"; IconFilename: "{app}\{#AppExeName}"
Name: "{group}\Uninstall {#AppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExeName}"; IconFilename: "{app}\{#AppExeName}"; Tasks: desktopicon

[Run]
Filename: "netsh"; Parameters: "advfirewall firewall add rule name=""Snake Arena (LAN UDP In)"" dir=in action=allow program=""{app}\{#AppExeName}"" protocol=UDP profile=any"; Flags: runhidden; Check: IsAdminInstallMode
Filename: "netsh"; Parameters: "advfirewall firewall add rule name=""Snake Arena (LAN UDP Out)"" dir=out action=allow program=""{app}\{#AppExeName}"" protocol=UDP profile=any"; Flags: runhidden; Check: IsAdminInstallMode
Filename: "{app}\{#AppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(AppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "netsh"; Parameters: "advfirewall firewall delete rule name=""Snake Arena (LAN UDP In)"""; Flags: runhidden; RunOnceId: "DelFwIn"; Check: IsAdminInstallMode
Filename: "netsh"; Parameters: "advfirewall firewall delete rule name=""Snake Arena (LAN UDP Out)"""; Flags: runhidden; RunOnceId: "DelFwOut"; Check: IsAdminInstallMode
