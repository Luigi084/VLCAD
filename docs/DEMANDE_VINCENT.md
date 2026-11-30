# Demande de Vincent Belloy (ingénieur modélisation SolidWorks / ZWCAD, co-auteur de VLCAD)

Objectif exprimé : pouvoir **remplacer SolidWorks dans un usage professionnel**.
Reçu le 30/11/2026 (via Luigi), avec une vidéo d'exemple tournée sur **ZW3D 2027** (la 3D de ZWSOFT).

## 1. Ce que montre la vidéo (ZW3D)

Modélisation d'un écrou taraudé puis mise en plan, en une vingtaine de secondes :

1. **Ruban à onglets** (Modèle, Surfaces, Direct Edit, Soudures, Reverse Engineering, Échange de données,
   Réparer, PMI, Outils, Simulation…) : grandes **icônes avec libellé**, regroupées par blocs nommés
   (« Import », « Modifier bloc », « Modifier maillage », « Créer courbe », « Analyse »…).
2. **Arbre d'historique** à gauche : CSYS par défaut → Esquisse1 → Révolution1_Base → Esquisse2 →
   Extrusion1_Soustraire → Fil (taraudage) → « FIN DU MODÈLE ».
3. **Taraudage cosmétique / réel** choisi dans une liste de tailles normalisées.
4. **Menu contextuel** riche au clic droit dans la vue 3D.
5. **Mise en plan** : choix d'un gabarit (A0…A4, ANSI / DIN / ISO), cadre et cartouche, vues générées
   (dessus avec le six-pans, vue de côté avec le filetage représenté), cotes (Ø40, 12, 40, 4×R5).

## 2. Écart avec VLCAD alpha 0.14

| Attendu (vidéo / SolidWorks) | VLCAD aujourd'hui |
|---|---|
| Ruban à icônes, blocs nommés | Menus texte + barre d'esquisse texte |
| Arbre d'historique modifiable | Liste de pièces, pas d'historique |
| Esquisse contrainte, cotes pilotantes | Esquisse modifiable à la main, sans contraintes |
| Révolution, extrusion, enlèvement | Oui (depuis l'esquisse), mais non rejouables |
| Taraudage / perçage normalisé | Non (diamètre de trou seulement) |
| Congés / chanfreins 3D sur arêtes | Non (seulement modification d'un congé existant) |
| Mise en plan : gabarits, cartouche, cotes | Projection 1/3/6 vues sans cartouche ni cotes |
| Assemblages contraints | Non (import d'assemblages STEP, vue éclatée) |
| Édition directe | Oui : longueur, trou, rayon d'arrondi |
| Devis intégré | Oui (absent de SolidWorks / ZW3D) |

## 3. Point honnête sur « remplacer SolidWorks »

SolidWorks représente plusieurs centaines d'années-homme de développement. VLCAD peut viser un
**remplacement pour un périmètre défini** : pièces mécaniques usinées / imprimées, petits assemblages,
mises en plan de fabrication. Hors de portée à moyen terme : surfaces complexes de classe A, simulation
avancée, tôlerie et mécano-soudure complètes, bibliothèques de composants du commerce intégrées.

Interopérabilité : les fichiers natifs SolidWorks (`.sldprt`, `.sldasm`, `.slddrw`) sont un format
fermé que VLCAD ne pourra pas lire ; l'échange se fait en **STEP** (pièces et assemblages) et
**DXF / DWG** (plans). L'historique de construction ne passe dans aucun format d'échange.

## 4. Feuille de route révisée (proposée)

| Version | Contenu | Pourquoi maintenant |
|---|---|---|
| alpha 0.15 | **Ruban à icônes** (onglets Esquisse, Fonctions, Édition directe, Évaluer, Mise en plan, Devis), jeu d'icônes VLCAD cohérent (SVG, clair / sombre), menu contextuel enrichi | Demande directe de Vincent, visible tout de suite, base pour toutes les fonctions suivantes |
| alpha 0.16–0.18 | **Contraintes d'esquisse** et cotes pilotantes (solveur) | Fondation du paramétrique |
| alpha 0.19–0.22 | **Arbre d'historique** : esquisse → extrusion / révolution / enlèvement, modifiable et rejoué ; « FIN DU MODÈLE » déplaçable | Cœur de SolidWorks / ZW3D |
| ensuite | Perçages et **taraudages normalisés** (ISO M, gabarits), congés / chanfreins sur arêtes, répétitions, symétrie, coque | Fonctions de la vidéo |
| ensuite | **Mise en plan** : gabarits A4…A0 ISO, cartouche, vues associatives, cotation, export PDF / DXF | Livrable attendu par un bureau d'études |
| ensuite | Assemblages contraints, nomenclature reliée au devis | Remplacement complet du flux pièce → plan → devis |

## 5. Questions à poser à Vincent

1. Quels types de pièces fait-il le plus (usinage, tôlerie, plastique injecté, mécano-soudé) ?
2. Ses plans suivent-ils un cartouche d'entreprise précis (fichier DWG / DXF à fournir) ?
3. Normes de mise en plan : ISO (méthode européenne) uniquement ?
4. Taille habituelle des assemblages (10, 100, 1 000 pièces) ?
5. Fonctions SolidWorks qu'il utilise chaque jour, par ordre d'importance (top 10).
6. Raccourcis clavier / souris SolidWorks à reproduire (molette, clic milieu, « S »…) ?
