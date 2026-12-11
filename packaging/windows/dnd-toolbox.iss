; DnD Toolbox setup for Windows (#411), built by the release workflow with Inno Setup 6:
;   iscc /DAppVersion=0.53.0 /DSourceDir=<staged "DnD Toolbox" folder> /DOutputDir=<dir> packaging\windows\dnd-toolbox.iss
; Per user, no admin: installs to %LOCALAPPDATA%\Programs\DnD Toolbox, where the app can update itself in place.
; Start menu entry always; desktop shortcut and launching at the end are ticked boxes. The uninstaller asks whether
; to delete the settings and app data too (default keep); the vault is never touched.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\stage\DnD Toolbox"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\dist"
#endif

[Setup]
AppId={{6C1B9E52-3F0A-4C7E-9B7D-2A4F5E8D1C33}
AppName=DnD Toolbox
AppVersion={#AppVersion}
AppVerName=DnD Toolbox {#AppVersion}
AppPublisher=DnD Toolbox
AppPublisherURL=https://github.com/MrPTowers/dnd-app
AppSupportURL=https://github.com/MrPTowers/dnd-app/issues
AppUpdatesURL=https://github.com/MrPTowers/dnd-app/releases
DefaultDirName={localappdata}\Programs\DnD Toolbox
; The folder is fixed: the uninstaller removes it whole (self-updates add files it never installed).
DisableDirPage=yes
DefaultGroupName=DnD Toolbox
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename=DnD-Toolbox-{#AppVersion}-windows-setup
SetupIconFile=..\icons\dnd-toolbox.ico
UninstallDisplayIcon={app}\DND-App.exe
UninstallDisplayName=DnD Toolbox
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\DnD Toolbox"; Filename: "{app}\DND-App.exe"
Name: "{autodesktop}\DnD Toolbox"; Filename: "{app}\DND-App.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\DND-App.exe"; Description: "Launch DnD Toolbox"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; Everything in the program folder, including files a self-update added and its leftover "*.old-update" files.
Type: filesandordirs; Name: "{app}"

[Code]
// Asked at the end of uninstalling: the settings and app data (default: keep them).
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Data: String;
begin
  if (CurUninstallStep = usPostUninstall) and not UninstallSilent then begin
    Data := ExpandConstant('{userappdata}\dnd-app');
    if DirExists(Data) then
      if MsgBox('Also delete your DnD Toolbox settings and app data?' + #13#10 + #13#10 +
                'This is ' + Data + ' (settings, the session in progress, spell lists). Your Obsidian vault and ' +
                'everything in it is never touched. Keep them if you might install DnD Toolbox again.',
                mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
        DelTree(Data, True, True, True);
  end;
end;
