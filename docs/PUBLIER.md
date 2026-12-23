# Publier une nouvelle version de VLCAD

Les versions sont compilées et publiées par GitHub Actions (`.github/workflows/build.yml`).
VLCAD installé chez les utilisateurs vérifie la dernière version publiée
(`https://api.github.com/repos/Luigi084/VLCAD/releases/latest`) et propose la mise à jour.

## À chaque version

**Règle : toute évolution poussée sur `main` avec un nouveau numéro de version devient une mise à jour**
proposée à tous ceux qui ont VLCAD installé. Aucune étiquette à créer à la main.

1. Numéro de version dans `CMakeLists.txt` (les deux lignes du haut), `vcpkg.json` et `src/resources/vlcad.rc`.
   Convention : `alpha 0.15` = version `0.0.15` = étiquette git **`v0.0.15`** (créée automatiquement), jusqu'à
   l'alpha 0.36. Depuis décembre 2026 : `beta 0.1` = version `0.1.0` = étiquette **`v0.1.0`** ; une version
   corrective de la même bêta : `beta 0.1.1` = `0.1.1` ; bêta suivante : `beta 0.2` = `0.2.0`. Le libellé
   (`VLCAD_VERSION_LABEL`) donne aussi le nom des fichiers publiés (`VLCAD-Setup-beta-0.1.exe`…).
2. Section `## alpha 0.15 — date` en tête de `CHANGELOG.md` : elle devient le texte de la version sur GitHub
   et dans la fenêtre « Mise à jour disponible ». La même section en anglais dans `CHANGELOG.en.md` (même titre
   `## alpha 0.15 — …`) est ajoutée aux notes ; VLCAD n'affiche que la partie de sa langue (français, ou anglais
   pour les autres langues).
   Textes nouveaux de l'interface : `python3 tools/i18n/i18n.py check` doit être vert (traductions complètes).
3. Envoyer le code :
   ```
   git pull <paquet>.bundle main     (ou git add -A puis git commit -m "alpha 0.15")
   git push
   ```
4. GitHub Actions voit que la version `v0.0.15` n'existe pas encore : il compile Windows, Linux et macOS, lance
   tous les tests et l'auto-test des paquets, puis crée l'étiquette `v0.0.15` sur ce commit et publie la version
   avec `VLCAD-Setup-alpha-0.15.exe`, le zip portable, `VLCAD-alpha-0.15-x86_64.AppImage` et
   `VLCAD-0.0.15-macos-universal.dmg`. Si un seul des deux jobs macOS aboutit (les Mac Apple Silicon de GitHub
   sont parfois saturés : « The job was not acquired by Runner », puis annulation), l'image disque est faite avec
   l'architecture présente (`…-macos-x86_64.dmg`, qui tourne aussi sur Apple Silicon par Rosetta 2) et un
   avertissement « macOS une seule architecture » apparaît ; si les deux échouent, la version est publiée sans .dmg
   (avertissement « Pas de version macOS »). La mise à jour automatique prend l'universelle, sinon l'image native,
   sinon l'image Intel.
   Suivi : onglet **Actions** du dépôt. Si un test échoue, rien n'est publié (corriger puis pousser à nouveau,
   même numéro : la version n'existant toujours pas, elle sera publiée au push suivant).
