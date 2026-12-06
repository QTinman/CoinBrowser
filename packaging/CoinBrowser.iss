; CoinBrowser installer (Inno Setup 6). Built by packaging\Build-Installer.ps1,
; which stages the program and its libraries in packaging\stage first.
;
; Per-user install, no administrator rights: the program goes to
; %LOCALAPPDATA%\Programs\CoinBrowser. CoinBrowser keeps its data in the folder
; it is started from (coinhistory.db, crypto_*.json, files\), so the shortcuts
; start it in Documents\CoinBrowser. Program and data are apart: an update or an
; uninstall replaces the program and never touches the database.

#ifndef AppVersion
  #define AppVersion "0.1.1"
#endif

[Setup]
AppId={{7D74545D-3790-404A-9E26-291F452F5C75}
AppName=CoinBrowser
AppVersion={#AppVersion}
AppVerName=CoinBrowser {#AppVersion}
AppPublisher=QTinman
AppPublisherURL=https://github.com/QTinman/CoinBrowser
VersionInfoVersion={#AppVersion}
DefaultDirName={localappdata}\Programs\CoinBrowser
DisableDirPage=auto
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=dist
OutputBaseFilename=CoinBrowser-Setup-{#AppVersion}
SetupIconFile=..\icons\c_black.ico
UninstallDisplayIcon={app}\coinbrowser.exe
UninstallDisplayName=CoinBrowser
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; an update closes a running CoinBrowser first, so its files can be replaced
CloseApplications=yes

[Tasks]
Name: "desktopicon"; Description: "Create a desktop icon"

[Dirs]
; the data folder stays when CoinBrowser is uninstalled
Name: "{userdocs}\CoinBrowser"; Flags: uninsneveruninstall

[Files]
Source: "stage\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{autoprograms}\CoinBrowser"; Filename: "{app}\coinbrowser.exe"; WorkingDir: "{userdocs}\CoinBrowser"; Comment: "Cryptocurrency tool for Freqtrade"
Name: "{autodesktop}\CoinBrowser"; Filename: "{app}\coinbrowser.exe"; WorkingDir: "{userdocs}\CoinBrowser"; Comment: "Cryptocurrency tool for Freqtrade"; Tasks: desktopicon

[Run]
Filename: "{app}\coinbrowser.exe"; WorkingDir: "{userdocs}\CoinBrowser"; Description: "Start CoinBrowser"; Flags: nowait postinstall skipifsilent
