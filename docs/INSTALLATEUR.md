# Installateur Windows de VLCAD

## Fabriquer l'installateur (poste de développement)

Prérequis, une seule fois :
- la compilation habituelle fonctionne (`build_windows.bat`) ;
- **Inno Setup 6.3 ou plus récent** (gratuit) : `winget install JRSoftware.InnoSetup`, ou https://jrsoftware.org/isdl.php

À chaque version :

```
.\build_windows.bat
.\package_windows.bat
```

Le script :
1. rassemble dans `dist\VLCAD` le programme et tout ce dont il a besoin : bibliothèques Qt et OpenCASCADE, plugins Qt (affichage, images), runtime Visual C++ (le PC du testeur n'a rien à installer à part VLCAD) ;
2. lance un **auto-test** (`vlcad.exe --selftest`) depuis ce dossier, avec un PATH réduit au système : si une bibliothèque manque, le script s'arrête avec un message au lieu de produire un installateur qui ne marcherait pas chez le testeur ;
3. produit `dist\VLCAD-Setup-<version>.exe` (par exemple `VLCAD-Setup-alpha-0.06.exe`) et une archive portable `dist\VLCAD-<version>-portable.zip`.

Le détail de l'auto-test est écrit dans `dist\autotest.txt`.

## Côté testeur

- **Première installation** : double-clic sur `VLCAD-Setup-….exe`, « Oui » à la demande d'autorisation de Windows (installation dans Program Files). D'abord le choix de la langue (français, anglais, allemand, espagnol, italien ; la langue de Windows est présélectionnée) : elle sert à l'installateur et devient la langue de VLCAD (réglage `HKCU\Software\VLCAD\VLCAD\ui\language`). Ensuite une seule page : le dossier d'installation, `C:\Program Files\VLCAD` par défaut, modifiable avec « Parcourir » (autre disque par exemple), puis « Installer ». Raccourcis sur le bureau et dans le menu Démarrer, VLCAD se lance à la fin.
- Si le dossier choisi contient déjà d'autres fichiers (ou si c'est la racine d'un disque, `D:\`), l'installateur le signale et ajoute un sous-dossier `VLCAD` : les mises à jour ne suppriment jamais que les fichiers du programme.
- **Mise à jour** : il reçoit le nouvel installateur et fait exactement pareil (« Oui » à Windows), sans aucune page (langue précédente reprise ; une langue choisie ensuite dans VLCAD, Aide > Langue, n'est pas écrasée) : l'installateur reconnaît VLCAD (identifiant fixe), garde le dossier choisi la première fois, ferme VLCAD s'il est ouvert, remplace le programme, puis le relance.
- Une ancienne installation « dans le profil » (alpha 0.06 / 0.07, `%LOCALAPPDATA%\Programs\VLCAD`) est désinstallée automatiquement, pour ne pas avoir deux VLCAD. Ses tarifs et devis enregistrés (`%APPDATA%\VLCAD`) sont conservés.
- **Désinstallation** : Paramètres Windows > Applications > VLCAD. Les tarifs et devis restent dans `%APPDATA%\VLCAD`.

## À savoir

- L'installateur n'est pas signé numériquement : Windows SmartScreen peut afficher « Windows a protégé votre ordinateur ». Le testeur clique sur « Informations complémentaires » puis « Exécuter quand même ». Pour supprimer cet avertissement, il faudrait un certificat de signature de code (payant).
- VLCAD et son installateur sont 64 bits uniquement (le programme refuse de compiler en 32 bits).
- Ne jamais changer la ligne `AppId` de `installer\vlcad.iss` : c'est elle qui permet la mise à jour d'une version par la suivante.
- Le numéro de version vient de `CMakeLists.txt` (`VLCAD_VERSION_LABEL` et `project(VLCAD VERSION …)`).
