# Format de projet VLCAD (`.vlcad`)

Spécification ouverte du format natif de VLCAD : pièces 3D, historique de construction (arbre des fonctions),
esquisse avec contraintes. Ce document est publié sous licence
[Creative Commons Attribution 4.0](https://creativecommons.org/licenses/by/4.0/deed.fr) : chacun peut écrire
un lecteur ou un exportateur, y compris dans un logiciel commercial, en citant la source.

Version décrite : **formatVersion 1**, avec les extensions facultatives « contraintes » (VLCAD alpha 0.16) et
« historique » (alpha 0.17). Un lecteur qui ne connaît pas une extension l'ignore et lit quand même les pièces.

## Vue d'ensemble

Un fichier `.vlcad` est un document **JSON** (UTF-8). Les unités sont le **millimètre** et le **degré**.
La géométrie exacte (B-Rep) est stockée au format binaire OpenCASCADE (BinTools, version 4), compressé et codé
en base64 ; tout le reste est lisible en clair.

```json
{
  "format": "VLCAD",
  "formatVersion": 1,
  "createdBy": "VLCAD alpha 0.17",
  "savedAt": "2026-11-30T21:00:00",
  "units": "mm",
  "parts": [ … ],
  "geometry": { "encoding": "…", "count": 2, "data": "…" },
  "historyGeometry": { "encoding": "…", "count": 1, "data": "…" },
  "sketch": { … }
}
```

Un lecteur doit refuser un fichier dont `format` n'est pas `"VLCAD"` ou dont `formatVersion` est supérieur à ce
qu'il connaît.

## Géométrie (`geometry`, `historyGeometry`)

| Champ      | Contenu |
|------------|---------|
| `encoding` | `"occt-brep-bin-v4/zlib/base64"` |
| `count`    | nombre de formes |
| `data`     | base64 de : 4 octets (taille décompressée, gros-boutiste, convention `qCompress` de Qt) + flux zlib d'un **compound** OpenCASCADE écrit par `BinTools::Write` (version 4, maillage d'affichage inclus) |

- `geometry` : une forme par pièce, dans l'ordre de `parts` (une pièce vide est un compound vide).
- `historyGeometry` (facultatif) : les formes non paramétriques de l'historique (corps importé, modification
  directe figée), désignées par leur rang `shapeIndex`.

## Pièces (`parts`)

```json
{ "name": "Châssis", "visible": true, "material": "Acier S235", "color": "#4c8bf5", "history": [ … ] }
```

`material`, `color` et `history` sont facultatifs. `material` : nom d'un matériau de la bibliothèque industrielle (ex. `"Inox 316L"`, `"Aluminium 6061"`, liste dans `src/geom/Materials.cpp`) ou, pour les projets antérieurs à l'alpha 0.24, d'une matière des tarifs du devis. `color` : couleur d'affichage `#rrggbb` (hexadécimal) ;
absente ou illisible, la pièce prend la couleur par défaut. La forme de la pièce (`geometry`) fait foi : elle est toujours
présente, même si l'historique ne peut pas être rejoué.

## Historique de construction (`history`)

Liste ordonnée de fonctions. La pièce s'obtient en les rejouant : la première crée le corps, les suivantes
ajoutent ou enlèvent de la matière (`op`), une forme figée ou un déplacement transforme le résultat courant.

Champs communs : `kind`, `name`, `op` (`"new"`, `"add"`, `"cut"`).

| `kind`     | Champs | Effet |
|------------|--------|-------|
| `base`     | `shapeIndex` | forme de départ non paramétrique (pièce importée) |
| `frozen`   | `shapeIndex` | modification directe : remplace la forme courante par celle-ci |
| `extrude`  | `sketch`, `distance`, `reverse`, `throughAll` | extrusion du profil fermé de l'esquisse le long de la normale du plan ; un enlèvement (`cut`) part vers l'intérieur (−normale), `reverse` inverse ; `throughAll` : longueur assez grande pour traverser toute la pièce |
| `revolve`  | `sketch`, `axis`, `angle` | révolution du profil autour de la ligne d'identifiant `axis` de l'esquisse |
| `box`      | `size` : `[x, y, z]` | boîte depuis l'origine |
| `cylinder` | `radius`, `height` | cylindre d'axe Z depuis l'origine |
| `move`     | `vector` : `[dx, dy, dz]` | translation de toute la pièce |
| `fillet`   | `radius`, `edges` | congé de rayon constant sur les arêtes désignées de la forme courante |
| `chamfer`  | `distance`, `edges` | chanfrein à distances égales sur les arêtes désignées |