5. **Notice d'utilisation** (depuis la bêta 0.15) : le job Linux la refait à chaque compilation — captures prises
   par le logiciel lui-même (`vlcad --capture-notice=<dossier>`, en français puis en anglais, sous Xvfb), puis
   composition des PDF depuis `docs/notice/fr.md` et `docs/notice/en.md` (`tools/notice/make_notice.sh`, weasyprint)
   — et la joint à la version : `VLCAD-Notice-fr.pdf` et `VLCAD-Manual-en.pdf`. Un échec de la notice ne bloque pas
   la publication (avertissement « Notice »). À chaque version, mettre à jour les deux textes pour les nouveautés
   (une capture nouvelle se déclare dans `src/ui/NoticeCapture.cpp` et s'insère par `![légende](image:nom)`), puis
   remplacer les PDF de `docs/notice/` par ceux de la version (liens du README). Localement :
   `tools/notice/make_notice.sh build/vlcad notice` (paquets `xvfb`, `weasyprint`, `markdown`).
6. Facultatif : déposer les mêmes fichiers sur https://vlcad.crea-dictive.fr (notice comprise).

Un push **sans changement de numéro** (version déjà publiée) ne fait que compiler et tester sous Linux :
les utilisateurs ne voient rien. Pour publier une correction, il faut donc monter le numéro.

L'ancienne méthode reste acceptée : pousser une étiquette `vX.Y.Z` égale au numéro de `CMakeLists.txt`.

## Durées

- Première compilation Windows : plus d'une heure (vcpkg compile Qt et OpenCASCADE), mise en cache ensuite
  (environ 15 à 25 min). Le cache est refait si `vcpkg.json` ou le commit vcpkg (`VCPKG_COMMIT`) changent.
- Linux (AppImage, compilée sur Ubuntu 24.04 : fonctionne sur les distributions de 2024 et plus récentes) : ~10 min.
- macOS : deux compilations en parallèle (Mac Apple Silicon `macos-15`, Mac Intel `macos-15-intel`), chacune avec
  son propre cache vcpkg (première fois : une à deux heures, ensuite quelques minutes pour les bibliothèques),
  puis l'assemblage universel (~5 min). Le cache macOS est enregistré dès que de nouvelles bibliothèques ont été
  compilées, **même si la suite du job échoue** : une erreur de paquet ne fait pas tout recompiler.
- Entretien des caches : GitHub efface un cache inutilisé depuis 7 jours. Le workflow « Caches vcpkg
  (entretien) » (`.github/workflows/cache-keepalive.yml`) les relit chaque lundi (Windows, Mac Apple Silicon,
  Mac Intel), sans compiler ; lancement manuel possible depuis l'onglet Actions. Avertissement « Cache absent »
  si un cache a disparu (la compilation suivante sera longue). Quota GitHub : 10 Go de caches par dépôt.

## Essayer sans publier

Onglet **Actions** > « VLCAD » > **Run workflow** : produit l'installateur et l'AppImage en artefacts
téléchargeables, sans créer de version (les utilisateurs ne voient rien).

## Points d'attention

- Ne jamais réutiliser un numéro déjà publié : les installations ne compareraient pas deux contenus différents
  sous le même numéro. En cas de version ratée, publier le numéro suivant (ou supprimer version + étiquette sur
  GitHub, puis pousser à nouveau).
- Deux pushes rapprochés : le second attend la fin du premier (pas de double publication).
- Une version marquée « pre-release » sur GitHub n'est pas proposée en mise à jour.
- Mise à jour sous Windows : VLCAD télécharge l'installateur dans le dossier temporaire et le lance
  (demande d'autorisation Windows). Sous Linux : la nouvelle AppImage remplace l'ancienne dans le même dossier.
- Image Windows de GitHub figée sur `windows-2022` (Visual Studio 2022, attendu par `CMakePresets.json`).
- macOS : application universelle = binaires arm64 et x86_64 fusionnés (`tools/macos/make_universal.py`) ; la
  fusion refuse tout binaire présent pour une seule architecture. macOS 14.4 minimum (Qt 6.12, triplets
  `triplets/*-osx-vlcad.cmake`). Signature ad hoc seulement (pas de compte développeur Apple) : première ouverture
  par Réglages Système > Confidentialité et sécurité > « Ouvrir quand même ». Mise à jour sur Mac : l'image disque
  est téléchargée dans Téléchargements et ouverte, l'utilisateur remplace l'application dans Applications.
- Les Mac Intel de GitHub (`macos-15-intel`) restent disponibles jusqu'au retrait de l'image macOS 15 (automne 2027) ;
  ensuite il faudra une autre machine Intel (ou abandonner Intel, comme Apple).
