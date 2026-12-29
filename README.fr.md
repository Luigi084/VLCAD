<p align="center"><a href="README.md">English</a> · <b>Français</b></p>

<p align="center">
  <img src="docs/images/logo.png" alt="VLCAD" width="640">
</p>

<p align="center">
  <b>Logiciel de CAO / DAO mécanique — Windows, Linux et macOS</b><br>
  Concevoir · Modéliser · Produire<br>
  Un logiciel de <b>Luigi Laplace</b> et <b>Vincent Belloy</b>
</p>

<p align="center">
  <a href="https://vlcad.crea-dictive.fr"><b>⬇ Télécharger VLCAD</b></a> ·
  <a href="https://github.com/Luigi084/VLCAD/releases/latest">Dernière version</a> ·
  <a href="CHANGELOG.md">Nouveautés</a> ·
  <a href="docs/notice/VLCAD-Notice-fr.pdf">Notice d'utilisation (PDF)</a> ·
  <a href="CONTRIBUTING.fr.md">Contribuer</a>
</p>

---

VLCAD ouvre vos fichiers STEP et STL, permet de les mesurer, de les modifier directement, d'en tirer des plans 2D
et des devis de fabrication, et de créer des pièces à partir d'esquisses (dessin, import DXF ou SVG).

> **Version bêta** (depuis la bêta 0.1, décembre 2026) : VLCAD est utilisable pour du vrai travail et reste en
> développement actif. Vérifiez toujours les cotes, plans et devis produits.

**Langues** : français, anglais, allemand, espagnol et italien. Sous Windows, la langue se choisit à l'installation ;
sous Linux et macOS, VLCAD prend la langue du système. Elle se change à tout moment : menu **Aide > Langue**.

## Téléchargement et installation

Les versions sont disponibles sur **[vlcad.crea-dictive.fr](https://vlcad.crea-dictive.fr)** et dans les
[versions GitHub](https://github.com/Luigi084/VLCAD/releases/latest).

- **Windows 10 / 11 (64 bits)** : `VLCAD-Setup-….exe`. Double-clic, choix du dossier (Program Files par défaut),
  c'est tout. Pour mettre à jour, il suffit de lancer le nouvel installateur : réglages, tarifs et devis sont conservés.
- **Linux (64 bits)** : `VLCAD-…-x86_64.AppImage`. Rendez le fichier exécutable (clic droit > Propriétés >
  « Exécutable », ou `chmod +x`), puis double-clic. Rien à installer.
- **macOS 14.4 (Sonoma) ou plus récent, Mac Intel et Apple Silicon** : `VLCAD-…-macos-universal.dmg`
  (application universelle, une seule pour tous les Mac). Ouvrez l'image disque et glissez VLCAD sur le
  dossier Applications. Si une version n'a que `VLCAD-…-macos-x86_64.dmg` (Mac Apple Silicon de GitHub
  indisponibles lors de la compilation), elle tourne aussi sur Apple Silicon grâce à Rosetta 2.
- **Mises à jour automatiques** : à chaque lancement, si une nouvelle version est publiée, une fenêtre présente
  ses nouveautés et propose de l'installer en un clic, ou de sauter cette version (menu Aide pour vérifier à la main
  ou désactiver).

L'installateur n'est pas signé : Windows peut afficher « Windows a protégé votre ordinateur » ; cliquez sur
« Informations complémentaires » puis « Exécuter quand même ».

Sur Mac, l'application n'est pas encore signée par un compte développeur Apple : à la première ouverture, macOS
refuse de la lancer. Ouvrez **Réglages Système > Confidentialité et sécurité**, descendez jusqu'au message
concernant VLCAD et cliquez **« Ouvrir quand même »** (une seule fois). Ou, dans le Terminal :
`xattr -dr com.apple.quarantine /Applications/VLCAD.app`

## Notice d'utilisation

