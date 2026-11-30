# AppImage Linux de VLCAD

Un seul fichier, `VLCAD-<version>-x86_64.AppImage`, qui contient VLCAD avec Qt, OpenCASCADE et leurs
bibliothèques. Le testeur n'installe rien.

## Fabriquer l'AppImage (sur votre PC)

```
./package_linux.sh
```

Le script :
1. lance `build_linux.sh` (compilation incrémentale + tests) : pas d'AppImage si un test échoue ;
2. télécharge une seule fois `linuxdeploy` et son module Qt depuis GitHub (dossier `tools/linux`) ;
3. rassemble VLCAD et ses dépendances, puis produit `dist/VLCAD-<version>-x86_64.AppImage` ;
4. lance l'auto-test **de l'AppImage elle-même** (`--selftest`, rapport dans `dist/autotest-linux.txt`).

Paquets nécessaires en plus de ceux de la compilation : `curl` et `qmake6`
(Fedora : `qt6-qtbase-devel`, déjà installé pour compiler ; Ubuntu : `qmake6`).
Journal détaillé en cas de problème : `dist/linuxdeploy.log`.

## Côté testeur

1. Enregistrer le fichier (par exemple dans `~/Applications`).
2. Une seule fois : clic droit > Propriétés > Permissions > « Exécutable » (ou `chmod +x VLCAD-*.AppImage`).
3. Double-clic : VLCAD se lance. Un fichier STEP passé en argument (ou glissé sur l'AppImage) est ouvert.

Mise à jour : remplacer l'ancien fichier par le nouveau. Les tarifs et devis sont dans `~/.local/share/VLCAD`
et sont conservés.

## À savoir

- L'AppImage fonctionne sur les distributions **aussi récentes ou plus récentes** que celle qui l'a fabriquée
  (elle utilise la bibliothèque C et C++ du système). Fabriquée sur Fedora 44, elle demande une distribution
  de 2026. Pour toucher des distributions plus anciennes, il faut la fabriquer sur la plus ancienne visée
  (par exemple dans une machine virtuelle Ubuntu 24.04).
- La vue 3D passe par X11 : sous Wayland (KDE, GNOME), XWayland est utilisé automatiquement ; il est présent
  par défaut sur ces bureaux.
- Le lanceur de l'AppImage n'a pas besoin de l'ancien paquet FUSE 2 (runtime « type 2 » statique).
  Si l'AppImage refuse de démarrer à cause de FUSE, la lancer avec `--appimage-extract-and-run`.
