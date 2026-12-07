# Contribuer à VLCAD

*[English version](CONTRIBUTING.md)*

VLCAD est un logiciel de CAO mécanique libre (GPL-3.0 ou ultérieure), développé à deux pour l'instant. **Toute aide
le fait avancer** : un signalement de bogue avec un fichier qui montre le problème, une correction de traduction,
un essai sur Mac, une nouvelle fonction. Vous pouvez aussi **forker** VLCAD et l'emmener dans votre propre
direction (voir [NOTICE.md](NOTICE.md) pour le nom et le logo).

## Comment aider

- **L'utiliser et signaler les problèmes** : ouvrez un ticket (modèle « Bug report ») avec les étapes, le résultat
  attendu et obtenu, votre système et la version de VLCAD (Aide > À propos) et, si possible, le fichier (STEP, STL,
  `.vlcad`).
- **Proposer des fonctions** : modèle « Feature request ». Expliquez le besoin (ce que vous faites aujourd'hui dans
  SolidWorks, CATIA, FreeCAD…), pas seulement le bouton souhaité.
- **Traductions** : français, anglais, allemand, espagnol et italien sont inclus. L'allemand, l'espagnol et
  l'italien n'ont pas encore été relus par des personnes dont c'est la langue : les corrections sont très
  bienvenues (modèle « Translation », ou directement une demande de fusion sur `src/resources/i18n/<langue>.json`).
  Une nouvelle langue aussi.
- **Code** : corriger un bogue, améliorer une fonction, ajouter un test. La feuille de route est dans
  [README.fr.md](README.fr.md#fonctions-prévues) ; pour un gros morceau, ouvrez d'abord un ticket pour vous mettre
  d'accord sur la méthode avant d'y passer du temps.

## Compiler

- **Linux** : `./build_linux.sh` (il liste les paquets à installer). Ubuntu 24.04 ou équivalent.
- **Windows** : Visual Studio 2022, CMake, vcpkg (`VCPKG_ROOT` défini), puis `build_windows.bat`.
- **macOS** : outils en ligne de commande Xcode, CMake, Ninja, vcpkg, puis `./build_macos.sh`.
- Tests : `ctest --test-dir <dossier de compilation> --output-on-failure` (toutes les suites doivent passer).
- Plus de détails : [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md).

## Organisation du code

| Dossier | Contenu |
|---|---|
| `src/geom` | géométrie (Open CASCADE) : fonctions, esquisses, mesures, import / export — sans Qt |
| `src/core` | petits outils communs (expressions, langues, commandes) |
| `src/ui` | interface Qt : fenêtre principale, vue 3D, éditeur d'esquisse, dialogues |
| `src/project`, `src/quote`, `src/ai` | fichiers `.vlcad`, devis, assistants IA |
| `tests` | suites Qt Test, lancées par CTest |
| `src/resources/i18n` | catalogues de traduction |

## Règles

- **C++20**, Qt 6, Open CASCADE ; suivez le style du code voisin (indentation de 4 espaces, accolades sur la même
  ligne, noms en `camelCase`, commentaires qui expliquent le *pourquoi*).
- **Les textes de l'interface** sont écrits en français dans les sources et marqués `vt("…")` (`tr("…")` /
  `trf("…", {…})` dans `src/geom`). Chaque nouveau texte demande ses 4 traductions :
  `python3 tools/i18n/i18n.py missing en` les liste, `python3 tools/i18n/i18n.py check` doit être vert (il tourne
  aussi dans CTest). Si vous ne pouvez pas traduire une langue, dites-le dans la demande de fusion : nous la
  compléterons.
- **Tests** : une nouvelle fonction ou une correction s'accompagne d'un test quand elle peut être testée sans
  l'interface.
- **Un sujet par demande de fusion**, une description claire, des captures pour les changements d'interface.
- **Dépendances** : pas de nouvelle bibliothèque sans en discuter d'abord ; elle doit être compatible avec la
  GPL-3.0 et utilisable en bibliothèque séparée (dynamique). Les modules Qt disponibles seulement sous GPL ou sous
  licence commerciale (Qt Charts…) ne sont pas utilisés.
- **Accord de contribution** : votre première demande de fusion doit contenir la phrase
  « J'ai lu et j'accepte l'accord de contribution de VLCAD, version 1.0. » — lisez [docs/CLA.md](docs/CLA.md).
  Vous restez titulaire des droits sur votre travail ; l'accord permet aux titulaires de proposer aussi VLCAD sous
  d'autres conditions, et chaque contribution reste disponible sous GPL dans la version publique.

## Savoir-vivre

Soyez respectueux et constructifs ; on critique le code, pas les personnes. Les échanges peuvent se faire en
français ou en anglais.

Merci d'aider VLCAD !
