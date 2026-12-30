# Plugin GLB

Exporte les pièces visibles de VLCAD en **GLB** (glTF 2.0 binaire), lu par Unity (paquet glTFast), Unreal, Godot,
Blender, three.js… / *Exports VLCAD parts to GLB for game engines.* Demande VLCAD beta 0.18 ou plus récent.

Ouvre aussi les `.glb` et `.gltf` (à partir de la version 1.1 du plugin) : objets à leur place, sous-ensembles, exemplaires,
matières (couleur, opacité, métal, rugosité, vernis). Pas de textures ni d'animations ; un personnage articulé s'ouvre dans sa
pose de départ. Fichiers compressés (Draco, meshopt) refusés, avec un message.

À l'export :

- Unités et axes de glTF : mètres, Y vers le haut ; la vue de face de VLCAD regarde vers +Z.
- Un nœud par pièce, rangé dans ses sous-ensembles ; les exemplaires d'une même pièce partagent leur maillage.
- Matières PBR : celles du modèle ouvert (verre, peinture vernie, plastique, métal des voitures Forza), le matériau donné à
  la pièce dans VLCAD, sinon sa couleur. Verre et plastiques transparents en mélange alpha ; vernis : KHR_materials_clearcoat.
- Normales exactes sur les pièces de CAO.
- Pas de textures ni de coordonnées de texture, pas de niveaux de détail ni de réduction des triangles.

Licence : GNU GPL v3 ou ultérieure, comme VLCAD.
