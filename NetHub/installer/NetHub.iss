; NetHub Inno Setup Installer Script
; Kredit pembuat: mbektiw.my.id (Muhamad Bekti Wibowo)

#define MyAppName "NetHub"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "mbektiw.my.id (Muhamad Bekti Wibowo)"
#define MyAppURL "https://mbektiw.my.id"
#define MyAppExeName "NetHub.App.exe"
#define MyAppMutex "NetHub_SingleInstance_Mutex"

[Setup]
AppId={{8E7E9C4B-4F7D-4D3C-A8B2-7A9B0F5C1E21}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
AllowNoIcons=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.19041
OutputDir=..\dist
OutputBaseFilename=NetHub-Setup-{#MyAppVersion}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
AppMutex={#MyAppMutex}
CloseApplications=yes
VersionInfoVersion={#MyAppVersion}.0
VersionInfoCompany={#MyAppPublisher}
VersionInfoDescription={#MyAppName} Installer (Download Manager + FTP Server + Hotspot)

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "autostart"; Description: "Jalankan NetHub saat Windows mulai"; GroupDescription: "Opsi Tambahan:"; Flags: unchecked

[Files]
; Aplikasi utama + Windows App SDK self-contained output
Source: "..\out\x64\Release\NetHub.App\*"; DestDir: "{app}"; Excludes: "*.pdb,*.ilk,*.exp,*.lib,*.iobj,*.ipdb"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\out\x64\Release\NetHub.Elevated.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\out\x64\Release\NetHub.BrowserHost.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "com.mbektiw.nethub.chrome.json"; DestDir: "{app}\native-host"; Flags: ignoreversion
Source: "com.mbektiw.nethub.edge.json"; DestDir: "{app}\native-host"; Flags: ignoreversion
; Ekstensi browser, dipasang manual lewat "Load unpacked" selama belum ada di store
Source: "..\extension\*"; DestDir: "{app}\extension"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Registry]
; Native Messaging Host Chrome & Edge
Root: HKLM; Subkey: "Software\Google\Chrome\NativeMessagingHosts\com.mbektiw.nethub"; ValueType: string; ValueData: "{app}\native-host\com.mbektiw.nethub.chrome.json"; Flags: uninsdeletekey
Root: HKLM; Subkey: "Software\Microsoft\Edge\NativeMessagingHosts\com.mbektiw.nethub"; ValueType: string; ValueData: "{app}\native-host\com.mbektiw.nethub.edge.json"; Flags: uninsdeletekey
; Opsional Autostart
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "NetHub"; ValueData: """{app}\{#MyAppExeName}"" --minimized"; Tasks: autostart; Flags: uninsdeletevalue

[Run]
Filename: "{app}\NetHub.Elevated.exe"; Parameters: "firewall add 2121 50000 50100"; Flags: runhidden waituntilterminated
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{app}\NetHub.Elevated.exe"; Parameters: "firewall remove"; Flags: runhidden waituntilterminated; RunOnceId: "RemoveFirewallRules"

[Code]
{ Path di manifest native host mengikuti folder instalasi yang dipilih pengguna. }
procedure FixHostManifest(const FileName: string);
var
  Content: AnsiString;
  Text, AppDir: string;
begin
  if LoadStringFromFile(FileName, Content) then
  begin
    Text := string(Content);
    AppDir := ExpandConstant('{app}');
    StringChangeEx(AppDir, '\', '\\', True);
    StringChangeEx(Text, 'C:\\Program Files\\NetHub', AppDir, True);
    SaveStringToFile(FileName, AnsiString(Text), False);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    FixHostManifest(ExpandConstant('{app}\native-host\com.mbektiw.nethub.chrome.json'));
    FixHostManifest(ExpandConstant('{app}\native-host\com.mbektiw.nethub.edge.json'));
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  DataDir: string;
begin
  if CurUninstallStep = usPostUninstall then
  begin
    DataDir := ExpandConstant('{localappdata}\NetHub');
    if DirExists(DataDir) then
    begin
      if SuppressibleMsgBox('Hapus juga data pengguna NetHub (pengaturan, riwayat download, dan akun FTP) di ' + DataDir + '?', mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES then
      begin
        DelTree(DataDir, True, True, True);
      end;
    end;
  end;
end;
