# Dépendances

| Bibliothèque | Rôle | Licence | Obligation de redistribution |
|---|---|---|---|
| Qt 6 (Core, Gui, Widgets, Test), ≥ 6.4 | Interface, threads, JSON des tarifs, PDF des devis (QPdfWriter), tests | LGPLv3 | Liaison dynamique, fournir les licences, permettre le remplacement des DLL |
| Open CASCADE Technology | Noyau géométrique, STEP, XDE (noms d'assemblage), cotes 3D | LGPL 2.1 + exception | Fournir la licence, mentionner l'usage |
| vcpkg (Windows) | Gestion des dépendances (outil de build) | MIT | Aucune |

Modules OpenCASCADE utilisés : Foundation, ModelingData, ModelingAlgorithms (booléens, suppression de faces, mesures, projection HLR), DataExchange (STEP / STL, XDE), ApplicationFramework (OCAF, requis par XDE), Visualization (vue 3D, PrsDim). Les bibliothèques de l'outil de test « Draw » sont exclues de l'édition de liens.

Licence prévue du projet : GPLv3 (à confirmer).

## Windows
`build_windows.bat` : Visual Studio 2022, CMake ≥ 3.25, vcpkg (`VCPKG_ROOT`). vcpkg compile Qt et OpenCASCADE la première fois (`vcpkg.json`).

## Linux
`build_linux.sh` utilise les paquets du système :
- Fedora : `sudo dnf install cmake ninja-build gcc-c++ qt6-qtbase-devel opencascade-devel zlib-devel`
- Ubuntu / Debian : `sudo apt install cmake ninja-build g++ qt6-base-dev libxkbcommon-dev libtbb-dev libfreeimage-dev zlib1g-dev libocct-foundation-dev libocct-modeling-data-dev libocct-modeling-algorithms-dev libocct-data-exchange-dev libocct-ocaf-dev libocct-visualization-dev occt-misc`

Vérifié : Ubuntu 24.04 (Qt 6.4.2, OpenCASCADE 7.6.3). Fedora KDE : liste de paquets non encore essayée.

Prévues dans les phases suivantes (non intégrées) : PlaneGCS ou SolveSpace libslvs (contraintes), lib3mf, QXlsx.
