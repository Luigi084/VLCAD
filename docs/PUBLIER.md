# Publier une nouvelle version de VLCAD

Les versions sont compilées et publiées par GitHub Actions (`.github/workflows/build.yml`).
VLCAD installé chez les utilisateurs vérifie la dernière version publiée
(`https://api.github.com/repos/Luigi084/VLCAD/releases/latest`) et propose la mise à jour.

## À chaque version

1. Numéro de version dans `CMakeLists.txt` (les deux lignes du haut), `vcpkg.json` et `src/resources/vlcad.rc`.
   Convention : `alpha 0.14` = version `0.0.14` = étiquette git **`v0.0.14`**.
2. Section `## alpha 0.14 — date` en tête de `CHANGELOG.md` : elle devient le texte de la version sur GitHub
   et dans la fenêtre « Mise à jour disponible ».
3. Envoyer le code puis l'étiquette :
   ```
   git add -A
   git commit -m "alpha 0.14"
   git push
   git tag v0.0.14
   git push origin v0.0.14
   ```
4. GitHub Actions compile Windows et Linux, lance tous les tests et l'auto-test des paquets, puis publie
   la version avec `VLCAD-Setup-alpha-0.14.exe`, `VLCAD-alpha-0.14-x86_64.AppImage` et le zip portable.
   Suivi : onglet **Actions** du dépôt. Si l'étiquette ne correspond pas au numéro de `CMakeLists.txt`,
   la publication est refusée (rien n'est publié).
5. Facultatif : déposer les mêmes fichiers sur https://vlcad.crea-dictive.fr.

## Durées

- Première compilation Windows : plus d'une heure (vcpkg compile Qt et OpenCASCADE), mise en cache ensuite
  (environ 15 à 25 min). Le cache est refait si `vcpkg.json` ou le commit vcpkg (`VCPKG_COMMIT`) changent.
- Linux (AppImage, compilée sur Ubuntu 24.04 : fonctionne sur les distributions de 2024 et plus récentes) : ~10 min.

## Essayer sans publier

Onglet **Actions** > « VLCAD » > **Run workflow** : produit l'installateur et l'AppImage en artefacts
téléchargeables, sans créer de version (les utilisateurs ne voient rien).

## Points d'attention

- Ne jamais réutiliser une étiquette déjà publiée ; en cas d'erreur, supprimer la version et l'étiquette sur
  GitHub, corriger, puis recommencer avec la même étiquette.
- Une version marquée « pre-release » sur GitHub n'est pas proposée en mise à jour.
- Mise à jour sous Windows : VLCAD télécharge l'installateur dans le dossier temporaire et le lance
  (demande d'autorisation Windows). Sous Linux : la nouvelle AppImage remplace l'ancienne dans le même dossier.
- Image Windows de GitHub figée sur `windows-2022` (Visual Studio 2022, attendu par `CMakePresets.json`).
