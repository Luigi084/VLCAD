# Plugin Blender

Ouvre dans VLCAD les fichiers `.blend` de Blender 2.4 à 5.3, compressés ou non, **sans Blender installé**.
/ *Opens Blender `.blend` files in VLCAD, without Blender.*

- Objets maillés visibles de la scène courante, à leur place ; les collections deviennent des sous-ensembles ;
  collections réutilisées (« instances ») comprises.
- Unités : celles du fichier. Sans système d'unités (réglage d'origine jusqu'à Blender 2.79), 1 unité = 1 mm.
- Modificateur Miroir appliqué. Les autres (subdivision, biseau, booléen, nœuds…) sont signalés : appliquez-les dans
  Blender avant d'enregistrer. De même pour les textes et courbes, à convertir en maillage.
- Pas de matériaux, de textures, ni d'objets liés à un autre fichier.

Le lecteur se guide sur la description des structures que contient chaque `.blend` ; aucun code de Blender n'est repris.

Licence : GNU GPL v3 ou ultérieure, comme VLCAD. `zstd/` : décodeur Zstandard 1.5.7 en un seul fichier (produit par
`build/single_file_libs/create_single_file_decoder.sh`), © Meta Platforms, licence BSD ([zstd/LICENSE](zstd/LICENSE)).
Blender est une marque de la Blender Foundation ; ce plugin n'est ni affilié ni approuvé.
