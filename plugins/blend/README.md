# Plugin Blender

Ouvre dans VLCAD les fichiers `.blend` de Blender 2.4 à 5.3, compressés ou non, **sans Blender installé**.
Enregistre aussi les pièces en `.blend`, de la même façon.
/ *Opens and saves Blender `.blend` files in VLCAD, without Blender.*

## Ouverture

- Objets maillés visibles de la scène courante, à leur place ; les collections deviennent des sous-ensembles ;
  collections réutilisées (« instances ») comprises.
- Unités : celles du fichier. Sans système d'unités (réglage d'origine jusqu'à Blender 2.79), 1 unité = 1 mm.
- Modificateur Miroir appliqué. Les autres (subdivision, biseau, booléen, nœuds…) sont signalés : appliquez-les dans
  Blender avant d'enregistrer. De même pour les textes et courbes, à convertir en maillage.
- Pas de matériaux, de textures, ni d'objets liés à un autre fichier.

## Enregistrement

Fichier > Exporter avec un plugin > Blender, à partir de VLCAD 0.18 : les pièces visibles, pour **Blender 4.0 et suivants**.

- Un objet par pièce, à sa place et à son nom, en mètres ; les sous-ensembles deviennent des collections ; les
  exemplaires d'une même pièce partagent leur maillage ; matières gardées (verre, peinture, métal…).
- Arêtes vives marquées. Blender 4.0 ne les montre qu'avec « Auto Smooth » coché sur le maillage ; 4.1 et suivants,
  toujours.
- Triangles, sans textures. Deux triangles posés sur les mêmes sommets : un seul est gardé, Blender n'en admet pas deux.

## Fonctionnement

Le lecteur se guide sur la description des structures que contient chaque `.blend`. L'écriture part d'une scène vide
enregistrée par Blender 4.0 (`Template.cpp`, refaite par `template/scene.py` puis `template/pack.py`) et y ajoute les
pièces. Vérifié avec Blender 4.0, 4.2, 4.5, 5.0 et 5.3.

Licence : GNU GPL v3 ou ultérieure, comme VLCAD. `zstd/` : décodeur Zstandard 1.5.7 en un seul fichier (produit par
`build/single_file_libs/create_single_file_decoder.sh`), © Meta Platforms, licence BSD ([zstd/LICENSE](zstd/LICENSE)).
La scène vide contient des réglages d'origine et la description des structures de Blender (GNU GPL v2 ou ultérieure).
Blender est une marque de la Blender Foundation ; ce plugin n'est ni affilié ni approuvé.
