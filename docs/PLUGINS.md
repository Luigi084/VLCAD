# Plugins de VLCAD

Un plugin ajoute un format de fichier à l'ouverture. C'est un **programme indépendant** : VLCAD le lance, puis lit le
maillage qu'il a écrit. Il peut donc être écrit dans n'importe quel langage, un plantage ne ferme pas VLCAD, et il garde
sa propre licence.

## Pour l'utilisateur
**Outils > Plugins…** montre le catalogue : Installer, Mettre à jour, Supprimer. Une fois installé, les fichiers du
plugin s'ouvrent par **Fichier > Ouvrir**. Les plugins sont rangés dans le dossier de données de l'utilisateur
(`VLCAD/plugins/<id>`). VLCAD n'accepte que les fichiers publiés par son dépôt et vérifie leur empreinte SHA-256.

| Plugin | Formats |
|---|---|
| [Voitures des jeux Forza](../plugins/forza/README.md) | `.zip`, `.carbin`, `.modelbin` |
| [Fichiers Blender](../plugins/blend/README.md) | `.blend` (Blender 2.4 à 5.3) |

## Écrire un plugin
Un dossier `plugins/<id>/` avec :
- `plugin.json` : `id`, `version` (x.y.z), `api` (1), `name` et `description` par langue, `author`, `license`,
  `homepage`, `extensions` ;
- un projet CMake qui produit `vlcad-plugin-<id>`, sans bibliothèque à installer, et ses tests (CTest).

VLCAD lance :

    vlcad-plugin-<id> import <fichier> <sortie.vlmesh> <langue>

Code de sortie 0 si la sortie est écrite ; sinon un message pour l'utilisateur, en UTF-8, sur la sortie d'erreur.

### Format `.vlmesh`
Petit-boutiste ; `u32` : entier 32 bits non signé ; `texte` : `u32` longueur puis UTF-8.

| Champ | Type |
|---|---|
| signature | 8 octets `VLMESH01` |
| avertissement (vide si tout est lu) | texte |
| nombre de pièces | u32 |
| *par pièce* : nom | texte |
| nombre de sous-ensembles, puis leurs noms depuis la racine | u32, textes |
| nombre de sommets, puis x y z en mm, Z vers le haut | u32, 3 × double |
| nombre de triangles, puis 3 indices à partir de 0, sens direct vu de l'extérieur | u32, 3 × u32 |

## Publication
`.github/workflows/plugins.yml` compile et teste les plugins sous Windows, Linux et macOS. Sur `main`, il publie les
programmes et `plugins.json` dans la version GitHub « plugins » (préversion). Pour proposer une mise à jour, augmentez
`version` dans `plugin.json`.

Essai avec un catalogue local : variable d'environnement `VLCAD_PLUGIN_URL`.
