; Installateur Windows de VLCAD (Inno Setup 6.3 ou plus récent).
; Ne pas compiler à la main : package_windows.bat prépare les fichiers et passe la version.
;
; Comportement voulu pour un utilisateur non informaticien :
;  - première installation : une seule page, le choix du dossier (Program Files par défaut, modifiable
;    pour changer de disque), puis « Installer ». Droits administrateur demandés (Program Files) ;
;  - si VLCAD est déjà installé : mise à jour au même endroit sans aucune question, VLCAD est fermé s'il est ouvert,
;    les anciens fichiers du programme sont supprimés (les tarifs et devis, rangés ailleurs, sont conservés) ;
;  - à la fin, VLCAD se lance.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef AppLabel
  #define AppLabel "dev"
#endif
#ifndef FileLabel
  #define FileLabel "dev"
#endif
#ifndef DistDir
  #define DistDir "..\dist\VLCAD"
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif

[Setup]
; Identifiant FIXE : c'est lui qui fait qu'une nouvelle version met à jour l'ancienne. Ne jamais le changer.
AppId={{8E4B7C2A-5D1F-4A9E-B3C6-2F7D9A1E4B58}
AppName=VLCAD
AppVersion={#AppVersion}
AppVerName=VLCAD {#AppLabel}
AppPublisher=VLCAD
VersionInfoVersion={#AppVersion}.0
VersionInfoProductTextVersion={#AppLabel}
DefaultDirName={autopf}\VLCAD
UsePreviousAppDir=yes
; Page de choix du dossier : affichée à la première installation, sautée lors d'une mise à jour.
DisableDirPage=auto
DisableProgramGroupPage=yes
DisableReadyPage=yes
DisableWelcomePage=yes
; Installation dans Program Files (C:\Program Files\VLCAD) : droits administrateur.
; Les tarifs et devis restent dans le profil de chaque utilisateur (AppData), ils ne sont jamais touchés.
PrivilegesRequired=admin
; 64 bits uniquement (VLCAD est compilé en x64 : pas de limite à 4 Go de mémoire).
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
; VLCAD ouvert pendant une mise à jour : fermé automatiquement (gestionnaire de redémarrage de Windows).
CloseApplications=force
RestartApplications=no
OutputDir={#OutputDir}
OutputBaseFilename=VLCAD-Setup-{#FileLabel}
SetupIconFile=..\src\resources\icons\vlcad.ico
UninstallDisplayIcon={app}\vlcad.exe
; Associations de fichiers (.vlcad, « Ouvrir avec » pour STEP / STL) : Windows est prévenu du changement.
ChangesAssociations=yes
UninstallDisplayName=VLCAD
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"

[InstallDelete]
; Mise à jour propre : on retire l'ancienne version du programme avant de copier la nouvelle
; (une bibliothèque qui n'existe plus ne doit pas rester dans le dossier).
; Uniquement les fichiers du programme (jamais « {app}\* ») : le dossier est choisi par l'utilisateur.
Type: files; Name: "{app}\vlcad.exe"
Type: files; Name: "{app}\*.dll"
Type: files; Name: "{app}\qt.conf"
Type: filesandordirs; Name: "{app}\platforms"
Type: filesandordirs; Name: "{app}\imageformats"
Type: filesandordirs; Name: "{app}\styles"
Type: filesandordirs; Name: "{app}\generic"
Type: filesandordirs; Name: "{app}\networkinformation"
Type: filesandordirs; Name: "{app}\tls"
Type: filesandordirs; Name: "{app}\iconengines"
Type: filesandordirs; Name: "{app}\translations"

[Files]
Source: "{#DistDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\VLCAD"; Filename: "{app}\vlcad.exe"
Name: "{autodesktop}\VLCAD"; Filename: "{app}\vlcad.exe"

[Registry]
; Projets VLCAD : double-clic sur un .vlcad -> VLCAD. Clés retirées à la désinstallation.
Root: HKA; Subkey: "Software\Classes\.vlcad"; ValueType: string; ValueName: ""; ValueData: "VLCAD.Projet"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\VLCAD.Projet"; ValueType: string; ValueName: ""; ValueData: "Projet VLCAD"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\VLCAD.Projet\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\vlcad.exe,0"
Root: HKA; Subkey: "Software\Classes\VLCAD.Projet\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\vlcad.exe"" ""%1"""
; STEP / STL : VLCAD proposé dans « Ouvrir avec », sans prendre la place du programme déjà associé.
Root: HKA; Subkey: "Software\Classes\VLCAD.Modele3D"; ValueType: string; ValueName: ""; ValueData: "Modèle 3D"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\VLCAD.Modele3D\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\vlcad.exe,0"
Root: HKA; Subkey: "Software\Classes\VLCAD.Modele3D\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\vlcad.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\.step\OpenWithProgids"; ValueType: string; ValueName: "VLCAD.Modele3D"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.stp\OpenWithProgids"; ValueType: string; ValueName: "VLCAD.Modele3D"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.stl\OpenWithProgids"; ValueType: string; ValueName: "VLCAD.Modele3D"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.obj\OpenWithProgids"; ValueType: string; ValueName: "VLCAD.Modele3D"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.3mf\OpenWithProgids"; ValueType: string; ValueName: "VLCAD.Modele3D"; ValueData: ""; Flags: uninsdeletevalue

[Run]
Filename: "{app}\vlcad.exe"; Description: "Lancer VLCAD"; Flags: nowait postinstall

[Code]
const
  OldUserUninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{8E4B7C2A-5D1F-4A9E-B3C6-2F7D9A1E4B58}_is1';

// Dossier choisi : ni la racine d'un disque, ni un dossier qui contient déjà autre chose que VLCAD.
// Dans ces cas on installe dans un sous-dossier « VLCAD » (les mises à jour ne toucheront jamais d'autres fichiers).
function NextButtonClick(CurPageID: Integer): Boolean;
var
  Dir: String;
  FindRec: TFindRec;
  NotEmpty: Boolean;
begin
  Result := True;
  if CurPageID <> wpSelectDir then Exit;
  Dir := RemoveBackslashUnlessRoot(WizardDirValue);
  if FileExists(AddBackslash(Dir) + 'vlcad.exe') then Exit;
  NotEmpty := False;
  if DirExists(Dir) then
    if FindFirst(AddBackslash(Dir) + '*', FindRec) then
    try
      repeat
        if (FindRec.Name <> '.') and (FindRec.Name <> '..') then NotEmpty := True;
      until NotEmpty or not FindNext(FindRec);
    finally
      FindClose(FindRec);
    end;
  if (Length(RemoveBackslash(Dir)) <= 2) or NotEmpty then
  begin
    WizardForm.DirEdit.Text := AddBackslash(Dir) + 'VLCAD';
    MsgBox('Ce dossier contient déjà d''autres fichiers (ou c''est la racine d''un disque).' + #13#10 +
           'VLCAD sera installé dans son propre sous-dossier :' + #13#10#13#10 + WizardForm.DirEdit.Text,
           mbInformation, MB_OK);
    Result := False;
  end;
end;

// Une ancienne version installée « pour l'utilisateur seul » (alpha 0.06 / 0.07, dans AppData) est désinstallée
// en silence, pour ne pas garder deux VLCAD et deux raccourcis. Les tarifs et devis ne sont pas concernés.
procedure CurStepChanged(CurStep: TSetupStep);
var
  Uninst: String;
  Code: Integer;
begin
  if CurStep <> ssInstall then Exit;
  if RegQueryStringValue(HKCU, OldUserUninstallKey, 'QuietUninstallString', Uninst) or
     RegQueryStringValue(HKCU, OldUserUninstallKey, 'UninstallString', Uninst) then
  begin
    if Pos('/VERYSILENT', Uppercase(Uninst)) = 0 then Uninst := Uninst + ' /VERYSILENT';
    Exec('cmd.exe', '/C "' + Uninst + ' /SUPPRESSMSGBOXES /NORESTART"', '', SW_HIDE, ewWaitUntilTerminated, Code);
  end;
end;