`edges` (congé, chanfrein) : une entrée par arête, tableau de nombres :
`[x, y, z, longueur]` (milieu de l'arête au paramètre médian, longueur), éventuellement suivi de la signature
`type, dx, dy, dz, nbFacesPlanes, n1x, n1y, n1z, n2x, n2y, n2z` (15 nombres en tout) : `type` 0 = autre courbe,
1 = droite (d = direction), 2 = cercle (d = axe) ; `n1`, `n2` = normales extérieures des faces planes voisines
(au plus 2, ordre lexicographique). À la relecture, chaque arête est recherchée dans la forme recalculée : même
milieu et même longueur, sinon même signature (seule candidate, ou nettement la plus proche).

`sketch` d'une fonction :

```json
{ "label": "plan XY", "frame": { … }, "entities": [ … ], "constraints": [ … ] }
```

Les plans d'esquisse sont **absolus** (repère `frame`) : une esquisse posée sur une face ne suit pas cette face
si la pièce change en amont.

## Repère (`frame`)

`{ "origin": [ox, oy, oz], "normal": [nx, ny, nz], "xDir": [xx, xy, xz] }` : origine, normale du plan
(axe Z local) et direction X locale. Un point (u, v) de l'esquisse est en `origin + u·xDir + v·(normal × xDir)`.

## Entités 2D (`entities`)

Champs communs : `type`, `layer`, `id` (entier > 0, unique dans l'esquisse, facultatif hors esquisse).

| `type`     | Champs |
|------------|--------|
| `line`     | `a` : `[x, y]`, `b` : `[x, y]` |
| `circle`   | `center`, `radius` |
| `arc`      | `center`, `radius`, `startDeg`, `endDeg` (degrés, sens trigonométrique de `startDeg` à `endDeg`) |
| `polyline` | `points` : `[[x, y], …]`, `bulges` : `[…]` (convention DXF), `closed` |

Le calque `CACHE` désigne les arêtes cachées d'une mise en plan : elles ne font pas partie du profil.

## Contraintes (`constraints`)

```json
{ "type": "tangent", "e1": 3, "e2": 7, "p1": -1, "p2": -1, "value": 0 }
```

`e1`, `e2` : identifiants d'entités. `p1`, `p2` : point de l'entité (0 = départ, 1 = arrivée, 2 = centre).
`value` : valeur d'une cote (mm, ou degrés pour un angle).

| `type`              | Sens |
|---------------------|------|
| `coincident`        | point (e1, p1) = point (e2, p2) |
| `horizontal`, `vertical` | ligne e1 |
| `parallel`, `perpendicular` | lignes e1, e2 |
| `equal`             | même longueur (lignes) ou même rayon (cercles / arcs) |
| `tangent`           | ligne et cercle / arc, ou deux cercles / arcs (côté et contact intérieur / extérieur pris dans la géométrie) |
| `concentric`        | cercles / arcs e1, e2 |
| `fixed`             | entité e1 (p1 = −1) ou son point p1 |
| `midpoint`          | point (e2, p2) au milieu de la ligne e1 |
| `pointOnEntity`     | point (e2, p2) sur la ligne / le cercle / l'arc e1 |
| `length`            | cote : longueur de la ligne e1 |
| `radius`, `diameter`| cote : rayon / diamètre de e1 |
| `angle`             | cote : angle (degrés, 0–180) entre les lignes e1 et e2 |
| `distance`          | cote : distance entre point (e1, p1) et point (e2, p2) |
| `pointLineDistance` | cote : distance du point (e2, p2) à la ligne e1 |

Une contrainte d'un type inconnu est ignorée ; une contrainte qui désigne une entité absente est retirée.

## Esquisse en cours (`sketch`)

L'esquisse de travail (pas encore extrudée) : `label`, `placed`, `onFace`, `target` (indice de pièce ou −1),
`frame`, `entities`, `constraints`, `reference` (contour de face affiché en pointillés).

## Extensions de la bêta 0.2 (`formatVersion` 6)

Un fichier passe au format 6 seulement s'il utilise l'une de ces données ; sinon il garde son format précédent.

**Pièces** : `id` (entier > 0, identifiant stable dans le document, cité par les contraintes d'assemblage) et
`fixed` (`true` : pièce fixe de l'assemblage). Tous deux facultatifs.

**Fonction `hole`** (perçage normalisé) : `sketch` (comme une extrusion ; un trou au centre de chaque cercle de
l'esquisse), `reverse` (perçage vers +normale au lieu de −normale), et `hole` :

```json
{ "type": "counterbore", "size": "M6", "fit": "medium", "diameter": 6.6, "through": true, "depth": 12,
  "tipAngle": 118, "counterbore": [11, 6] }
```

`type` : `"simple"`, `"tapped"`, `"counterbore"`, `"countersink"` ; `size` : `"M3"` … `"M20"` (absent : Ø libre) ;
`fit` : `"fine"` ou `"medium"` (série de passage ISO 273) ; `diameter` : Ø de perçage ; `through` : débouchant ;
`depth` : profondeur de la partie cylindrique depuis le plan d'esquisse (trou borgne) ; `tipAngle` : angle de pointe
(0 = fond plat). Selon le type : `counterbore` = `[Ø, profondeur]`, `countersink` = `[Ø, angle]`,
`thread` = `[pas, longueur filetée]` (filetage cosmétique, sauf `threadModeled`, voir le format 8). L'opération est
toujours `"cut"`.

**Fonction `move`** : `rotation` facultative, matrice 3 × 3 par lignes (rotation propre, déterminant 1), appliquée
avant la translation `vector` : `x' = R·x + vector`.

**Contraintes d'assemblage** (`mates`, à la racine) :

```json
{ "type": "coincident", "name": "Coïncidence 1", "flip": false, "value": 0,
  "a": { "part": 1, "face": [cx, cy, cz, aire, type, dx, dy, dz] },
  "b": { "part": 2, "face": [ … ] } }
```

`type` : `"coincident"`, `"distance"` (`value` en mm, le long de la normale de la face `a`), `"concentric"`, et
depuis la bêta 0.3 (`formatVersion` 7) `"parallel"`, `"angle"` (`value` en degrés, 0 à 180, entre les normales ou les
axes) et `"tangent"` (`flip` : tangence intérieure) ;
`flip` : faces planes alignées (normales de même sens) au lieu d'être en vis-à-vis. `part` : `id` de la pièce ;
`face` : signature de la face en coordonnées absolues (centre de gravité, aire, type de surface 1 = plan,
2 = cylindre, 3 = cône, normale extérieure ou axe), retrouvée comme les faces d'une coque. Une contrainte qui cite
une pièce absente est ignorée à la lecture.

## Extensions de la bêta 0.5 (`formatVersion` 8)

Un fichier passe au format 8 seulement s'il contient un filetage ou un taraudage modélisé ; sinon il garde son format
précédent.

**Fonction `hole`** de type `"tapped"` : `threadModeled` (`true` : filet hélicoïdal réel, profil de base ISO 68-1,
diamètre nominal de `size`, pas et longueur de `thread`) et `leftHand` (`true` : filet à gauche). Absents : filetage
cosmétique comme avant.

**Fonction `thread`** (filetage d'un arbre ou taraudage d'un trou, sur une face cylindrique existante) :

```json
{ "kind": "thread", "name": "Taraudage 1", "op": "cut",
  "thread": { "diameter": 8, "pitch": 1.25, "length": 21.25, "internal": true, "leftHand": false,
              "wholeLength": true, "start": [12, 15, 20], "direction": [0, 0, -1], "cylinder": [6.8, 20, true] } }
```

`diameter`, `pitch` : diamètre nominal d et pas (mm) ; `length` : longueur filetée depuis `start` ; `internal` :
taraudage (sinon filetage) ; `leftHand` : filet à gauche ; `wholeLength` : « sur toute la longueur » (affichage ;
`length` vaut alors la longueur du cylindre, plus un pas si l'autre extrémité débouche) ; `start` : centre de
l'extrémité de départ, sur l'axe ; `direction` : sens d'avance du filet, de `start` vers l'intérieur du cylindre ;
`cylinder` : Ø, longueur et « autre extrémité débouchante » du cylindre d'origine (contrôles du dialogue de
modification). Profil de l'outil d'enlèvement : creux du profil de base ISO 68-1, de D1 − 0,05 P à D (taraudage) ou
de d3 à d + 0,05 P (filetage), fond plat à d3 ; filet arrêté net à `length`.

## Extensions de la bêta 0.8 (`formatVersion` 9)

Un fichier passe au format 9 seulement si une pièce est dans un sous-ensemble ; sinon il garde son format précédent.

**Arborescence d'assemblage** : chaque pièce peut porter

```json
{ "name": "Vis M6 (2)", "assembly": ["Machine", "Bras"], "product": "Vis M6", … }
```

`assembly` : noms des sous-ensembles qui contiennent la pièce, de la racine du document vers elle (absent ou vide : à
la racine). Il n'y a pas de liste séparée des sous-ensembles : un sous-ensemble existe tant qu'une pièce y figure, et
l'ordre de l'arbre est celui de la première pièce de chaque sous-ensemble. Deux sous-ensembles frères ne peuvent pas
porter le même nom (ils n'en font qu'un). `product` : nom de la pièce-type dont la pièce est un exemplaire (produit
STEP), écrit seulement s'il diffère de `name`. Les exemplaires d'une même pièce partagent leur géométrie dans
`geometry` (écrite une fois), avec chacun sa position.

À l'export STEP, chaque sous-ensemble devient un assemblage du même nom, chaque pièce un exemplaire nommé de sa
pièce-type, et les pièces qui partagent la même géométrie un seul produit STEP. À l'import, l'arbre du STEP est gardé
tel quel : noms des sous-ensembles, nom d'exemplaire (sinon de la pièce-type), deux exemplaires d'un même
sous-ensemble numérotés « Roue (1) », « Roue (2) ».

## Extensions de la bêta 0.11 (`formatVersion` 10)

Un fichier passe au format 10 seulement s'il a une mise en plan ou un sous-ensemble vide.

**Sous-ensembles vides** : `"emptyGroups": [["Machine", "Carter"], ["Réserve"]]`, chemins complets des sous-ensembles
qui n'ont aucune pièce (un parent qui n'a que des sous-ensembles vides n'y figure pas : leur chemin le désigne).

**Mise en plan** (`drawing`) :

```json
"drawing": { "sheets": [ {
  "paper": 1, "scale": 1, "bom": false,
  "title": { "title": "Bride", "number": "B-12", "author": "…", "company": "…", "material": "…", "date": "2026-12-17",
             "mass": "", "sheet": "1/2" },
  "views": [
    { "kind": "standard", "view": "front", "at": [113.5, 160], "parts": ["Bride"], "autoDims": true },
    { "kind": "section", "view": "top", "at": [113.5, 90], "parent": 0, "label": "A", "horizontal": true, "cut": 20 },
    { "kind": "detail", "view": "top", "at": [250, 120], "parent": 1, "label": "B", "center": [15, 15], "radius": 10,
      "magnify": 2 }
  ],
  "dims": [
    { "kind": "horizontal", "view": 0, "at": [0, -32],
      "a": { "part": "Bride", "p": [0, 0, 0], "rel": [0, 0, 0] }, "b": { "part": "Bride", "p": [100, 0, 0], "rel": [1, 0, 0] } },
    { "kind": "diameter", "view": 0, "at": [35, 35], "text": "<> H7",
      "a": { "part": "Bride", "kind": "center", "p": [50, 0, 20], "rel": [0.5, 0, 0.5], "radius": 10 } }
  ] } ] }
```

- `paper` : 0 A4 vertical, 1 A4 horizontal, 2 A3, 3 A2, 4 A1, 5 A0 ; `scale` : échelle ISO 5455 (2:1 = 2, 1:2 =
  0,5) ; `bom` : nomenclature au-dessus du cartouche. `title.mass` vide : masse calculée à l'affichage ; `title.sheet`
  est recalculé (« 1/2 »).
- Vues : `kind` `standard` (projection, `view` = `front`, `back`, `top`, `bottom`, `left` ou `right` ; `parts` : noms
  des pièces, absent = toutes), `section` (coupe de la vue `parent`, trait `horizontal` ou vertical à la coordonnée
  `cut` de la vue mère, `flip` = regarder de l'autre côté ; `view` = direction résultante, recalculée) ou `detail`
  (cercle `center` / `radius` de la vue mère, agrandi `magnify` fois). `at` : centre de la vue sur la feuille (mm
  papier, origine en bas à gauche). `parent` désigne une vue d'indice plus petit. `hiddenLines` : arêtes cachées.
- Cotes : `kind` `horizontal`, `vertical`, `aligned`, `diameter` ou `radius` ; `view` : indice de la vue ; `at` :
  point de la ligne de cote ou du texte, relatif au centre de la vue (mm papier) ; `text` : texte imposé, « <> »
  remplacé par la valeur. Ancres `a` (et `b` pour les cotes linéaires) : pièce (`part`, par son nom), point 3D (`p`,
  repère du document), place relative dans la boîte englobante de la pièce (`rel`, 0 à 1 par axe) ; `kind` `center`
  et `radius` pour un centre de cercle (sinon un sommet). À l'ouverture d'une feuille, une ancre est cherchée à sa
  position exacte, sinon à sa place relative dans la pièce (un seul point proche) ; introuvable, la cote est « en
  l'air » et n'est pas dessinée.

Dans un assemblage de fichiers, la mise en plan est dans le `document` de l'assemblage principal.

## Extensions de la bêta 0.12 (`formatVersion` 11)

Un fichier passe au format 11 seulement s'il a une pièce de tôle, ou une mise en plan qui utilise un élément de la
bêta 0.12 (annotation, cote d'angle ou de chanfrein, tolérance, vue auxiliaire, coupe brisée ou demi-coupe).

**Tôle** (fonction `"kind": "sheetMetal"`, toujours la première fonction de sa pièce) : esquisse comme une extrusion
(`sketch` : `label`, `frame`, `entities`, `constraints`), plus :

```json
"sheet": { "thickness": 2, "radius": 2, "kFactor": 0.4, "reverse": false,
           "flanges": [ { "edge": 3, "angle": 90, "length": 20, "direction": "up" },
                        { "edgeIndex": 1, "angle": 135, "length": 0, "direction": "down" } ] }
```

- `thickness` : épaisseur t (mm) ; `radius` : rayon intérieur de pliage R ; `kFactor` : facteur K (absent :
  automatique, DIN 6935 : K = k / 2, k = 0,65 + 0,5 · log10(R / t), borné entre 0,65 et 1) ; `reverse` : épaisseur
  vers −normale de l'esquisse (sinon vers +normale).
- La plaque est le profil fermé de l'esquisse (un seul contour extérieur, trous compris). Un rabat (`flanges`) part
  d'une ligne du contour extérieur, désignée par son identifiant d'entité (`edge`) ou, à défaut, par son rang dans
  l'esquisse (`edgeIndex`) ; le pli commence au bord de la plaque, `angle` de 1 à 180° (180 : ourlet), `length` =
  longueur droite après le pli (0 : pli seul), `direction` `up` (+normale) ou `down`.
- Développé : longueur à plat d'un pli = angle (radians) · (R + K · t) ; il n'est pas enregistré, il est recalculé
  (export DXF : contour sur le calque 0, lignes de pliage au milieu des plis sur le calque `PLIAGE`, trait mixte, avec
  « HAUT 90° R2 » ou « BAS … »).

**Mise en plan** — nouveaux champs :

- Vues : `kind` `auxiliary` (vue perpendiculaire à l'arête `edge` [[ax, ay], [bx, by]] de la vue `parent`, en mm
  dans le repère de la vue mère à l'échelle 1, `flip` = observateur de l'autre côté). Coupe brisée ou demi-coupe :
  `path` = points du trait de coupe dans le repère de la vue mère (segments alternativement dans le sens principal,
  `horizontal`, et perpendiculaires ; une demi-coupe a 3 points). Rappel de projection : `align` = indice de la vue
  de référence, `alignX` = même abscisse (même colonne), sinon même ordonnée (même rangée) ; la coordonnée alignée de
  `at` est ignorée et recalculée.
- Cotes : `kind` `angle` (sommet `a`, un point de chaque côté `b` et `c` ; le côté où est posé l'arc choisit l'angle
  ou son supplément) et `chamfer` (extrémités `a` et `b` de l'arête du chanfrein, texte « 10 × 45° » ou « 2 × 30° ») ;
  `tolerance` : `{ "kind": "symmetric", "upper": 0.1 }`, `{ "kind": "deviations", "upper": 0.1, "lower": -0.05 }`,
  `{ "kind": "fit", "fit": "H7" }` ou `{ "kind": "limits", "upper": 0.1, "lower": -0.05 }` (écarts ajoutés à la
  valeur mesurée).
- `notes` : `kind` `balloon` (repère de nomenclature : `text` vide = numéro de la ligne de la nomenclature où figure
  la pièce de `anchor`), `surface` (symbole ISO 1302, `text` = exigence « Ra 1,6 », `removal` : false = symbole
  ouvert, sans enlèvement de matière exigé) ou `text` (plusieurs lignes séparées par `\n`) ; `view` + `at` relatif au
  centre de la vue (sinon `at` en mm papier sur la feuille), `anchor` : point visé par la ligne de repère (`leader`),
  `height` : hauteur du texte (mm papier).

## Extensions de la bêta 0.13 (`formatVersion` 12)

Un fichier passe au format 12 seulement s'il utilise un des éléments suivants ; sinon il garde le format 11 ou
inférieur et reste lisible par la bêta 0.12.

- Tôle : `"radius"` dans un rabat (`flanges`) = rayon intérieur propre à ce pli (absent : celui de la tôle) ; 0 avec
  `"angle": 180` = ourlet écrasé. Le facteur K automatique se calcule alors pli par pli, avec le rayon du pli.
- Développé (non enregistré, recalculé) : les perçages (`hole`) et les enlèvements (`extrude` avec `"op": "cut"`)
  qui suivent la tôle dans l'historique sont reportés s'ils sont perpendiculaires à la plaque ou à la paroi droite
  d'un rabat et entièrement dans cette zone (débouchants : dans toutes les zones traversées ; borgnes d'au moins
  l'épaisseur : dans la zone la plus proche de leur plan d'esquisse). Les déplacements (`move`) faits après la tôle
  sont pris en compte.
- Mise en plan :
  - vue `"kind": "flat"` : développé de la première pièce de tôle de `parts` (pas de vue mère ; `at` = centre) ; ses
    points d'accroche sont en coordonnées du développé (`p` = [x, y, 0]) ;
  - ancre `"kind": "mid"` : milieu d'une arête droite (`p` = milieu, résolu comme un sommet) ;
  - `notes` de type `gdt` (cadre ISO 1101 : `symbol` parmi `straightness`, `flatness`, `circularity`,
    `cylindricity`, `lineProfile`, `surfaceProfile`, `parallelism`, `perpendicularity`, `angularity`, `position`,
    `concentricity`, `symmetry`, `circularRunout`, `totalRunout` ; `text` = valeur de la tolérance ; `diameter` :
    zone cylindrique ; `modifier` : `"M"` ou `"L"` ; `datums` : références séparées par `|`, « A|B-C » ; les quatre
    tolérances de forme n'en dessinent pas), `datum` (référence : `text` = lettre, `anchor` = surface) et `weld`
    (ISO 2553 : `symbol` parmi `fillet`, `square`, `v`, `bevel` ; `text` = cote à gauche, « a5 » ; `extra` = longueur
    à droite ; `otherSide`, `allAround`, `fieldWeld` ; `at` = début de la ligne de référence, `anchor` = soudure) ;
  - feuille : `"bomAt": [x, y]` = coin bas droit de la nomenclature déplacée (mm papier), absent : sur le cartouche.

## Extensions de la bêta 0.14 (`formatVersion` 13)

Un fichier passe au format 13 seulement s'il utilise un des éléments suivants ; sinon il garde le format 12 ou
inférieur et reste lisible par la bêta 0.13.

- Contraintes d'assemblage (`mates`) :
  - `"kind"` dans `a` ou `b` : `"edge"` (arête) ou `"vertex"` (sommet) ; absent : face. Le tableau `face` porte alors
    la signature de l'arête, `[cx, cy, cz, longueur, type, dx, dy, dz]` (type 1 = droite : milieu et direction ;
    type 2 = cercle ou arc : centre du cercle et normale ; 0 = autre courbe), ou du sommet (son point, `type` 0).
    L'élément est retrouvé dans la pièce par cette signature (même point, même longueur), sinon par le plus proche
    du même type et de même direction quand il est nettement le plus proche.
  - Paires admises : `coincident` et `distance` entre plans, axes (faces cylindriques ou coniques, arêtes droites ou
    circulaires) et points (sommets), dans toutes les combinaisons (point sur point, point sur plan, point sur axe,
    axe dans un plan, axes confondus ; à distance : `value` mm entre les points, du point au plan, du point à l'axe,
    de l'axe au plan, entre axes parallèles) ; `concentric` entre deux axes ; `parallel` et `angle` sans sommet ;
    `tangent` entre faces seulement.
  - `"limits": [min, max]` (contraintes `distance` et `angle`) : la grandeur peut varier librement entre ces bornes
    (`value` est alors sans effet) ; un angle reste entre 0 et 180°, `min` ≤ `max`, sinon la contrainte est ignorée.
- Tôle (`sheet`) :
  - `"offsets": [début, fin]` dans un rabat : retraits (mm) depuis le début et la fin de la ligne d'esquisse ; le pli
    ne porte que sur la partie restante du côté ;
  - `"reliefs"` : `{ "bend": "none" | "rectangular" | "obround", "width": mm, "depth": mm, "corner": "none" |
    "round" | "square", "cornerSize": mm }` (dimensions absentes : automatiques, largeur t, profondeur R + t,
    dégagement d'angle 2 (R + t)). Absent : dégagements de pliage rectangulaires automatiques, aucun dégagement d'angle.
    Les dégagements sont retirés de la plaque avant le pliage, à l'identique dans la pièce et dans le développé :
    entaille au bout d'un rabat en retrait (largeur au plus le retrait), trou rond ou carré centré sur un sommet où
    deux rabats sans retrait se rejoignent (les rabats commencent au bord du dégagement).
- Assemblage de fichiers : `.vlasm` en `"version": 2` quand ses contraintes utilisent ces éléments (sinon 1).

## Extensions de la bêta 0.15 (`formatVersion` 14)

Un fichier passe au format 14 seulement s'il utilise un des éléments suivants ; sinon il garde le format 13 ou
inférieur et reste lisible par la bêta 0.14.

- Tôle (`sheet`) : `"next"` dans un rabat — rabats pliés au bout de celui-ci, dans l'ordre :
  `[{ "angle": 90, "length": 10, "radius": 2, "down": false }, …]`. `angle` de 1 à 180°, `length` (longueur droite,
  mm) ≥ 0 ; `radius` absent : rayon de la tôle ; `down` : `false` = vers la face du dessus de la tôle portée par le
  rabat (retour en U ou en C), `true` = vers l'autre face (marche en Z). Chaque pli part du bout de la paroi
  précédente ; le développé met bout à bout les longueurs droites et les longueurs de pli (facteur K de la tôle), avec
  une ligne de pliage par pli. Une valeur hors limites rend la tôle invalide (message).
- Mise en plan :
  - cote `"kind": "parallel"` : distance entre deux arêtes droites parallèles dans la vue ; `a` et `b` sont des milieux
    d'arête (`"kind": "mid"`), la distance est mesurée perpendiculairement à la première. Arêtes non parallèles dans
    la vue (plus de 0,5°) ou vues en bout : cote « en l'air » ;
  - coupe oblique : `"angle"` (degrés, de -90 à 90, sens trigonométrique, dans le repère de la vue mère) et
    `"through": [u, v]` (un point du trait, coordonnées de la vue mère) dans une vue `"kind": "section"` sans `path`.
    `horizontal` et `cut` sont alors sans effet ; `flip` retourne le côté regardé. La coupe regarde perpendiculairement
    au trait, dans le plan de la vue mère ; le trait devient l'axe horizontal de la vue en coupe.

## Extensions de la bêta 0.16 (`formatVersion` 15)

Un fichier passe au format 15 seulement s'il utilise un des éléments suivants ; sinon il garde le format 14 ou
inférieur et reste lisible par la bêta 0.15.

- `"patterns"` (racine) : répétitions de composants paramétriques.

  ```json
  "patterns": [ { "id": 1, "name": "Répétition linéaire 1", "type": "linear", "parts": [3],
                  "direction": [0, 1, 0], "axisLabel": "axe Y de l'origine", "spacing": 25, "count": 3,
                  "copies": [[4], [null]] } ]
  ```

  `parts` : identifiants des pièces répétées ; `type` `linear` (`direction`, `spacing` en mm) ou `circular` (`origin` :
  point de l'axe, `direction` : sens de l'axe, `angle` en degrés, `equalSpacing` : angle total réparti ou angle entre
  deux copies) ; `count` de 2 à 500, original compris ; `copies[k][s]` : identifiant de la copie de `parts[s]` à la
  position k + 2, `null` = copie supprimée par l'utilisateur (place laissée vide). Les copies sont des pièces
  ordinaires du fichier (géométrie, historique = historique de l'original + un déplacement « Répétition k », `fixed`) ;
  à la lecture, elles sont refaites depuis l'original. Une répétition dont aucune pièce répétée n'est retrouvée est
  ignorée.
- Tôle (`sheet`) : `"lengthRef"` : `"tangent"` (absent : droite après le pli), `"outerSharp"` ou `"innerSharp"`
  (longueur jusqu'à l'arête vive extérieure ou intérieure ; au-delà de 90°, à la tangence prolongée) ;
  `"kByMaterial": { "material": "Aciers", "k": [0.38, 0.43, 0.50] }` : facteurs K copiés de la table pour R ≤ t,
  t < R ≤ 3 t et R > 3 t (chacun dans ]0 ; 1]), qui remplacent le facteur K DIN ou imposé ; `material` : ligne de la
  table utilisée (affichage).
- Contraintes : `"type": "gear"` (`value` : rapport > 0, `flip` : même sens de rotation) et `"type": "rackPinion"`
  (`a` : face cylindrique ou arête circulaire du pignon, `b` : arête droite de la crémaillère ; `value` : rayon
  primitif en mm > 0, `flip` : sens inversé). Les deux lient les mouvements à partir de la position enregistrée.
- Mise en plan : feuille `"bomSheet": true` (feuille de nomenclature : tableau de l'ensemble seul, en colonnes ; la
  clé `bom` des autres feuilles est alors `false`) ; cote `"kind": "edgePoint"` : `a` milieu d'une arête droite
  (`"kind": "mid"`), `b` un point quelconque ; distance de `b` à la droite de l'arête.
- `.vlasm` en version 3 dès qu'il porte des répétitions (`"patterns"` de l'assemblage principal, pièces désignées par
  leur chemin de composants, `[1, 0]`) ou une contrainte d'engrenage / pignon-crémaillère.

## Assemblage de fichiers : `.vlasm` et `.vlpart` (bêta 0.9)

Comme SolidWorks (`.sldasm` → `.sldprt`), un assemblage peut être enregistré en plusieurs fichiers qui se désignent
par leur chemin sur le disque. Le `.vlcad` tout-en-un reste disponible et inchangé.

**Fichier pièce `.vlpart`** : un projet VLCAD ordinaire (ce format), avec **une seule pièce** et la clé
`"kind": "part"`. Il garde l'arbre de construction et les cotes nommées. Un `.step` du même nom est écrit à côté
(géométrie seule, pour les autres logiciels) et réécrit avec lui. La pièce y est dans son propre repère : sa position
dans un assemblage est dans le `.vlasm`.

**Fichier assemblage `.vlasm`** (JSON, UTF-8) :

```json
{
  "format": "VLCAD-assembly", "version": 1, "createdBy": "VLCAD beta 0.10", "savedAt": "…", "name": "Bras",
  "components": [
    { "type": "part", "name": "Vis M6 (2)", "file": "Vis M6.vlpart", "absolute": "C:/Projets/Machine/Vis M6.vlpart",
      "placement": [1,0,0,90, 0,1,0,40, 0,0,1,30], "color": "#ff8800", "visible": true, "fixed": false },
    { "type": "assembly", "name": "Visserie", "file": "Visserie.vlasm", "absolute": "C:/Projets/Machine/Visserie.vlasm" }
  ],
  "mates": [ { "type": "coincident", "a": { "component": [0], "face": […] }, "b": { "component": [1, 0], "face": […] } } ],
  "document": { … }
}
```

- `file` : chemin **relatif** au dossier du `.vlasm`, séparateur `/` (même sous Windows) ; `absolute` : chemin absolu
  au moment de l'enregistrement.
- `placement` (pièces) : matrice 3 × 4 par lignes (rotation, puis translation en mm) ; absente = identité. Plusieurs
  composants peuvent désigner le même `.vlpart` : ce sont des exemplaires de la même pièce.
- `placement` (sous-ensembles, bêta 0.10) : position du sous-ensemble dans son parent, même matrice ; absente =
  identité. Les positions des pièces du `.vlasm` désigné y sont relatives. Deux exemplaires d'un sous-ensemble (mêmes
  pièces, mêmes fichiers, mêmes positions relatives ; noms « Roue (1) », « Roue (2) » ou même fichier lié) sont
  enregistrés dans un seul `.vlasm`, désigné deux fois avec deux `placement` ; un exemplaire qui diffère a son propre
  fichier (« Roue (2).vlasm »). Une version antérieure à la bêta 0.10 ignore ce `placement` (sous-ensemble à
  l'origine de son parent).
- `name` : nom de l'exemplaire (pièce) ou du sous-ensemble ; `color`, `visible`, `fixed` : propres à l'exemplaire.
- `mates` : contraintes entre deux pièces de cet assemblage (sous-ensembles compris). Une pièce y est désignée par son
  chemin de composants : `[1, 0]` = composant 1 (un sous-ensemble), puis son composant 0. Le reste comme les
  contraintes d'un `.vlcad`.
- `document` (assemblage principal seulement) : un projet `.vlcad` sans pièce, qui porte les plans, axes et points de
  référence, les cotes nommées et l'esquisse.

**Lecture** d'un composant : chemin relatif, sinon chemin absolu, sinon même nom de fichier dans le dossier du
`.vlasm`, sinon l'utilisateur le recherche. Un composant introuvable est gardé tel quel (affiché « introuvable » dans
l'arbre, « Rechercher… » au clic droit) et réécrit à l'identique à l'enregistrement ; ses contraintes sont écartées
et signalées. Un `.vlasm` qui se contient lui-même est refusé.

**Enregistrement** : les pièces et sous-ensembles nouveaux sont écrits dans le dossier de l'assemblage principal, au
nom de la pièce-type ou du sous-ensemble (« Vis M6 (2).vlpart » si le nom est déjà pris par un autre fichier). Un
fichier déjà lié garde son chemin, même hors de ce dossier (bibliothèque). Seuls les fichiers dont le contenu a changé
sont réécrits. Un exemplaire modifié réécrit le fichier de sa pièce et les autres exemplaires le reprennent, chacun à
sa place ; si deux exemplaires ont été modifiés différemment, le second part dans un nouveau fichier (signalé). Un
fichier modifié ailleurs depuis l'ouverture puis réécrit est signalé. Une version de VLCAD antérieure à la bêta 0.9
n'ouvre pas les `.vlasm` (« ce n'est pas un projet VLCAD ») ; un `.vlpart` renommé en `.vlcad` s'y ouvre.

**Contraintes et composants introuvables** (bêta 0.11) : une contrainte qui désigne une pièce d'un composant
introuvable est gardée telle quelle, réécrite à l'enregistrement avec les chemins du nouveau fichier (le composant
introuvable vient après les composants présents de son niveau) et rétablie quand le composant est retrouvé.

**Sous-ensemble vide** (bêta 0.11) : un `.vlasm` sans composant (`"components": []`).

**Pack and Go** (bêta 0.10, Fichier > Pack and Go…) : écrit l'assemblage ouvert dans un autre dossier comme un
enregistrement neuf (tous les fichiers à plat dans ce dossier, pièces de bibliothèque comprises, chemins relatifs),
sans écraser de fichier existant (« Plaque (2).vlpart ») ; un composant introuvable n'est pas copié, sa référence est
gardée.

## Compatibilité

- Un VLCAD antérieur à l'alpha 0.16 ouvre le projet sans les contraintes ; antérieur à l'alpha 0.17, sans
  l'historique (les pièces gardent leur forme).
- Les champs inconnus doivent être ignorés par les lecteurs.
- Un fichier au format 8 est refusé par une version antérieure à la bêta 0.5 (message « version plus récente ») :
  elle reconstruirait sinon les taraudages modélisés sans leur filet.
- Un fichier au format 9 est refusé par une version antérieure à la bêta 0.8 : elle perdrait les sous-ensembles au
  prochain enregistrement.
- Un fichier au format 10 est refusé par une version antérieure à la bêta 0.11 : elle perdrait la mise en plan et les
  sous-ensembles vides au prochain enregistrement.
- Un fichier au format 12 est refusé par une version antérieure à la bêta 0.13 : elle construirait la tôle avec un
  seul rayon et perdrait les tolérances géométriques, les soudures et le développé de la mise en plan.
- Un fichier au format 13 (ou un `.vlasm` en version 2) est refusé par une version antérieure à la bêta 0.14 : elle
  perdrait les contraintes sur arêtes et sommets et les bornes, et construirait la tôle sans retraits ni dégagements.
- Un fichier au format 14 est refusé par une version antérieure à la bêta 0.15 : elle construirait la tôle sans ses
  rabats sur un rabat et perdrait les cotes entre arêtes et les coupes obliques (lues comme des coupes droites).
- Un fichier au format 15 (ou un `.vlasm` en version 3) est refusé par une version antérieure à la bêta 0.16 : elle
  perdrait les répétitions paramétriques (copies devenues indépendantes), les engrenages, la feuille de nomenclature
  et les cotes arête – point, et construirait la tôle avec un autre facteur K ou d'autres longueurs de rabat.
- Un fichier au format 11 est refusé par une version antérieure à la bêta 0.12 : elle ne saurait pas reconstruire la
  tôle et perdrait les annotations de la mise en plan.