Une **notice d'utilisation complète en PDF**, illustrée de captures d'écran, accompagne de l'installation jusqu'à la
mise en plan, aux assemblages, à la tôlerie et aux devis : [français (VLCAD-Notice-fr.pdf)](docs/notice/VLCAD-Notice-fr.pdf)
· [anglais (VLCAD-Manual-en.pdf)](docs/notice/VLCAD-Manual-en.pdf). Elle est refaite à chaque version (captures prises
automatiquement dans le logiciel) et jointe à chaque [version publiée sur GitHub](https://github.com/Luigi084/VLCAD/releases/latest).

## Aperçu

| | |
|---|---|
| ![Vue 3D d'un assemblage STEP](docs/images/vue-3d.png) | ![Vue éclatée](docs/images/vue-eclatee.png) |
| **Assemblage STEP** ouvert en quelques secondes, une pièce par élément, propriétés et masse. | **Vue éclatée** animée, à activer à tout moment pour découvrir un assemblage inconnu. |
| ![Mise en plan 3 vues](docs/images/mise-en-plan.png) | ![Édition directe](docs/images/edition-directe.png) |
| **Mise en plan** automatique (1, 3 ou 6 vues, méthode européenne, arêtes cachées) vers une esquisse modifiable, un DXF ou un PDF à l'échelle avec cartouche. | **Clic droit sur une face** : mesures, vue normale, esquisse, édition directe (longueur, alésage, rayon…), pièce. |
| ![Devis](docs/images/devis.png) | ![Logo SVG extrudé](docs/images/import-svg.png) |
| **Devis** calculé depuis la géométrie (matière, procédé, quantités), export PDF et CSV. | **Import SVG** d'un logo dans l'esquisse, puis extrusion en solide. |
| ![Contraintes d'esquisse](docs/images/contraintes.png) | ![Thème clair](docs/images/theme-clair.png) |
| **Contraintes et cotes pilotantes** : horizontale, verticale, tangente… et cotes qui redessinent l'esquisse. | **Thème clair** ou sombre (commande `theme clair`), icônes adaptées. |
| ![Arbre de construction](docs/images/historique.png) | ![Déplacer à la souris jusqu'au contact](docs/images/deplacer.png) |
| **Arbre de construction** : double-clic sur une fonction ou une esquisse pour la modifier, la pièce se recalcule. | **Déplacer à la souris** : on glisse une flèche, la pièce s'accroche au contact, aux faces et aux axes des autres pièces (STEP ou STL). |
| ![Couleurs automatiques d'un 3MF](docs/images/couleurs.png) | ![Changer la couleur d'une pièce](docs/images/couleur-dialogue.png) |
| **Une couleur par objet** à l'ouverture (STEP, OBJ, 3MF, STL) : les objets identiques ont la même couleur. | **Clic droit > Couleur…** : la couleur d'une pièce, et d'un coup celle de tous les objets identiques. |
| ![Choix des arêtes d'un congé](docs/images/conge-aretes.png) | ![Congé suivi après modification](docs/images/conge.png) |
| **Congés et chanfreins** : clic sur les arêtes ou sur une face (toutes ses arêtes), surlignées en orange. | Le congé est une **fonction de l'arbre** : rayon modifiable, suivi quand la pièce change (ici boîte passée de 50 à 80 mm). |
| ![Vue en coupe](docs/images/coupe.png) | ![Lignes cachées supprimées](docs/images/lignes-cachees.png) |
| **Vue en coupe** : un plan (Face, Arrière, Dessus, Dessous, Gauche, Droite ou une face plane) déplacé au curseur, coupe remplie en bleu ; **propriétés de la section** (aire en mm², centre de gravité, moments quadratiques) par pièce et au total. | **Styles d'affichage** comme SolidWorks : ombré avec ou sans arêtes, lignes cachées supprimées (ici) ou en pointillés, filaire ; perspective, fond réglable. |
| ![Choix du matériau](docs/images/materiau.png) | ![Copier-coller d'un assemblage](docs/images/copier-coller.png) |
| **Matériaux de l'industrie** (72, désignations EN / AISI) : recherche, masse de la pièce, aspect métal ou plastique ; masse totale et centre de gravité de l'ensemble. | **Ctrl+C / Ctrl+V** : la copie arrive décalée à côté (ici le M200 complet collé deux fois), historique et matériau conservés ; aussi dans l'esquisse, avec les contraintes. |
| ![Barre d'outils au clic](docs/images/barre-contextuelle.png) | ![Mesure au survol](docs/images/mesure-survol.png) |
| **Barre d'outils au clic** sur une face ou une arête (comme SolidWorks) : esquisse, longueur, congé, chanfrein, coupe, mesure… ; elle s'efface quand la souris s'éloigne. | **Mesure au survol** en mode Mesure : diamètre, rayon, aire, longueur, courbure de l'élément sous le curseur. |
| ![Plans de référence](docs/images/plans-reference.png) | ![Extrusion jusqu'à un plan](docs/images/extrusion-jusqua.png) |
| **Plans de référence** : décalé, par 3 points, milieu, perpendiculaire à une arête, incliné ; esquisse et coupe sur un plan. Ici un cylindre ajouté depuis « Plan 1 » jusqu'à la face du dessus. | **Conditions de fin d'extrusion** : borgne, à travers tout, plan milieu, jusqu'à un plan ou une face plane (avec décalage), 2e direction. |
| ![Assistant IA](docs/images/assistant-ia.png) | ![Axes et points de référence](docs/images/axes-points.png) |
| **Assistant IA** (Claude, ChatGPT ou un serveur Ollama) : la demande en français, l'IA lit les pièces (faces, arêtes, historique) et construit dans VLCAD ; un Ctrl+Z annule toute la demande. | **Axes et points de référence** : axe d'un cylindre, d'une arête, de 2 points ou de 2 plans ; points sur sommet, centre, coordonnées ; ici un plan perpendiculaire à l'axe du tube. |
| ![Extrusion jusqu'à une face courbe](docs/images/extrusion-face-courbe.png) | ![IA personnalisée](docs/images/ia-personnalisee.png) |
| **Extrusion jusqu'à une face courbe** (cylindre, cône, sphère…) : ici un pied qui monte du plan Dessus jusqu'au tube, la face est prolongée au besoin. | **IA personnalisée** : votre propre serveur d'IA, joignable depuis Internet (https), avec identifiant et mot de passe ; il construit dans VLCAD par ses outils (voir `docs/IA_PERSONNALISEE.md`). |

## Fonctions disponibles

**Interface**
- Ruban à icônes par métier (Accueil, Esquisse, Fonctions, Édition directe, Évaluer, Mise en plan, Devis),
  menus complets, raccourcis clavier, ligne de commande, thèmes sombre et clair.
- Clic droit sur une face (même en sélection de pièces) : mesurer, regarder la face, esquisse sur la face, contour DXF,
  édition directe ; sur la pièce : propriétés et masse, masquer, isoler, éclater, supprimer.
- Mises à jour automatiques : chaque nouvelle version publiée est proposée au lancement (version sautable).
- Interface en français, anglais, allemand, espagnol ou italien (Aide > Langue).

**Arbre de construction**
- Fonctions de chaque pièce dans l'arbre (boîte, cylindre, extrusion, enlèvement, révolution, balayage, congé,
  chanfrein, coque, répétitions linéaire et circulaire, symétrie, déplacement) avec leur esquisse ; double-clic pour modifier,
  la pièce se recalcule ; suppression d'une fonction.
- Congés et chanfreins sur arêtes : clic sur les arêtes ou sur une face ; les arêtes sont retrouvées quand la pièce
  change en amont (allongée, trou agrandi…). Sur une pièce STEP, modification directe. Ctrl+clic pour choisir
  plusieurs arêtes puis un seul congé ; la dernière valeur est reprise.
- Coque : clic sur les faces à retirer (ouvertures), épaisseur des parois vers l'intérieur ou l'extérieur ; sans
  face, pièce creuse fermée.
- Répétitions linéaires (une ou deux directions) et circulaires de fonctions : trous, enlèvements, bossages,
  révolutions… Modifier l'original met les copies à jour ; aperçu en direct, avertissement si des copies tombent hors
  de la pièce.
- Symétrie de fonctions, ou de toute la pièce (dessiner une moitié, la symétriser), par rapport à un plan de base, un
  plan de référence ou une face plane.
- Symétrie d'esquisse : contrainte « Symétrique » (deux lignes, cercles ou arcs par rapport à une ligne d'axe) et
  copie miroir liée des entités (dessiner une moitié, la symétriser) ; géométrie de construction (axes et repères en
  trait mixte, hors profil) ; un demi-profil dessiné contre l'axe est refermé pour une révolution.
- Balayage : un profil fermé suit un chemin dessiné dans une première esquisse (lignes et arcs bout à bout, ou un
  cercle) ; l'esquisse du profil s'ouvre perpendiculaire au début du chemin. Tubes cintrés, mains courantes, rainures
  circulaires ; profil et chemin modifiables depuis l'arbre.
- Cotes nommées (Outils > Cotes nommées) : « épaisseur = 3 », « largeur = épaisseur * 12 » ; un nom se tape dans
  n'importe quelle case de valeur (extrusion, boîte, congé, coque, répétition…) ou se lie aux cotes d'esquisse (clic
  droit sur une fonction) ; changer une cote met à jour toutes les pièces liées d'un coup.
- Pièces importées : le corps de départ et les modifications directes apparaissent comme formes figées.

**Assemblage**
- Une couleur par objet à l'ouverture d'un fichier à plusieurs objets (STEP, OBJ, 3MF…) ; les objets identiques
  (vis, roulements, copies) partagent la même couleur ; un châssis nettement plus gros que le reste reste en gris neutre.
- Clic droit > Couleur… : changer la couleur d'une pièce, avec option « appliquer aux objets identiques » ;
  couleurs enregistrées dans le projet.
- Déplacer une pièce à la souris (touche G, flèches X, Y, Z) avec accroches : contact, appui face contre face, faces alignées,
  axes alignés, centres ; pas d'arrondi selon le zoom, Maj pour un déplacement libre ; ou ΔX, ΔY, ΔZ tapés dans
  le panneau du déplacement.
- Déplacer d'une distance selon X, Y, Z ou la normale d'une face, avec arrêt au contact de la pièce rencontrée (jeu réglable).

**Fichiers**
- Projet natif `.vlcad` (pièces, positions, matières, historique, esquisse et contraintes) : enregistrement et
  réouverture instantanés. Format ouvert et documenté : [docs/FORMAT_VLCAD.md](docs/FORMAT_VLCAD.md).
- Assemblage de fichiers comme SolidWorks : un `.vlpart` par pièce (avec son `.step`), un `.vlasm` par sous-ensemble,
  chemins relatifs et absolus, fichiers introuvables gardés et recherchés, seuls les fichiers modifiés réécrits ; un
  sous-ensemble utilisé plusieurs fois reste un seul fichier ; Fichier > Pack and Go copie l'assemblage et tous ses
  fichiers dans un dossier. Sous-ensembles réorganisés par glisser-déposer dans l'arbre.
- Import STEP (assemblages séparés en pièces, arborescence des sous-ensembles, noms et positions conservés), STL,
  OBJ (une pièce par objet) et 3MF (une pièce par objet du plateau, fichiers de Bambu Studio / Orca / PrusaSlicer
  compris) ; export STEP avec l'arborescence et les exemplaires des pièces identiques, export STL.
- Plugins au choix pour d'autres formats (Outils > Plugins) : [docs/PLUGINS.md](docs/PLUGINS.md).
- Import DXF et SVG dans l'esquisse, export DXF (calques, traits cachés en pointillés).

**3D**
- Affichage rapide et multithread, vue éclatée animée, sélection de pièces ou de faces, plans Face / Arrière,
  Dessus / Dessous, Gauche / Droite et origine en pointillés, repère X / Y / Z en bas à gauche.
- Vue en coupe : plan Face, Arrière, Dessus, Dessous, Gauche, Droite ou parallèle à une face plane (clic droit),
  déplacé au curseur, côté coupé inversable, coupe remplie en bleu. Propriétés de la section : aire (mm²), centre de gravité, moments quadratiques,
  par pièce et au total des pièces cochées, copiables.
- Mise en plan cotée (Plan 2D en DXF) : cotes d'encombrement, repères de perçage regroupés (« 4 × M6 », lamages,
  fraisures), cotes de position des trous, axes, filetages dessinés selon ISO 6410.
- Plan imprimable : PDF vectoriel à l'échelle (et / ou DXF) sur une feuille ISO 5457 de l'A4 à l'A0, échelle ISO 5455
  automatique ou imposée, cartouche ISO 7200 (titre, numéro, auteur, société, matériau, échelle, masse, date, symbole
  de projection européenne), nomenclature au-dessus du cartouche ; plusieurs feuilles (plan d'ensemble, une feuille
  par sous-ensemble puis une par pièce, PDF de plusieurs pages).
- Mise en plan éditable (Fichier > Mise en plan), enregistrée dans le projet : feuilles, vues qui suivent les pièces,
  cotes manuelles associatives (horizontale, verticale, alignée, entre arêtes parallèles, diamètre, rayon, angle,
  chanfrein) avec tolérances
  (±, écarts, ajustements H7 / g6, cotes limites), bulles de repère, symboles d'état de surface ISO 1302, cadres de
  tolérance géométrique ISO 1101 et références, symboles de soudure ISO 2553 et texte libre, accroche aux sommets,
  centres et milieux d'arêtes ; vues projetées alignées, vues auxiliaires, coupes hachurées (droites, obliques,
  brisées, demi-coupes), vues de détail agrandies et développés de tôle ; nomenclature déplaçable ; export PDF et DXF.
  L'assistant IA peut faire le plan sur demande écrite : feuilles, vues, coupes, détails, cotes avec tolérances et
  annotations.
- Tôlerie (Esquisse > Tôle) : le contour fermé d'une esquisse devient une plaque d'épaisseur constante, avec des
  rabats pliés sur les côtés cliqués (angle jusqu'à 180°, longueur droite, vers le haut ou le bas), rayon intérieur de
  pliage et facteur K (DIN 6935 ou imposé), rayon propre à chaque pli (ourlets écrasés) ; rabat sur une partie d'un
  côté (retraits de début et de fin), rabats sur un rabat (retours en U ou en C, marches en Z, profils en chapeau),
  avec dégagements de pliage (entailles rectangulaires ou oblongues), dégagements
  d'angle ronds ou carrés là où deux rabats se rejoignent, identiques en 3D et à plat ; rabat ajouté par clic droit
  sur un bord de la plaque ; développé avec les perçages et enlèvements faits ensuite, exporté en DXF avec les lignes
  de pliage (calque PLIAGE) ou montré dans la mise en plan.
- Filetages modélisés (Fonctions > Filetage, ou clic droit sur une face cylindrique) : filet hélicoïdal réel sur un
  arbre ou dans un trou, désignations ISO 261 / 262 de M1,6 à M30 en pas gros et fins, ou diamètre et pas libres ;
  filet à gauche ; les taraudages de l'assistant de perçage peuvent aussi être modélisés.
- Nomenclature (Outils > Nomenclature) : pièces identiques regroupées avec leur quantité, matériau, masses unitaire et
  totale, encombrement ; par sous-ensemble (indentée, repères 2.1, 2.2…) ; export CSV et tableau sur le plan 2D.
- Détection d'interférences (Évaluer > Assemblage) : volume commun de chaque paire de pièces visibles en mm³, en
  rouge, pièces en contact listées à part.
- Contraintes d'assemblage (onglet Assemblage) : coïncidence et distance entre faces planes, arêtes et sommets
  (sommet sur sommet, sommet sur plan, arête dans un plan, arêtes alignées), concentricité entre faces cylindriques ou
  coniques ou arêtes circulaires, parallélisme, angle, tangence (cylindre sur plan, deux cylindres) ; distance ou
  angle entre un minimum et un maximum (coulisse, charnière) ; un clic sur un élément de chaque pièce et la pièce se
  place (translation et rotation) ; pièces fixes, contraintes dans l'arbre avec leur état, contraintes redondantes
  signalées, degrés de liberté restants de chaque pièce ; glisser une pièce à la souris en respectant ses
  contraintes ; aperçu de chaque nouvelle contrainte avant validation, avec inversion du sens ; recalage automatique
  après la modification ou le déplacement d'une pièce ; répétition linéaire ou circulaire de composants.
- Analyse des surfaces (Évaluer > Surfaces) : zébrures (bandes continues = raccord tangent, cassées = arête vive) ou
  carte de courbure (couleur selon le plus petit rayon local, échelle logarithmique de R ≥ 1000 mm à R ≤ 1 mm).
- Styles d'affichage : ombré avec arêtes, ombré, lignes cachées supprimées, lignes cachées en pointillés, filaire ;
  perspective ou projection parallèle ; fond en dégradé ou uni, couleurs au choix (modèles VLCAD, clair, SolidWorks,
  CATIA…) ; touche **Espace** : choix de l'orientation (6 vues, isométrique, normale à la face sélectionnée).
- Souris : molette = zoom, molette enfoncée (ou Alt / Option + clic gauche glissé, pratique sur trackpad) = rotation,
  clic droit glissé (ou Ctrl / Maj + molette) = translation.
- Mesures (touche M) : distances, diamètres, rayons, angles, entraxes, courbures ; cotes conservées à l'écran.
- Distance entre 2 points (Maj+M) : point A, point B, accroche aux sommets, résultat en mm et en cm.
- Calculs dans toutes les cases de valeur : « 200 mm - 50 mm » puis Entrée donne 150 mm (mm, cm, m, °).
- Matériaux de l'industrie (72, désignations normalisées) par pièce, avec leur aspect ; masse de chaque pièce dans les
  propriétés, fenêtre Masse (total et centre de gravité des pièces cochées).
- Copier / coller (Ctrl+C / Ctrl+V : copie décalée à côté, historique conservé), Ctrl+A, sélection multiple
  (Ctrl / Maj + clic), suppression de plusieurs pièces ; dans l'esquisse, copier-coller avec les contraintes.
- Export d'image de la vue (PNG, JPEG, jusqu'à 4K).
- Barre d'outils au clic sur une face ou une arête (fonctions possibles à côté du curseur), menu clic droit d'arête
  (congé, chanfrein, mesure), mesure au survol en mode Mesure, commandes grisées quand elles ne s'appliquent pas.
- Assistant IA : Claude (API Anthropic), ChatGPT (API OpenAI), serveur Ollama ou **IA personnalisée** (votre
  serveur, protocole « VLCAD ↔ IA locale » v1 révision 9 : connexion par identifiant, fichiers, capture de la vue,
  historique, compléments pendant la réponse, modification d'un message envoyé, file d'attente) ;
  clés et jetons dans le coffre du système ; l'IA lit le modèle et construit (esquisses, extrusions, révolutions,
  congés, coques, répétitions, symétries, balayages, cotes nommées, plans, axes, points, matériaux, mesures) ;
  un Ctrl+Z annule toute une demande.
- Primitives (boîte, cylindre), éclatement d'une pièce en solides séparés.

**Édition directe des pièces importées** (sans historique de construction)
- Changer une longueur (étirer / raccourcir une paroi ; trous et découpes suivent sans se déformer), y compris un axe
  ou un arbre directement depuis sa face cylindrique.
- Diamètre d'un trou / alésage, déplacement d'un trou (débouchant ou borgne).
- Rayon d'un congé ou d'un angle arrondi.
- Tout s'annule avec Ctrl+Z.

**Esquisse 2D → 3D**
- Lignes, rectangles, cercles, arcs, congés et chanfreins entre deux lignes, grille et saisie au clavier.
- Modification des longueurs, angles, rayons ; affichage de toutes les cotes.
- **Contraintes** : horizontale, verticale, coïncidente, parallèle, perpendiculaire, égale, tangente, concentrique,
  fixe, milieu, point sur ; **cotes pilotantes** (longueur, Ø, R, angle, distance) modifiables par double-clic ;
  degrés de liberté restants affichés, contraintes incompatibles refusées avec la contrainte en cause.
- Esquisse sur un plan, un plan de référence ou une face ; extrusion (nouvelle pièce, ajout, enlèvement) borgne,
  à travers tout, plan milieu, jusqu'à un plan ou une face plane (avec décalage) ou une face courbe (prolongée), en
  1 ou 2 directions ; révolution.
- Plans de référence : décalé d'un plan ou d'une face, par 3 points, milieu de deux plans, perpendiculaire à une
  arête, incliné autour d'un axe X / Y / Z de l'origine (sans pièce) ou d'une arête ; dans l'arbre, avec esquisse et
  vue en coupe sur le plan (pièces inclinées : esquisse sur un plan incliné, puis extrusion).
- Axes de référence (arête, cercle, cylindre ou cône, 2 points, intersection de 2 plans) et points (sommet, point
  cliqué, centre de cercle ou de face, milieu d'arête, coordonnées) ; plan perpendiculaire à un axe par un point.
- Perçages normalisés aux centres des cercles de l'esquisse : simple (passage ISO 273 ou Ø libre), taraudé (foret de
  taraudage, filetage non modélisé), lamé pour vis ISO 4762 (DIN 974-1), fraisé pour vis ISO 10642, de M3 à M20,
  débouchant ou borgne ; valeurs proposées d'après les normes, modifiables.
- Passage esquisse ↔ 3D (F3), l'esquisse restant affichée en 3D à sa place.

**Plans et fabrication**
- Projection 2D des pièces (rapide ou exacte, multithread) en 1, 3 ou 6 vues.
- Devis : 19 matières et tarifs modifiables (usinage CNC, impression 3D, découpe laser / plasma, tôlerie),
  marge, TVA, numérotation, logo et conditions de l'entreprise, export PDF et CSV, historique.

## Fonctions prévues

Feuille de route vers un modeleur paramétrique complet (ordre prévu) :

1. ~~Contraintes d'esquisse et cotes pilotantes~~ : **disponibles depuis l'alpha 0.16** ; ~~symétrie~~ (**alpha 0.36**).
   Restent à venir : relations posées automatiquement pendant le tracé, déplacement à la souris d'une esquisse
   contrainte.
2. ~~Historique paramétrique~~ : **premier niveau disponible depuis l'alpha 0.17** (arbre des fonctions modifiable).
   Reste : esquisses liées aux faces (suivi quand la pièce change).
3. **Fonctions 3D** : ~~congés et chanfreins sur arêtes~~ (**disponibles depuis l'alpha 0.19**) ; ~~coque,
   répétitions linéaires et circulaires, symétrie~~ (**disponibles depuis l'alpha 0.34**) ; ~~balayage, cotes
   nommées~~ (**disponibles depuis l'alpha 0.35**) ; ~~perçages normalisés (taraudages, lamages, fraisages)~~
   (**disponibles depuis la bêta 0.2**) ; ~~filetages et taraudages modélisés~~ (**disponibles depuis la bêta 0.5**).
Après la réunion du 3 décembre 2026 avec Vincent (démonstration SolidWorks / CATIA), l'ordre détaillé des
versions 0.21 à 0.27 est dans [docs/REUNION_2026-12-03.md](docs/REUNION_2026-12-03.md) : copier-coller, matériaux
et masse par pièce, plans de référence, coque, répétitions, symétrie, balayage, zébrures, interférences, puis
assemblages contraints.

4. **Mise en plan complète** : ~~cartouche, PDF à l'échelle à imprimer~~ (**disponibles depuis la bêta 0.7**) ;
   ~~plusieurs feuilles~~ (**disponible depuis la bêta 0.10**) ; ~~cotation manuelle, vues de coupe et de détail~~
   (**disponibles depuis la bêta 0.11**) ; ~~cotes d'angle et de chanfrein, tolérances, bulles, états de surface, vues
   projetées alignées et auxiliaires, coupes brisées et demi-coupes~~ (**disponibles depuis la bêta 0.12**) ;
   ~~cotes entre arêtes parallèles, coupes obliques~~ (**disponibles depuis la bêta 0.15**) ;
   ~~feuille de nomenclature, cotes arête – point~~ (**disponibles depuis la bêta 0.16**) ;
   ~~nomenclature (BOM)~~ (**disponible depuis la
   bêta 0.4**, liaison aux devis à venir) ; ~~cotation automatique, repères de perçage, filetages ISO 6410~~
   (**disponibles depuis la bêta 0.6**).
5. **Assemblages** avec contraintes entre pièces : ~~coïncidence, distance, concentricité~~ (**disponibles depuis la
   bêta 0.2**) ; ~~parallélisme, angle, tangence, recalage automatique~~ (**disponibles depuis la bêta 0.3**) ;
   ~~arborescence de sous-ensembles gardée à l'import et à l'export STEP~~ (**disponible depuis la bêta 0.8**) ;
   ~~assemblages de fichiers de pièces séparés (.vlasm, .vlpart avec leur STEP, chemins relatifs et absolus)~~
   (**disponibles depuis la bêta 0.9**) ; ~~glisser-déposer dans l'arbre, nomenclature indentée, Pack and Go~~
   (**disponibles depuis la bêta 0.10**) ; ~~contraintes sur arêtes et sommets, bornes, degrés de liberté, glisser
   contraint~~ (**disponibles depuis la bêta 0.14**) ; ~~aperçu des contraintes avec inversion, répétition linéaire et
   circulaire de composants~~ (**disponibles depuis la bêta 0.15**) ; ~~répétition de composants paramétrique,
   contraintes d'engrenage et de pignon-crémaillère~~ (**disponibles depuis la bêta 0.16**). Plus tard : contrainte de
   came.
6. ~~Tôlerie (plis, mise à plat)~~ (**disponible depuis la bêta 0.12** : plaque et rabats ; **bêta 0.13** : perçages
   dans le développé, rabat par clic sur une arête, rayon par pli et ourlets écrasés, développé dans la mise en plan ;
   **bêta 0.14** : rabats en retrait, dégagements de pliage et d'angle ; **bêta 0.15** : rabats sur un rabat —
   profils en U, en C, en Z et en chapeau ; **bêta 0.16** : facteur K selon le matériau, longueur des rabats à
   l'arête vive). Plus tard : rabat sur un arc du contour, import `.blend`.

## Compiler depuis les sources

- **Linux** : `./build_linux.sh` (indique les paquets à installer), puis `./package_linux.sh` pour l'AppImage.
- **Windows** : Visual Studio 2022, CMake et vcpkg (`VCPKG_ROOT`), puis `build_windows.bat` et
  `package_windows.bat` (Inno Setup 6.3+ pour l'installateur).
- **macOS** : Xcode, CMake, Ninja et vcpkg (`VCPKG_ROOT`), puis `./build_macos.sh` ; `./package_macos.sh` pour
  une application autonome (une architecture). L'application universelle est assemblée par la publication
  automatique (compilations Intel et Apple Silicon fusionnées, `package_macos_universal.sh`).
- Détails : [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md), [docs/INSTALLATEUR.md](docs/INSTALLATEUR.md),
  [docs/APPIMAGE.md](docs/APPIMAGE.md). Publication d'une version : [docs/PUBLIER.md](docs/PUBLIER.md).

C++20, Qt 6, Open CASCADE Technology. 41 suites de tests automatiques (`ctest`).

**Traductions** : les textes sont écrits en français dans les sources (`vt("…")`) ; les catalogues
`src/resources/i18n/<langue>.json` donnent leur traduction. `python3 tools/i18n/i18n.py check` vérifie qu'aucun
texte ne manque (aussi lancé par `ctest`) ; `python3 tools/i18n/i18n.py missing de` liste ce qui reste à traduire.

## Contribuer et forker

VLCAD est un logiciel libre, et **il avance plus vite avec vous**. Signalez un bogue avec le fichier qui le
montre, corrigez une traduction, essayez-le sur votre système, proposez ou réalisez une fonction : voir
**[CONTRIBUTING.fr.md](CONTRIBUTING.fr.md)**. Les traductions allemande, espagnole et italienne, en particulier,
attendent une relecture par des personnes dont c'est la langue.

Vous pouvez aussi **forker VLCAD** et l'adapter à vos besoins, sous GPL (votre version reste libre, sous un autre
nom : voir [NOTICE.md](NOTICE.md)). Si vos changements peuvent servir à d'autres, une demande de fusion est le
meilleur moyen de les partager.

## Auteurs

VLCAD est un projet de logiciel de **Luigi Laplace** et **Vincent Belloy**.

- **Luigi Laplace** — conception, développement et maintenance.
- **Vincent Belloy** — ingénieur en modélisation (SolidWorks, ZWCAD) : besoins métier, retours d'utilisation
  et orientation du logiciel vers un usage professionnel.

## Licence

© 2026 **Luigi Laplace** et **Vincent Belloy**. VLCAD est un logiciel libre sous **licence publique générale GNU
version 3 ou ultérieure** ([LICENSE](LICENSE)) : utilisez-le, étudiez-le, modifiez-le et partagez-le, y compris
commercialement, à condition que les versions dérivées restent libres. Le nom et le logo « VLCAD » sont réservés,
et les contributions se font selon un accord de contribution : voir [NOTICE.md](NOTICE.md) et
[docs/CLA.md](docs/CLA.md). Les versions compilées sont gratuites. Bibliothèques tierces :
[THIRD_PARTY.md](THIRD_PARTY.md).
