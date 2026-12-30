# Plugins de VLCAD

Un plugin ajoute un format de fichier, à l'ouverture ou à l'export. C'est un **programme indépendant** : VLCAD le lance, puis lit le
maillage qu'il a écrit, ou lui donne le maillage à exporter. Il peut donc être écrit dans n'importe quel langage, un plantage ne ferme pas VLCAD, et il garde
sa propre licence.

## Pour l'utilisateur
**Outils > Plugins…** montre le catalogue : Installer, Mettre à jour, Supprimer. Une fois installé, les fichiers du
plugin s'ouvrent par **Fichier > Ouvrir** ou en les glissant sur la fenêtre ; les formats d'export sont dans
**Fichier > Exporter avec un plugin**. Les plugins sont rangés dans le dossier de données de l'utilisateur
(`VLCAD/plugins/<id>`). VLCAD n'accepte que les fichiers publiés par son dépôt et vérifie leur empreinte SHA-256.

| Plugin | Formats |
|---|---|
| [Voitures des jeux Forza](../plugins/forza/README.md) | `.zip`, `.carbin`, `.modelbin` |
| [Fichiers Blender](../plugins/blend/README.md) | `.blend` (ouvre Blender 2.4 à 5.3, enregistre pour Blender 4.0 et suivants) |
| [GLB et glTF](../plugins/glb/README.md) | `.glb`, `.gltf` ; export `.glb` (jeux vidéo, web) |
| [Traduction de l'arborescence](../plugins/names/README.md) | noms des pièces et sous-ensembles (Outils > Traduire l'arborescence) |

## Écrire un plugin
Un dossier `plugins/<id>/` avec :
- `plugin.json` : `id`, `version` (x.y.z), `api` (1 : ouverture ; 2 : export aussi, à partir de la bêta 0.18), `name` et `description` par langue, `author`, `license`,
  `homepage`, `extensions` (formats ouverts), `exports` (liste de `extension` et `name` par langue),
  `names` (`true` : traduit les noms de l'arborescence) ;
- un projet CMake qui produit `vlcad-plugin-<id>`, sans bibliothèque à installer, et ses tests (CTest).

VLCAD lance :

    vlcad-plugin-<id> import <fichier> <sortie.vlmesh> <langue>
    vlcad-plugin-<id> export <entrée.vlmesh> <fichier> <langue>
    vlcad-plugin-<id> names <entrée.txt> <sortie.txt> <langue>      (un nom par ligne, UTF-8, même ordre)

Code de sortie 0 si la sortie est écrite ; sinon un message pour l'utilisateur, en UTF-8, sur la sortie d'erreur.

### Format `.vlmesh` à l'ouverture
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

Avec des matières (`api` 2, à partir de la bêta 0.18) : signature `VLMESH03`, et en plus, après l'avertissement, la table des
matières (nombre u32, puis chacune comme à l'export ci-dessous) ; après les triangles de chaque pièce, le nombre de
groupes (u32), puis pour chacun : rang de la matière et nombre de triangles (2 × u32), dans l'ordre des triangles.

### Format `.vlmesh` à l'export
Pièces visibles seulement. Mêmes conventions.

| Champ | Type |
|---|---|
| signature | 8 octets `VLMESH02` |
| nombre de matières | u32 |
| *par matière* : nom | texte |
| rouge, vert, bleu linéaires, opacité, métal, rugosité, vernis (0 à 1, au sens de glTF) | 7 × float |
| nombre de maillages | u32 |
| *par maillage* : nombre de sommets, positions x y z en mm, puis normales unitaires | u32, 3 × double, 3 × float |
| nombre de triangles, puis 3 indices | u32, 3 × u32 |
| nombre de faces, puis nombre de triangles cumulé à la fin de chacune | u32, u32 |
| nombre de pièces | u32 |
| *par pièce* : nom ; nombre de sous-ensembles et leurs noms | texte ; u32, textes |
| rang de son maillage (partagé par les exemplaires identiques) | u32 |
| placement : 3 lignes de 4, translation en 4e colonne | 12 × double |
| nombre de matières de la pièce (1 : pour toute la pièce ; sinon une par face), puis leurs rangs | u32, u32 |

## Publication
`.github/workflows/plugins.yml` compile et teste les plugins sous Windows, Linux et macOS. Sur `main`, il publie les
programmes et `plugins.json` dans la version GitHub « plugins » (préversion). Pour proposer une mise à jour, augmentez
`version` dans `plugin.json`.

Essai avec un catalogue local : variable d'environnement `VLCAD_PLUGIN_URL`.
