# PROJECT_STATUS — VLCAD

Version actuelle : **beta 0.18** (CMake : 0.18.0). Historique détaillé : `CHANGELOG.md`.

## Architecture
- `cao_core` : tâches en arrière-plan (`TaskScheduler`), registre des commandes texte, version générée (`core/Version.h`). Sans GUI, sans OpenCASCADE.
- `cao_ai` : assistant IA sans GUI — outils sur le document (`AiTools`, notice), formats des API Anthropic / OpenAI / Ollama (`AiProtocol`), coffre des clés (`SecretStore`), IA personnalisée : client WebSocket RFC 6455 sur QSslSocket (`WsClient`) et protocole « VLCAD ↔ IA locale » v1 (`CustomAi` : adresses, déclarations et validation des outils, connexion, seq, reconnexion, fichiers). Panneau : `ui/AiPanel`.
- `cao_geom` : géométrie sans GUI (OpenCASCADE) — document et historique, plans de référence (`RefGeometry`), import/export STEP/STL/DXF, import OBJ / 3MF (`MeshIO` : lecteurs, archive zip via zlib), esquisse 2D et modification des cotes (`SketchEdit`, copie miroir liée), contraintes et solveur d'esquisse (`SketchSolver`, symétrie à trois entités), carte de courbure (`Curvature` : courbure principale aux nœuds du maillage d'affichage), interférences (`Interference` : volume commun par paire, contacts), perçages normalisés (`HoleWizard` : table M3–M20, outil de révolution, volumes exacts), contraintes d'assemblage (`Assembly` : coïncidence, distance, concentricité, parallélisme, angle, tangence entre faces, arêtes et sommets, bornes min / max, sortie des points plats d'orientation, références rafraîchies, solveur de Levenberg-Marquardt sur les mouvements rigides, pas de norme minimale, translation seule essayée d'abord, deux sens essayés par concentricité ; degrés de liberté par le noyau de la jacobienne, contraintes redondantes ; glisser contraint : point saisi tiré vers le curseur puis contraintes remises exactement), historique de construction (`Feature` : fonctions + `rebuildPart`, identifiants stables, outils gardés pour les répétitions), coque / répétitions / symétrie (`Pattern` : `FaceRef`, `shellSolid`, transformations), balayage (`Sweep` : chemin d'un seul tenant, repère du profil, `MakePipeShell`), déplacement jusqu'au contact (`Contact` : rayons sur maillage fin, grille 2D), profils et extrusion, booléens, trous, mesures, projection 3D → 2D (`Projection`, HLR exact), grandeurs de chiffrage (`QuoteMetrics`).
- Projection rapide : `HLRBRep_PolyAlgo` sur des copies maillées + `CurveFit` (chaînage des segments, reconstruction droites / arcs / cercles avec garde-fou sur le pas angulaire).
- Maillage d'affichage : `DisplayMesh` (une fois par géométrie partagée, jamais deux threads sur la même).
- Calcul parallèle : `geom/Parallel.h` (`parallelFor`, threads standard). Projection : groupes de recouvrement + découpage par pièce (`Projection.cpp`), modèle de coût calibré (0,35).
- `cao_quote` : devis sans GUI (Qt Core) — tarifs JSON (`Tariffs`), calcul par procédé (`Quote`).
- application Qt Widgets (`src/ui`) : `MainWindow`, `OcctViewport` (vue 3D), `SketchCanvas` (esquisse 2D), `QuoteDialogs` (tarifs, devis, PDF / CSV).
- Données utilisateur : `tarifs.json` et `devis/*.json` dans le dossier de données de l'application (Windows : `%APPDATA%\VLCAD\VLCAD`, Linux : `~/.local/share/VLCAD/VLCAD`).
- Index des pièces : identique dans `Document`, la vue 3D et l'arbre. Toute modification structurelle passe par `syncFromDocument()` / `setParts()`.
- Annuler / rétablir 3D : `Document::checkpoint()` AVANT chaque modification (instantanés ; les formes OpenCASCADE sont partagées, donc peu coûteux).

## Technologies
C++20, Qt 6 (≥ 6.4), OpenCASCADE (testé 7.6.3 sous Linux ; 8.0.1 via vcpkg sous Windows, avec Qt 6.11.3), CMake. Windows : Visual Studio 2022 + vcpkg. Linux : paquets système (Fedora KDE visé, Ubuntu 24.04 vérifié). Licence : GNU GPL v3 ou ultérieure (`LICENSE`, `NOTICE.md`).

## État par module

| Module | État | Vérifié par |
|---|---|---|
| Vue 3D, navigation, vues standard | terminé | utilisateur (Windows), Claude (Linux, écran virtuel) |
| Ouvrir STEP / STL, exporter STEP / STL | terminé | utilisateur + tests |
| STEP éclaté en pièces nommées (assemblages, multi-corps) | **alpha 0.01** | tests + essai GUI Linux |
| Export STEP avec une pièce nommée par entrée | **alpha 0.01** | tests |
| Arbre : visibilité (case), renommage (F2), suppression (Suppr) | **alpha 0.01** | essai GUI Linux |
| Annuler / rétablir les modifications 3D | **alpha 0.01** | tests + essai GUI Linux |
| Mesure : sommet, arête, face, pièce, 2 éléments, courbure | **alpha 0.01** | tests + essai GUI Linux |
| Cotes affichées en 3D (longueur, Ø, angle), conservables | **alpha 0.01** | essai GUI Linux |
| Modifier le diamètre d'un trou (agrandir / réduire, débouchant / borgne) | **alpha 0.01** | tests (volumes exacts) + essai GUI Linux |
| Éclater une pièce en corps séparés | **alpha 0.01** | tests (splitSolids) |
| DXF : lecture / écriture R12, contour de face → DXF | terminé | tests (utilisateur : ctest vert) |
| Esquisse : ligne, rectangle, cercle, arc, accrochages, saisie | terminé | utilisateur (polygone) + tests |
| Esquisse sur face, ajout / coupe | terminé | tests (Linux) ; non confirmé par l'utilisateur |
| Convertir les entités (clic sur une référence en pointillés) | alpha 0.01 | essai GUI Linux |
| Tarifs et matériaux modifiables (JSON) | **alpha 0.02** | tests + essai GUI Linux |
| Devis : CNC, impression 3D, laser, plasma, fabrication ; PDF, CSV, historique | **alpha 0.02** | tests (prix recalculés à la main) + PDF généré et relu |
| Projection 3D → 2D (6 vues, côte à côte, 3 vues européennes, arêtes cachées) vers esquisse ou DXF | **alpha 0.02** | tests + essai GUI Linux |
| Esquisse : modifier longueur / angle / rayon / Ø, angle entre 2 lignes, éclater les polylignes | **alpha 0.02** | tests + essai GUI Linux |
| Esquisse : affichage des cotes (case « Cotes ») | **alpha 0.02** | tests + essai GUI Linux |
| Édition directe : longueur (étirer / raccourcir), déplacer un trou, rayon d'arrondi ; menu clic droit | **alpha 0.13** | 12 tests + châssis M200 + essai GUI Linux |
| Projet natif .vlcad (pièces + esquisse), modifié / enregistrer, récents | **alpha 0.12** | 6 tests + M200 + essai GUI Linux |
| Ruban à icônes (7 onglets, 57 icônes sombre / clair), onglet Esquisse automatique | **alpha 0.15** | essai GUI Linux (Xvfb, 1400 px, 2 thèmes) |
| Arbre de construction : fonctions modifiables (extrusion, enlèvement, révolution, boîte, cylindre, déplacement), esquisse rouverte, recalcul | **alpha 0.17** | 4 + 1 tests + essai GUI (boîte 80 mm, trou Ø 6 -> Ø 12 à travers tout, volumes vérifiés) |
| Déplacer une pièce (X, Y, Z, normale de face), aller au contact | **alpha 0.17** | 2 tests (boîtes, diagonale, cylindre, sphère, maillage) + essai GUI + M200 |
| Plans de référence (nommés Face / Arrière, Dessus / Dessous, Gauche / Droite depuis la 0.22) + origine en pointillés, choix du plan d'esquisse au clic, translation souris | **alpha 0.17** | essai GUI |
| Déplacer à la souris (trièdre de flèches) avec accroches : contact, faces, axes, centres ; pas d'arrondi selon le zoom | **alpha 0.18** | 3 tests + essai GUI (boîtes, M200) |
| Longueur d'un axe depuis sa face cylindrique (côté clic ou opposé) | **alpha 0.18** | 1 test + 4 axes M200 + essai GUI |
| Couleurs par objet (identiques = même couleur), clic droit > Couleur… avec objets identiques, couleur enregistrée | **alpha 0.19** | 2 + 1 tests + M200 + cube_gears.3mf + OBJ + essai GUI |
| Congés et chanfreins sur arêtes (fonctions de l'arbre, arêtes retrouvées après recalcul) ; pièces STEP en direct | **alpha 0.19** | 4 + 1 tests + essai GUI (boîte, M200) |
| Version macOS universelle (Intel + Apple Silicon, .dmg, macOS 14.4+), mises à jour sur Mac | **alpha 0.20** (.dmg livré à partir de la 0.21) | CI complète (2 Mac, 17 tests, auto-tests) + **utilisateur : .dmg lancé sur Mac Intel, macOS 15** |
| Vue en coupe (Face, Arrière, Dessus, Dessous, Gauche, Droite / face plane, curseur, coupe remplie), propriétés de section par pièce et au total | **alpha 0.21** | 4 tests (aires, inerties, Huygens, plan incliné, pièces partagées) + essai GUI (boîte, M200) |
| Styles d'affichage (5), perspective, fond réglable, Espace = orientation | **alpha 0.21** | essai GUI (M200, captures de chaque style) |
| Bibliothèque de 72 matériaux (désignations normalisées), matériau par pièce (aspect), masse automatique, masse totale et centre de gravité | **alpha 0.24** | 3 tests (cohérence, masses, liens devis) + essai GUI (M200 : 3,4642 kg en 5754 et 10,3796 kg en 316L, recalculés à la main) |
| Copier / coller / tout sélectionner (pièces décalées avec historique, esquisse avec contraintes), sélection multiple | **alpha 0.24** | 3 tests (contraintes internes, renumérotation, décalage) + essai GUI (68 pièces collées 2 fois, esquisse) |
| Export image de la vue (PNG / JPEG, jusqu'à 4K) | **alpha 0.24** | essai GUI (JPEG taille de vue, PNG 3840 × 2160) |
| Barre d'outils au clic sur face / arête, menu clic droit d'arête, mesure au survol, commandes grisées selon la sélection | **alpha 0.26** | essai GUI (M200) |
| Assistant IA (Claude, ChatGPT, Ollama) : 17 outils sur le document (axes, points et fin jusqu'à une face en 0.30), notice, coffre des clés, plan d'abord, un Ctrl+Z par demande | **alpha 0.29** | 8 tests (`test_ai`) + essai GUI avec un faux serveur Ollama |
| Axes de référence (arête, cercle, cylindre / cône, 2 points, 2 plans) et points (sommet, point cliqué, centre de cercle / face, milieu d'arête, coordonnées) ; plan perpendiculaire à un axe ; extrusion jusqu'à une face courbe prolongée | **alpha 0.30** | 4 tests (`test_refplanes`, `test_ai`) + essai GUI (tube Ø 40) |
| Plugins téléchargeables (Outils > Plugins), programmes séparés ; plugin Forza (zips de voitures, .carbin, .modelbin) | **beta 0.17** | 3 tests + tests du plugin (3 systèmes) + Civic Type R réelle + essai GUI Linux |
| Glisser-déposer de fichiers sur la fenêtre ; plugins d'export (Fichier > Exporter avec un plugin), plugin GLB ; export STL des maillages importés corrigé | **beta 0.18** | 2 tests + tests du plugin + validateur glTF de Khronos + relecture dans Blender + essai GUI Linux |
| Assemblages : répétition de composants paramétrique (copies qui suivent l'original, modifiable par double-clic, copies indépendantes sur demande, aussi en .vlasm v3), contraintes d'engrenage et de pignon-crémaillère ; tôlerie : facteur K selon le matériau (table modifiable), longueur des rabats à l'arête vive extérieure / intérieure ; mise en plan : feuille de nomenclature sur plusieurs colonnes, cote arête – point ; notice : 35 captures ; format 15 | **beta 0.16** | 2 nouveaux cas (`test_assembly`), 1 (`test_project`), 1 (`test_fileassembly`), 1 (`test_sheetmetal`), 1 (`test_drawingmodel`), 2 cas étendus (`test_project`, `test_ai`) + essai GUI (répétition linéaire créée, original déplacé de 30 mm en Z : copies suivies ; double-clic : 3 → 5 positions, pas 60 ; table des facteurs K, « selon le matériau » ; feuille de nomenclature ; cote arête – point de 10 mm) + notice capturée et composée en fr et en en |
| Notice d'utilisation PDF français / anglais (32 captures prises par le logiciel, `--capture-notice`), jointe aux versions ; tôlerie : rabats sur un rabat ; mise en plan : cote entre arêtes parallèles, coupe oblique ; assemblages : aperçu des contraintes avec inversion, répétition linéaire / circulaire de composants ; IA : `pattern_components` (39 outils) ; format 14 | **beta 0.15** | 1 nouveau cas (`test_sheetmetal`), 1 (`test_drawingmodel`), 1 (`test_assembly`), 1 (`test_ai`), 2 cas étendus (`test_project`, `test_ai`), `test_customai` (39 outils) + essai GUI (dialogue « Rabats sur le rabat », profil en C construit ; cote entre arêtes et coupe oblique cliquées dans l'éditeur ; aperçu d'une coïncidence retourné puis validé ; répétitions circulaire et linéaire, axe pris sur une arête) + notice capturée et composée en fr et en en |
| Assemblages : contraintes sur arêtes et sommets (sommet sur sommet / plan / axe, arête dans un plan, arêtes alignées, cercle concentrique), bornes min / max de distance et d'angle, degrés de liberté et contraintes redondantes dans l'arbre, glisser une pièce en respectant ses contraintes ; mise en plan par l'assistant IA (7 outils) ; tôlerie : rabats en retrait, dégagements de pliage (rectangulaires, oblongs) et d'angle (ronds, carrés) identiques en 3D et à plat ; format 13 | **beta 0.14** | 4 nouveaux cas (`test_assembly`), 2 (`test_sheetmetal`), 1 (`test_ai`), 1 cas étendu (`test_project`), `test_customai` (38 outils) + essai GUI (cube glissé sur une plaque, axe coulissant dans son alésage, arête choisie pour une coïncidence ; plan d'une platine fait par les outils de l'IA, rouvert dans l'éditeur ; tôle à 3 rabats avec dégagement d'angle rond et un rabat en retrait) |
| Tôlerie, suite : perçages et enlèvements faits après la tôle reportés dans le développé (plaque et parois des rabats, déplacements pris en compte), rabat par clic droit sur une arête, rayon par pli et ourlets écrasés, développé dans la mise en plan ; mise en plan : tolérances géométriques ISO 1101, références, soudures ISO 2553, accroche au milieu des arêtes, nomenclature déplaçable ; format 12 | **beta 0.13** | 3 nouveaux cas (`test_sheetmetal`), 2 (`test_drawingmodel`), 2 cas étendus (`test_project`) + essai GUI (bac en U avec un pli R6, rabat ajouté par clic droit sur une arête, vue « développé », cadre de tolérance, référence, soudure) |
| Tôlerie : tôle depuis une esquisse (plaque, rabats pliés à 1–180° vers le haut ou le bas, rayon intérieur, facteur K DIN 6935 ou imposé), développé en direct et en DXF (calque PLIAGE) ; mise en plan annotée (cotes d'angle et de chanfrein, tolérances, bulles, états de surface ISO 1302, texte), vues projetées alignées, vues auxiliaires, coupes brisées, demi-coupes ; format 11 | **beta 0.12** | 6 tests (`test_sheetmetal`, nouveau), 4 nouveaux cas (`test_drawingmodel`), 1 (`test_project`) + essai GUI (bac 80 × 45, 3 rabats dont un vers le bas, développé 128,33 × 69,16 relu dans le DXF ; épaisseur passée à 1 mm ; plan du bloc chanfreiné : cotes d'angle 135° et de chanfrein, bulle, état de surface, texte, vue projetée, vue auxiliaire, coupe brisée et demi-coupe) |
| Mise en plan éditable enregistrée dans le projet (format 10) : feuilles, vues standard qui suivent le modèle, cotes manuelles associatives (horizontale, verticale, alignée, Ø, R), vues de coupe hachurées et de détail, export PDF / DXF ; contraintes gardées pour un composant introuvable ; sous-ensembles vides ; une feuille par sous-ensemble | **beta 0.11** | 7 tests (`test_drawingmodel`), 1 (`test_project`), 2 (`test_fileassembly`) + essai GUI (boîte : 3 vues, cotes 100 et 40, coupe A-A, détail B, glisser + Ctrl+Z, enregistré, rouvert, PDF / DXF ; sous-ensemble vide créé, rempli, vidé, enregistré en .vlasm et relu ; contrainte en attente rétablie par « Rechercher… » ; plan de 7 feuilles) |
| Glisser-déposer dans l'arbre, nomenclature par sous-ensemble (indentée), sous-ensemble utilisé deux fois = un seul .vlasm placé deux fois, Pack and Go ; plan sur plusieurs feuilles (ensemble + une feuille par pièce, PDF multipage, DXF côte à côte) | **beta 0.10** | 2 tests (`test_fileassembly`), 1 (`test_bom`), 1 (`test_sheet`) + essai GUI (Socle glissé dans Visserie puis à la racine, Ctrl+Z ; nomenclature indentée de Machine ; plan 3 vues de Machine en 4 feuilles DXF + PDF relus par pdfinfo / pdftoppm / ezdxf) |
| Assemblage de fichiers : .vlasm (assemblages, sous-ensembles) -> .vlpart (+ .step) par chemins relatifs / absolus / dossier / recherche, composants introuvables gardés, fichiers modifiés seuls réécrits, exemplaires mis à jour, conflits, insertion d'un fichier existant | **beta 0.9** | 7 tests (`test_fileassembly`) + essai GUI (.vlcad éclaté en 10 fichiers, rouvert, fichier introuvable puis retrouvé, réenregistré sans réécriture, sous-ensemble inséré dans un autre assemblage) |
| Arborescence d'assemblage : sous-ensembles dans l'arbre (regrouper, placer, sortir, renommer, dissoudre, visibilité), import et export STEP avec l'arbre, les noms et les exemplaires, format 9 | **beta 0.8** | 1 test (`test_editing`), 2 tests (`test_project`) + essai GUI (STEP Machine / Bras ouvert, pièces déplacées, regroupées, annulées, renommées, enregistrées, exportées et relues) |
| Plan imprimable : feuille ISO 5457 (A4 à A0), échelle ISO 5455 automatique ou imposée, cartouche ISO 7200 avec symbole de projection, PDF vectoriel à l'échelle, cotes à taille papier ; assistant IA en révision 9 du protocole (compléments, modification d'un message, file d'attente, nom affiché) | **beta 0.7** | 6 tests (`test_sheet`), `test_drafting`, 1 nouveau test (`test_customai`) + PDF relus par pdfinfo / pdftoppm + essai GUI (bride en DXF + PDF A3 1:1, boîte 800 mm en A3 1:5 ; assistant contre un faux serveur rév. 9) |
| Mise en plan cotée (encombrement, repères de perçage « 4 × M6 », positions, axes, filetages ISO 6410) ; filetages plus rapides (contact analytique, calculs en parallèle) ; profil des taraudages corrigé | **beta 0.6** | 5 tests (`test_drafting`), 13 tests (`test_thread`) + plans DXF relus par ezdxf + essai GUI (Plan 2D coté en 3 vues, projet de la bêta 0.5 corrigé à l'ouverture) |
| Filetages et taraudages modélisés (hélice réelle, ISO 261 / 262 M1,6 à M30, pas gros / fins / libres, à gauche) : fonction Filetage, perçage taraudé modélisé, outil IA `create_thread` ; volumes précis des surfaces gauches | **beta 0.5** | 11 tests (`test_thread`), `test_ai`, `test_customai` + essai GUI (taraudage d'un trou Ø 6,8 → M8, perçage passé en M8 × 1 à gauche, volumes égaux au calcul à la main) |
| Nomenclature (regroupement des pièces identiques, masses, encombrement, CSV, tableau dans le plan DXF, outil IA) ; onglets Accueil et Fonctions à 1366 px | **beta 0.4** | 5 tests (`test_bom`), `test_ai`, `test_customai` + essai GUI (5 pièces, CSV, plan DXF relu par ezdxf) |
| Contraintes de parallélisme, d'angle et de tangence ; recalage automatique après modification ou déplacement (même étape d'annulation) ; format 7 | **beta 0.3** | 14 tests (`test_assembly`) + essai GUI (rouleau tangent à une plaque) |
| Perçages normalisés (simple, taraudé, lamé ISO 4762, fraisé ISO 10642, M3–M20, débouchant / borgne, répétables) ; contraintes d'assemblage (coïncidence, distance, concentricité, pièce fixe, arbre, Résoudre) ; Déplacement avec rotation ; format 6 | **beta 0.2** | 9 tests (`test_holes`), 11 (`test_assembly`), `test_ai` + essai GUI (plaque percée, vis dans un alésage) |
| Passage en bêta ; détection d'interférences (volumes communs en rouge, contacts, pièces non vérifiables) ; outil IA `check_interferences` ; .dmg réessayé | **beta 0.1** | 3 tests (`test_interference`), `test_ai`, `test_update` + essai GUI (deux boîtes, 4 000 mm³) |
| Symétrie d'esquisse (contrainte « Symétrique », copie miroir liée, géométrie de construction, révolution d'un demi-profil refermé sur l'axe) ; zébrures (programme GLSL) et carte de courbure avec échelle | **alpha 0.36** | 10 tests (`test_symmetry`), 6 (`test_curvature`) + essai GUI (demi-profil symétrisé, révolution, zébrures, coupe, courbure) |
| Balayage (chemin dans une esquisse, profil dans une esquisse perpendiculaire au départ, ajout / enlèvement, profil et chemin modifiables) ; cotes nommées (tableau, formules entre cotes, noms tapés dans les cases de valeur, liens aux cotes d'esquisse, recalcul de toutes les pièces liées) ; 2 outils IA | **alpha 0.35** | 4 tests (`test_sweep`), 2 (`test_equations`), `test_expression`, `test_ai` + essai GUI (tube cintré, boîte liée) |
| Coque (faces retirées, intérieur / extérieur, creux fermé), répétitions linéaire (2 directions) et circulaire de fonctions, symétrie de fonctions ou de la pièce ; aperçu en direct, avertissement des copies hors pièce ; 4 outils IA | **alpha 0.34** | 9 tests (`test_pattern`), `test_project` (format 4), `test_ai` + essai GUI (plaque percée, boîtier) |
| Interface en 5 langues (français, anglais, allemand, espagnol, italien) : 1 834 textes, catalogues JSON embarqués, langue choisie à l'installation Windows ou langue du système, menu Aide > Langue avec redémarrage ; README anglais / français | **alpha 0.33** | `test_i18n` (5 cas) + `test_i18n_catalogs` (vérification des 4 catalogues) + essai GUI dans les 5 langues |
| Distance entre 2 points (accroche aux sommets, mm et cm) ; calculs dans les cases de valeur ; congé / chanfrein sur plusieurs arêtes au Ctrl+clic avec valeur mémorisée ; déplacement de pièce par ΔX ΔY ΔZ | **alpha 0.32** | 7 tests (`test_expression`, `test_editing`) + essai GUI (bloc 60 × 40 × 30) |
| IA personnalisée : protocole « VLCAD ↔ IA locale » v1 (connexion par identifiant, jeton d'appareil, WebSocket, 22 outils, fichiers, accord, reprise, Ctrl+Z par tour) | **alpha 0.31** | 12 tests (`test_customai`, faux serveur) + essai GUI (http, https, wss) |
| Plans de référence (décalé, 3 points, milieu, perpendiculaire à une arête, incliné sur arête ou, en 0.28, autour d'un axe de l'origine), esquisse et coupe sur un plan ; extrusion plan milieu, jusqu'à un plan / une face plane (décalage), 2 directions | **alpha 0.27** | 14 tests (`test_refplanes`) + essai GUI (bloc 60 × 40 × 30) |
| Contraintes d'esquisse (11 relations) et cotes pilotantes, solveur, degrés de liberté, refus des conflits | **alpha 0.16** | 11 tests + essai GUI Linux (rectangle, tangente, cotes, extrusion) |
| Import OBJ et 3MF (objets, composants, fichiers séparés, unités) | **alpha 0.16** | 10 tests + 80 fichiers 3MF du consortium + 24 OBJ + essai GUI |
| Clic droit sur face / pièce (mesures, vue normale, esquisse, édition directe, masquer / isoler) | **alpha 0.16** | essai GUI Linux (M200 et 3MF) |
| Import SVG dans l'esquisse (logos), courbes en segments + arcs | **alpha 0.11** | 12 tests + 1 500 SVG réels + essai GUI Linux (import puis extrusion) |

## En préparation pour la bêta 0.17
- Tôlerie : rabat sur un arc du contour, choix « matière à l'intérieur / pli à l'extérieur » (position du rabat par
  rapport au bord de la plaque).
- Assemblages : contrainte de came ; aperçu pendant le choix du deuxième élément ; répétition de composants le long
  d'une courbe ou selon une répétition de fonction.
- Mise en plan : coupe oblique brisée ; nomenclature : colonnes choisies (masse, matériau…).
- Notice : à relire par Vincent et par un anglophone.
- Limites connues (bêta 0.16) : les copies d'une répétition de composants sont fixes et ne reçoivent pas les
  contraintes de l'original (pour les contraindre : « Rendre les copies indépendantes ») ; une copie dont l'original
  n'est plus dans le document devient indépendante. Engrenage et pignon-crémaillère lient les mouvements à partir de la
  position actuelle, sans dents (pas de calage angulaire, pas d'entraxe imposé : à placer par les autres contraintes) ;
  la crémaillère se désigne par une arête droite seulement. Facteur K selon le matériau : la table est celle de
  l'ordinateur au moment du réglage (les facteurs sont copiés dans la pièce ; changer la table ne refait pas les pièces
  existantes) ; longueur à l'arête vive : prise à la tangence prolongée au-delà de 90°. Feuille de nomenclature : une
  feuille, les lignes en trop sont signalées mais pas reportées sur une deuxième feuille. Cote arête – point : l'arête
  est désignée par son milieu (arête droite seulement).
- Limites connues (bêta 0.15) : l'aperçu d'une contrainte est une fenêtre modale (la vue ne tourne pas pendant
  l'aperçu) ; la cote entre arêtes ne prend que des arêtes droites, parallèles dans la vue à 0,5° près ; coupe oblique
  à trait droit seulement ; rabats sur un rabat : pas de dégagement au bout d'un rabat suivant, pli de la suite vers
  l'intérieur du profil sans contrôle de collision avec la plaque (rabats qui se recoupent en 3D refusés par la
  construction).
- macOS : la bêta 0.13.1 publie une image disque même sans le job arm64 (Mac Apple Silicon de GitHub saturés,
  job jamais attribué) ; à surveiller (assemblage sur macos-15-intel, jamais essayé).
- Limites connues des assemblages (bêta 0.14) : degrés de liberté calculés dans la position actuelle (une contrainte
  dégénérée à cet endroit, distance nulle entre deux axes ou deux points par exemple, peut compter un degré de trop) ;
  une contrainte n'est dite redondante que si elle ne retire rien du tout (une contrainte en partie redondante,
  coïncidence de plans dont le parallélisme est déjà imposé, ne l'est pas) ; le glisser suit le curseur dans le plan
  de l'écran qui passe par le point saisi, la position est calculée à chaque mouvement de souris (assemblage de
  plusieurs dizaines de pièces liées : glisser saccadé) ; une borne se règle par la fenêtre de la contrainte, pas à
  sa création ; arêtes autres que droites ou circulaires refusées.
- Limites connues de la mise en plan par l'IA : les cotes se posent à 10 mm de la pièce du côté extérieur de la
  vue, sans éviter les autres cotes ; points désignés par leur position 3D (un point caché derrière un autre dans la
  vue se distingue par sa profondeur, que l'IA doit lire dans drawing_view_points) ; changement de format : vues
  réparties proportionnellement, sans nouvelle mise en page.
- Limites connues de la tôlerie : un seul contour extérieur par tôle ; rabats sur les côtés droits du contour
  extérieur seulement (pas sur un arc, ni sur un trou, ni sur un autre rabat) ; le pli commence au bord de la plaque ;
  dégagement d'angle seulement là où deux rabats sans retrait se rejoignent, retiré de la plaque (pas des zones
  pliées) ; sans dégagement d'angle, deux rabats d'un même coin laissent un coin ouvert de R + t ; rabats qui se
  chevauchent à plat signalés, rabats qui se recoupent en 3D refusés ; dans le développé, seuls les perçages et
  enlèvements perpendiculaires à une zone plane et entièrement dedans sont repris (trous obliques, à cheval sur un
  pli, répétitions, symétries, congés : non repris et nommés à l'export) ; le facteur K affiché dans le dialogue est
  celui du rayon de la tôle (chaque pli a le sien).
- Limites connues de la mise en plan éditable : cotes accrochées aux sommets, aux centres de cercles et aux milieux
  des arêtes droites (pas aux arêtes elles-mêmes) ; une cote suit la pièce si son point garde la même place relative
  dans la pièce, sinon elle est « en l'air » à refaire ; coupes brisées à marches d'équerre ; hachures de pièces
  voisines alternées sans recherche de contact ; le plan éditable n'existe que pour l'ensemble ouvert ; une nouvelle
  vue posée sur une feuille pleine peut en chevaucher une autre ; symboles de soudure : 4 symboles élémentaires,
  sans symbole complémentaire (plat, convexe, concave) ni soudure des deux côtés ; le triangle d'une référence suit
  la direction de sa ligne (poser la lettre perpendiculairement à la surface).
- Limites connues du plan sur plusieurs feuilles (export « Plan 2D ») : pièce représentée par son premier exemplaire,
  3 vues imposées ; format et échelle des feuilles de sous-ensemble et de pièce toujours automatiques.
- Limites connues du plan imprimable : format paysage seulement à partir de l'A3 ; les cases trop longues du cartouche
  sont réduites jusqu'à 2,5 mm puis abrégées.
- Assistant IA : à essayer contre le vrai serveur (révision 9 testée contre un faux serveur seulement ; les outils de
  mise en plan, contre aucun modèle réel).
- Limites connues de la cotation automatique : cotes de position depuis les bords de la vue seulement ; repères des
  trous qui ne sont des cercles dans aucune vue omis ; phase des filets fixée par l'axe X du repère du filetage.
- Numérotation : bêta 0.19 = 0.19.0 ; une correction de la bêta 0.18 serait la bêta 0.18.1 (0.18.1).

## Vérifié pour la bêta 0.16
- `test_assembly` (19 cas, 2 nouveaux) : répétition paramétrique : copies refaites quand l'historique, le matériau ou
  la place de l'original changent ; nombre passé de 3 à 5 puis 2 (copies ajoutées, retirées) ; copie supprimée restée
  supprimée ; refus (aucune pièce, nombre hors 2–500, pas nul, copie prise comme source) ; Ctrl+Z ; copies rendues
  indépendantes ; source supprimée. Engrenage R20 / R10 : roue A tournée de 10° → B à −20°, même sens → +20° ;
  crémaillère : 20 mm × 10° en radians = 3,49 mm ; projet relu au format 15 ; degrés de liberté : chaque roue garde
  1 rotation et 1 translation, aucune contrainte redondante.
- `test_project` (14 cas, 1 nouveau) : répétitions de composants relues (copies, copie supprimée) ; feuille de
  nomenclature et cote arête – point relues ; tôle : longueur à l'arête vive et facteurs K du matériau relus (format 15).
- `test_fileassembly` (9 cas, 1 nouveau) : répétition dans un `.vlasm` version 3, copie relue à 200 mm selon Y.
- `test_sheetmetal` (13 cas, 1 nouveau) : longueurs à l'arête vive extérieure et intérieure (90° et plus), rabat trop
  court refusé, facteur K choisi selon R / t et selon le matériau (nom exact, puis famille).
- `test_drawingmodel` (13 cas, 1 nouveau) : feuille de nomenclature : 40 lignes en A4 = 1 colonne et 8 lignes en
  trop, A3 paysage = 2 colonnes, 400 lignes en trop signalées, tableau trop haut signalé ; cote arête – point = 40.
- `test_ai` : `pattern_components` paramétrique (décrit par `describe_document`, répétition 1 passée à 3 puis 6
  positions, refus) ; cote `edge_point` de 80 mm ; `bom_sheet` « 1 colonne ». `test_customai` : 39 outils.
- Catalogues : 0 manquant, 0 inutilisé dans les 4 langues (2 793 textes) ; ctest 41/41 en C et en fr_FR.UTF-8 ;
  analyse clang (-Wall) des fichiers modifiés sans nouvel avertissement.
- Essai GUI (Xvfb) : répétition linéaire de 3 positions, groupe dans l'arbre, copies en italique ; original déplacé de
  30 mm selon +Z : les copies suivent ; double-clic sur la répétition : 5 positions au pas de 60 (2 copies ajoutées) ;
  dialogue de tôle : « selon le matériau », table des facteurs K, longueur des rabats ; éditeur de plan : bouton
  « Nomenclature » (feuille 2 avec le tableau seul, cartouche « — Nomenclature »), cote « Arête – point » de 10 mm.
  Engrenage et crémaillère : vérifiés par les tests et la capture de la notice (dialogue de la contrainte), pas cliqués
  à la souris.
- Notice : 35 captures en français et en anglais sans échec, PDF composés (weasyprint).

## Vérifié pour la bêta 0.15
- `test_sheetmetal` (12 cas, 1 nouveau) : rabat de 20 portant un retour de 10 vers le haut (profil en C) : volume,
  boîte (y de -4 à 60, z jusqu'à 28), développé à 2 plis (longueur 2 BA + 30, aire exacte, lignes de pliage à
  -BA/2 et -(BA + 20 + BA/2)), 3 zones (dont le retour, normale -Z, dépliage d'un point exact) ; même retour vers le
  bas (marche en Z, texte « BAS ») ; chapeau à 2 rabats suivants = 3 plis ; angle de 200° refusé ; format 14.
- `test_drawingmodel` (12 cas, 1 nouveau) : parallélogramme de face : cote entre ses côtés inclinés = 2400 / √2000
  (53,67), extrémités de l'arête sur la feuille (√2000) ; arête du bas (non parallèle) et arête vue en bout : cotes en
  l'air (2) ; coupe oblique à 45° par l'axe du trou d'un bloc : vue calculée, « COUPE B-B », 2 traits forts, plus de
  10 hachures dans une face de 40√2 × 60, trait mixte incliné à 45° sur la vue mère, cache distinct après changement
  d'angle, retournée, hors de la pièce : impossible et signalée.
- `test_project` : coupe oblique (angle 30°, point du trait) et cote entre arêtes relues, format 14 ; rabats suivants
  relus (format 14).
- `test_assembly` (17 cas, 1 nouveau) : répétition circulaire d'une patte avec historique (4 positions) : copies
  « Patte (2) » à « (4) », identifiants uniques, contrainte restée sur l'original, demi-tour exact (x de -30 à -20),
  historique rejoué identique ; répétition linéaire de deux pièces (premier numéro libre, « Socle (3) » à y = 95…105,
  pièce fixe gardée) ; aucune pièce ne bouge à la résolution ; indice invalide ignoré ; copie d'une copie numérotée
  comme l'original (« Patte (7) »).
- `test_ai` (17 cas, 1 nouveau) : `pattern_components` circulaire (6 vis : 5 copies) puis linéaire, refus (pas nul,
  1 position, pièce inexistante), un Ctrl+Z ; cote `parallel` de 80 entre les arêtes avant et arrière, refus d'un
  sommet, coupe oblique à 30° décrite « oblique, trait à 30° ». `test_customai` : 39 outils.
- Catalogues : 0 manquant, 0 inutilisé dans les 4 langues ; ctest 41/41 en C et en fr_FR.UTF-8.
- Essai GUI (Xvfb) : dialogue de tôle, bouton « Rabats suivants », 2 rabats ajoutés, pièce construite en profil fermé ;
  cote « Entre arêtes » (arête surlignée au survol, cote 20) et coupe oblique en diagonale de la vue de dessus
  (angle 32,01° relu dans ses propriétés) ; coïncidence : aperçu (pièce retournée sur la plaque), « Inverser le sens »,
  OK (pièce affleurante, 1 contrainte) ; répétition circulaire 4 positions autour de Z, puis linéaire de 3 pièces
  selon une arête choisie dans la vue (6 copies).
- Notice : 32 captures en français et en anglais sans échec, PDF composés (weasyprint).

## Vérifié pour la bêta 0.14
- `test_assembly` (16 cas, 4 nouveaux) : sommet (30, 0, 0) d'un cube posé sur le sommet (10, 10, 10) d'un autre par
  une translation pure (boîte 10…20 sur les trois axes), puis à 5 mm ; sommet sur le dessus d'une plaque (z = 10) ;
  arête verticale couchée dans le dessus (direction horizontale, milieu à z = 10) ; arêtes alignées (milieu en y = 0,
  z = 10) ; arête circulaire d'un disque concentrique à un alésage (centre en (20, 20)) ; refus : tangence sur une
  arête, angle ou concentricité sur un sommet, angle entre un plan et une arête. Bornes : distance 5…15 ramenée de 30
  à 15, laissée en place à 15 (aucun mouvement), ramenée de 1 à 5 ; angle 0…30° ramené de 50° à 30° ; projet :
  bornes, sommet et arête relus (format 13), bornes inversées refusées, format inchangé sans ces éléments. Degrés de
  liberté : cube posé = 3 (2 translations, 1 rotation), côté contre côté = 1 translation, affleurement = 0 ; un
  parallélisme en plus = 1 contrainte redondante (la 4e) ; sans pièce fixe, la première est la référence ; axe dans
  un alésage = 2 (1 translation, 1 rotation) ; borne non atteinte : ni degré retiré ni redondance. Glisser : cube
  tiré de (+5, +7, +20) : glisse de (5, 7) sans décoller ; une pièce posée sur le même bâti fixe ne bouge pas ; pièce
  fixe refusée ; pièce libre : translation exacte ; axe tiré de côté : reste centré dans l'alésage et monte de 8 mm ;
  borne de 30 : la course s'arrête au dessus à z = 40.
- `test_sheetmetal` (11 cas, 2 nouveaux) : rabat en retrait de 10 et 15 mm : partie pliée de 75 mm, volume exact
  (plaque moins deux entailles 2 × 4, pli, paroi), aire du développé exacte, lignes de pliage à x = 10 et 85, zone de
  la paroi et plaque sans l'entaille ; oblong : entaille droite de 3 mm et demi-disque Ø 2 (volume et aire exacts) ;
  sans dégagement : plaque entière ; retrait de 1 mm : entaille de 1 mm ; retraits plus longs que le côté, retrait
  négatif, entaille qui coupe la plaque en deux : refusés. Dégagement d'angle rond Ø 8 : rabats de 96 et 56 mm,
  volume et aire exacts (quart de disque retiré) ; carré de 8 : quart de 4 × 4 retiré ; pas de dégagement au sommet
  d'un rabat en retrait.
- `test_ai` (16 cas, 1 nouveau) : platine 120 × 80 × 8 percée ; feuille (3 vues, cartouche, auteur), points du
  dessus (centres Ø 6,5), cote horizontale de 120, Ø 6,5 H7, entraxe aligné de 116,619 ; refus (nombre de points,
  point absent avec renvoi à drawing_view_points, Ø sur un sommet) ; coupe A-A à travers un trou, détail 4:1, vues
  ajoutées sans chevauchement et dans la feuille ; référence A, cadre de localisation Ø A, parallélisme sans
  référence refusé, symbole inconnu refusé, état de surface, soudure tout autour, texte ; tolérance ±0,1 ajoutée,
  coupe supprimée (5 vues → 4) ; A3 au 1:2 à une vue ; 10:1 sur A4 signalé ; un Ctrl+Z défait toute la demande.
- `test_project` (13 cas, 1 étendu) : rabat en retrait, dégagements oblongs et carrés relus (format 13) ; réglages par
  défaut : format inchangé. `test_customai` : 38 outils déclarés et valides.
- Essai GUI (Xvfb, en anglais ; textes nouveaux encore en français dans l'interface anglaise avant traduction) :
  plaque fixe, axe concentrique et cube posé (projet préparé par un programme) : arbre « 2 pièce(s) encore libre(s) »,
  « Axe » libre en 1 translation et 1 rotation, « Cube » en 2 translations et 1 rotation, parallélisme marqué
  redondant ; Glisser : le cube glisse sur la plaque, l'axe ne fait que monter, mais le message disait « 2 pièce(s)
  déplacée(s) » : le cube bougeait d'un rien ; corrigé (ne bougent que les pièces liées sans passer par le bâti fixe,
  cas ajouté au test), non revu à l'écran ; coïncidence d'une arête du cube avec la plaque refusée avec la
  liste des contraintes en conflit. Plan d'une platine fait par les outils de l'IA puis ouvert dans l'éditeur : coupe
  posée sur le cartouche faute de place en A4 (avertissement ajouté), passage en A3 : vues réparties, rien ne se
  chevauche. Tôle 76 × 45 à 3 rabats, dégagement d'angle rond et rabat en retrait de 10 / 15 : développé et pièce 3D
  avec les entailles.
- 41 tests sur 41 (C et fr_FR) ; vérification clang / libc++ des sources modifiées ; catalogues complets (4 langues).

## Vérifié pour la bêta 0.13.1
- `test_update` (cas étendu) : image Intel seule choisie sur Apple Silicon, image native préférée quand les deux
  existent, image Intel sur Mac Intel, l'universelle avant tout, image arm64 jamais proposée à un Mac Intel.
- `package_macos_universal.sh` : syntaxe vérifiée (bash -n) ; workflow relu (YAML valide). Pas de Mac ici : le
  chemin « une seule architecture » ne sera vraiment exécuté qu'au prochain push.
- 41 tests sur 41 (C et fr_FR).

## Vérifié pour la bêta 0.13
- `test_sheetmetal` (9 cas, 3 nouveaux) : rayon propre à un pli (R 6 : y min = -8, z max = 28, K du pli selon
  DIN 6935) et ourlet écrasé (R 0, 180° : demi-disque de rayon t au bord, y max = 62), développé avec BA de chaque pli
  et textes « HAUT 90° R6 », « HAUT 180° R0 ». Développé d'une pièce : perçage Ø 10 de la plaque en (50, 30),
  perçage de la paroi du rabat en (30, -(BA + 10)) calculé à la main, fente débouchante 30 × 8 reportée (4 segments),
  perçage à cheval sur le pli, perçage borgne de 1 mm et congé non repris et nommés dans l'ordre ; pièce déplacée de
  100 en Z après la tôle : perçage tracé sur la pièce déplacée retombé au même endroit ; enlèvement qui coupe la plaque
  en deux : 2 morceaux ; profil qui dépasse : non repris. Côté désigné par une arête 3D de la pièce terminée
  (déplacée de 50 en X) : bord supérieur droit -> côté 2, bord inférieur gauche -> côté 4, arête verticale -> aucun.
  Contour à plat : côtés alignés fusionnés (6 segments au lieu de 8), un seul morceau.
- `test_drawingmodel` (11 cas, 2 nouveaux) : vue « développé » (première tôle de la vue, 100 × (60 + BA + 20) à 1:1,
  légende « DÉVELOPPÉ — ÉP. 2 », ligne de pliage en trait mixte, cache), cotes associatives sur ses sommets et son trou
  (60 + BA + 20 et Ø 10), vue sans tôle refusée ; milieu d'arête accrochable (papier (150, 180)), cote milieu-sommet de
  50 ; cadre de localisation « Ø0,1 » Ⓜ A B, planéité sans référence dessinée, lettre de référence et son triangle
  noirci centré sur le milieu de l'arête, soudure d'angle « a5 » / « 100 » avec cercle « tout autour » de rayon
  0,6 h au début de la ligne ; nomenclature déplacée : coin bas droit en (200, 100), même largeur.
- `test_project` (13 cas, 2 étendus) : rayon de pli relu (format 12 ; sans rayon propre : format 11) ; vue
  « développé », cadre de tolérance (caractéristique, valeur, Ø, modificateur L, références « A|B-C », ancre milieu),
  soudure (symbole, cote, longueur « 3 × 50 », autre côté, tout autour, chantier), référence et nomenclature déplacée
  relus à l'identique (format 12).
- Essai GUI (Xvfb, en anglais) : rectangle 100 × 60, tôle à 2 rabats dont un de R 6 (développé 100 × 114,98 dans le
  dialogue, calculé à la main), pièce 100 × 72 × 28 ; clic droit sur le bord droit de la plaque > « Rabat sur ce côté
  de la tôle… » : dialogue ouvert avec le côté 2 coché, pièce 104 × 72 × 28 ; mise en plan : vue « développé » (lignes
  de pliage et textes UP 90° R2 / R6, encoches des coins), cadre de localisation Ø0,1 Ⓜ A B accroché à un milieu
  d'arête (le Ⓜ chevauchait la valeur : largeur de la valeur corrigée, non revue à l'écran), référence A, soudure d'angle a5 avec tout autour et
  chantier.
- 41 tests sur 41 (C et fr_FR) ; vérification clang / libc++ des sources modifiées.

## Vérifié pour la bêta 0.12
- `test_sheetmetal` (6 cas, nouveau) : facteur K DIN 6935 (R / t = 1 et moins : 0,325 ; R / t = 2 ; R / t ≥ 5 : 0,5 ;
  imposé), longueur développée d'un pli à 90° = π / 2 · (R + K t). Côtés du rectangle 100 × 60 et normales
  extérieures, dans les deux sens de parcours ; côtés d'un trou non proposés ; deux contours refusés. Plaque seule :
  12 000 mm³ ; rabat d'équerre de 20 vers le haut : volume exact (plaque + quart de couronne R2 / R4 + paroi), y min =
  -4, z max = 24 ; vers le bas : z min = -22 ; épaisseur inversée : z de -2 à 22 ; bac à 4 rabats : un seul solide,
  volume exact ; ourlet à 180° : z max = 8, volume exact ; pli à 45° : point haut à la valeur calculée à la main.
  Refus : côté inexistant, deux rabats sur un côté, angle 200°, longueur négative, épaisseur nulle ; esquisse sans
  identifiants (désignation par le rang). Développé : 2 plis, cotes extérieures 100 + BA + 15 et 60 + BA + 20, lignes de
  pliage à BA / 2, textes « HAUT 90° R2 » et « BAS 90° R2 », contour fermé (chaque extrémité partagée par deux
  segments) ; profil en L : rabats du coin rentrant signalés comme se chevauchant. Fonction placée sur un plan
  vertical recalculée par l'historique (volume exact), résumé, 2 paramètres liables.
- `test_drawingmodel` (9 cas, 4 nouveaux) : cote d'angle 135°, supplément 45° et angle opposé 135° selon la place de
  l'arc ; chanfrein « 10 × 45° » et « 2 × 30° » ; tolérances « 100 ±0,1 », « +0,1 » / « -0,05 », limites « 100,1 » /
  « 99,95 », « 40 h9 » ; bulle « 3 » (repère de la nomenclature), « ? » sans repère, « Ra 1,6 », texte sur deux
  lignes ; vue projetée alignée (x = 150), direction projetée à droite et en dessous de la face ; vue auxiliaire d'une
  arête à 45° (largeur 140 / √2, hauteur 60, « VUE C ») ; coupe brisée (hachures des deux côtés de la marche, ligne
  de marche retirée, 6 segments forts) ; demi-coupe (axe en x = 50, pas de hachure dans la moitié extérieure).
- `test_project` (13 cas, 1 nouveau) : tôle relue à l'identique (épaisseur, rayon, facteur K, épaisseur inversée,
  rabat désigné par identifiant et rabat désigné par rang, sens, angles, longueurs), même volume recalculé, facteur K
  automatique non écrit ; format 11 avec une tôle ou des annotations.
- Essai GUI (Xvfb) : bloc chanfreiné, Fichier > Mise en plan : cote d'angle (135° de part et d'autre du sommet), cote
  de chanfrein « 10 × 45° », bulle « 1 » (nomenclature), état de surface « Ra 3,2 », texte libre déplacé et modifié
  par double-clic, vue projetée sous la vue de droite (gardée dans sa colonne), vue auxiliaire du chanfrein (flèche
  vers l'arête, depuis l'extérieur), coupe brisée par les deux trous (les deux coupés), demi-coupe de la vue de
  dessus (vue de face à moitié coupée, trou blanc dans la partie hachurée), alignement par le menu contextuel ; barre
  d'outils en allemand. Tôle : rectangle esquissé sur le plan Dessus, « Tôle », côtés 1, 2 et 4 cliqués dans l'aperçu,
  côté 2 vers le bas -> pièce 88 × 49 × 46, développé exporté (13 lignes, 3 sur le calque PLIAGE, textes HAUT / BAS,
  contour relu et tracé) ; double-clic sur la fonction, épaisseur 1 mm -> recalculée (86 × 48 × 45) ; ruban en allemand
  à 1366 px (onglets Esquisse et Fonctions).
- 41 tests sur 41 (C et fr_FR) ; vérification clang / libc++ des sources modifiées.

## Vérifié pour la bêta 0.11
- `test_drawingmodel` (7 cas, nouveau) : bloc 100 × 60 × 40 percé Ø20 ; vue de face posée à 1:1 sur A3 (emprise 100 ×
  40 centrée), sommet (100, 0, 40) accrochable en (200, 220) mm papier, sommet caché derrière non proposé, centre du
  trou accrochable ; vue reprise du cache. Cote horizontale 100 et cote « Ø20 H7 » ; pièce allongée à 120 : la cote
  suit (120, ancre mise à jour), le trou aussi (centre en x = 60) ; trou supprimé : la cote de diamètre « en l'air »,
  l'autre gardée. Coupe horizontale par l'axe du trou : vue de dessus, « COUPE A-A », deux lettres A, deux traits forts,
  hachures à 45° seulement dans la matière (aucune ne traverse le trou), plus de 20 ; retournée : vue de dessous ;
  trait hors de la pièce : vue signalée impossible, le reste dessiné ; trait vertical sur la face : vue de droite.
  Détail du trou à 2:1 : « DÉTAIL B (2:1) », cercle de rayon 20 au centre de la vue, cote de diamètre du détail = 20,
  cercle de rayon 15 sur la vue mère. Lettres (A, B, C), textes de cote (« R5 », « 12,5 ±0,1 », texte imposé), feuille
  par défaut (3 vues alignées, A4 à 1:1, dans le cadre), mise en vraie grandeur pour le DXF, cache (`isCached`).
- `test_project` (`drawingAndEmptyGroupsAreRestored`, nouveau) : format 10 seulement avec un plan ou un sous-ensemble
  vide ; feuilles, format, échelle, cartouche, nomenclature, vues (standard, coupe retournée verticale, détail),
  cotes (alignée avec texte, rayon), sous-ensembles vides relus à l'identique.
- `test_fileassembly` (10 cas, 1 nouveau, 1 complété) : vis introuvable -> contrainte en attente (Plaque, composant
  manquant 0), réécrite à l'enregistrement avec les chemins du nouveau fichier ([0, 1]), revenue avec la vis
  retrouvée à la lecture ; retrouvée depuis l'arbre : redevenue contrainte (même type, même nom) ; sous-ensemble
  introuvable : contrainte dont les deux bouts sont dedans gardée et rétablie par les chemins du composant. Sous-
  ensembles vides « Réserve » et « Bras / Carter » : .vlasm sans composant, relus vides, contrainte de Bras intacte,
  réenregistrement sans écriture.
- Essai GUI (Xvfb) : boîte 100 × 60 × 40, Fichier > Mise en plan : feuille A4 1:1, 3 vues ; cotes horizontale (100)
  et verticale (40) cliquées ; coupe A-A posée sur une place libre, hachurée ; détail B ; vue glissée puis Ctrl+Z ;
  projet enregistré (format 10), rouvert : plan et cote retrouvés ; export PDF (A4, 1 page) et DXF (calques CONTOUR,
  COTES, CADRE, CARTOUCHE). machine.vlcad : sous-ensemble vide « Reserve » créé (clic droit dans l'arbre), Socle glissé
  dedans puis ressorti (Reserve reste, grisé), enregistré en .vlasm (Reserve.vlasm sans composant) et rouvert ;
  contrainte ajoutée au .vlasm, vis rendue introuvable : contrainte annoncée en attente, « Rechercher… » -> la
  contrainte revient dans l'arbre. Plan 2D « Plusieurs feuilles » : PDF de 7 pages (ensemble A2, sous-ensembles
  Machine B A2, Bras A4, Visserie A4 avec leur nomenclature, n° machine-SE1 à SE3, puis 3 pièces).
- 40 tests sur 40 (C et fr_FR) ; vérification clang des sources modifiées.

## Vérifié pour la bêta 0.10
- `test_fileassembly` (9 cas, 2 nouveaux) : Chariot { Roue (1), Roue (2) } (Jante + Écrou, roues décalées de 280 mm)
  -> 2 fichiers .vlasm seulement (Chariot, Roue), Roue.vlasm désigné deux fois, second `placement` en X = 280 ;
  relecture : pièces à leur place ; réenregistrement : rien réécrit ; Écrou de la roue 2 sorti à la racine ->
  « Roue (2).vlasm » écrit, Chariot.vlasm réécrit. Pack and Go : pièce de bibliothèque copiée, « Plaque.vlpart »
  déjà présent dans le dossier cible non écrasé (copie « Plaque (2).vlpart »), document inchangé, copie rouverte
  après suppression des originaux.
- `test_bom` (`indented`, nouveau) : Châssis, 2 roues identiques (Jante + 2 écrous), Moteur { Carter, Fixation
  { Écrou } } -> 8 lignes, repères 1, 2, 2.1, 2.2, 3, 3.1, 3.2, 3.2.1, ligne « Roue » quantité 2, masse d'une roue,
  masse inconnue du Moteur (Carter sans matériau), 9 pièces au total ; roue modifiée -> deux lignes « Roue (1) » et
  « Roue (2) » ; sans regroupement : une ligne par exemplaire ; CSV « 2.1;  Jante;1; ».
- `test_sheet` (`multiPagePdf`, nouveau) : 3 pages A3 horizontal, A4 vertical, A2 dans l'ordre (MediaBox relus) ;
  liste vide refusée.
- Essai GUI (Xvfb) : machine.vlcad, Socle glissé sur Visserie (placé dedans), puis Visserie glissée dans le vide
  (remontée à la racine), Ctrl+Z (arbre rétabli) ; Outils > Nomenclature : « Par sous-ensemble » coché d'office,
  1 Machine B, 1.1 Socle, 1.2 Bras, 1.2.1 Plaque, 1.2.2 Visserie, 1.2.2.1 Vis M6 × 2 ; Plan 2D 3 vues, « Plusieurs
  feuilles », DXF et PDF -> PDF de 4 pages (A2 1:1 ensemble avec nomenclature, Plaque A4 1:1, Vis M6 A4 2:1, Socle
  A2 1:1), cartouches « machine-1 » à « machine-3 », « 2/4 » à « 4/4 » ; DXF : 4 feuilles côte à côte (relu par
  ezdxf).
- 39 tests sur 39 (C et fr_FR) ; vérification clang des sources modifiées.

## Vérifié pour la bêta 0.9
- `test_fileassembly` (7 cas, nouveau) : Machine { Bras { Plaque paramétrique, Vis M6 × 2 }, Socle } enregistrée en 8
  fichiers (Bras.vlasm, Machine.vlasm, 3 .vlpart, 3 .step), vis dans un seul fichier, chemins relatifs et absolus,
  position 3 × 4, couleur, pièce fixe, contrainte désignée par composants ([0] dans Bras, [0, 1] dans Machine) ;
  Plaque.vlpart sans sa fonction Déplacement, à l'origine, lisible seule avec ses cotes nommées, STEP à côté (volume,
  origine, nom) ; relecture identique (noms, sous-ensembles, volumes, positions, exemplaires partagés, contrainte,
  cotes nommées) ; réenregistrement sans modification, après maillage d'affichage : rien réécrit (5 fichiers
  inchangés) ; Plaque déplacée : seul Bras.vlasm réécrit. Dossier projet + bibliothèque déplacés : relatif
  (« ../bibliotheque/Axe.vlpart ») ; assemblage seul déplacé : absolu ; ni l'un ni l'autre : même nom dans le dossier,
  chemins corrigés à l'enregistrement, STEP manquant refait. Fichier introuvable : 2 vis gardées et réécrites,
  contrainte écartée et comptée ; recherche : une question pour les deux vis, géométrie partagée ; « Rechercher… »
  depuis l'arbre : pièce remise à sa place dans son sous-ensemble ; sous-ensemble introuvable gardé, pas recréé vide,
  puis retrouvé avec ses 3 pièces. Cale × 3 : une épaissie -> fichier et STEP réécrits, les 2 autres mises à jour à
  leur place, un autre assemblage voit la nouvelle cale ; deux modifiées différemment -> « Cale (2).vlpart »,
  avertissement, relecture correcte ; fichier modifié ailleurs puis remplacé -> avertissement. Version d'assemblage
  plus récente refusée, .vlasm refusé comme .vlcad, « fichier pièce » de plusieurs pièces refusé.
- Compilation Windows de la bêta 0.8 (journaux GitHub) : macOS et Linux publiés (38 tests sur 38), Windows bloqué
  sur `test_sheet` de 10 h 37 à l'annulation à 15 h 31 ; cause : plugin Qt « offscreen » absent à côté des tests,
  boîte d'erreur de Qt. Corrigé (plugin copié, `ctest --timeout 600` dans les trois scripts) ; à confirmer par la
  compilation Windows de la bêta 0.9.
- Essai GUI (Xvfb) : machine.vlcad (bêta 0.8) enregistré sous Machine.vlasm -> 10 fichiers ; rouvert avec son arbre ;
  Vis M6.vlpart déplacé : une question, « Vis M6 (1/2) (introuvable) » en rouge dans Visserie, « Rechercher… » remet
  les deux vis à leur place ; Ctrl+S : Visserie.vlasm pointe vers « ../vis_cache.vlpart » ; rouvert puis Ctrl+S :
  « 0 fichier(s) écrit(s), 7 inchangé(s) » ; nouveau document, Insérer Bras.vlasm, enregistré sous autre/Banc.vlasm :
  référence « ../proj/Bras.vlasm », aucun fichier de proj réécrit.

## Vérifié pour la bêta 0.8
- Constat avant correction (STEP Machine { Bras { Plaque, Vis M6 × 2 }, Socle }) : import à plat, « Machine » et
  « Bras » perdus, export STEP en 4 entrées indépendantes à la racine, vis écrites deux fois.
- `test_editing` (1 cas nouveau, 21 en tout) : STEP Machine { Bras { Plaque, Vis M6 × 2 }, Roue × 2 { Jante },
  Socle } : chemins, noms, pièces-types et centres de gravité lus (Bras monté à z = 20 : vis à z = 40) ; exemplaires
  partagés ; export relu par XCAF : même arbre, noms d'exemplaires, 4 géométries au lieu de 6 ; relecture de l'export
  identique à la première ; export avec des pièces et des sous-ensembles à la racine (Socle à la racine) relu à
  l'identique.
- `test_project` (2 cas nouveaux, 13 en tout) : sous-ensembles (avec guillemets « ») et pièce-type relus, format 9
  seulement avec des sous-ensembles, exemplaires partagés ; chaîne STEP -> pièces -> projet sur disque -> relu ->
  STEP -> relu : noms, chemins, pièces-types, volumes et positions identiques, vis toujours exemplaires.
- Essai GUI (Xvfb) : STEP ouvert avec son arbre ; case de Bras : pièces masquées, case de Machine partielle ; Socle
  placé dans Machine / Bras puis Ctrl+Z ; deux vis regroupées dans « Visserie » ; Machine renommée par F2 ;
  enregistré (format 9, chemins relus dans le JSON) ; exporté en STEP : produits Machine B, Bras, Plaque, Visserie,
  Vis M6, Socle, exemplaires « Vis M6 (1) » et « Vis M6 (2) », 3 géométries.

## Vérifié pour la bêta 0.7
- `test_sheet` (6 cas, nouveau) : formats (A4 210 × 297, A4 horizontal, A3, A2, A0), échelles « 1:1 », « 1:2 »,
  « 1:50 », « 5:1 » dans l'ordre décroissant ; placement : 200 × 100 centré au-dessus du cartouche sur A4 horizontal,
  400 × 200 refusé à 1:1 et accepté à 1:2, pièce haute placée à gauche du cartouche, nomenclature réservée jamais
  recouverte ; feuille A3 à 1:2 : bord 840 × 594 en unités du modèle, 12 traits forts (cadre, repères de centrage,
  contour du cartouche), 2 cercles du symbole de projection, textes du cartouche (titre 10 = 5 mm × 2, échelle 7),
  tous dans le cartouche ; valeur trop longue réduite à 2,5 mm puis abrégée ; cotes à 1:2 : textes de 7, lignes de
  cote à 20 de la vue, inchangées à 1:1 ; PDF : en-tête, page A3 1190,55 × 841,89 points, chemin impossible refusé.
- `test_customai` (1 cas nouveau, 15 en tout) : `display_name` reçu ; `turn.queued` (`ahead` 2) et `turn.dequeued` ;
  `message.complement` envoyé (texte, conversation), `message.complement.result` sans `seq` transmis avec son
  `request_id`, `user.complement` `queued` puis `read` ; `message.edit` d'un tour inconnu : erreur `not_found`
  rattachée à la requête ; `message.edit` accepté : `conversation.truncated` avec `from_seq` nul et `from_turn_id`,
  puis `turn.started` et `user.message` portant le `request_id` de la modification.
- Essai GUI (Xvfb) de l'assistant contre un faux serveur WebSocket de la révision 9 (Python) : nom affiché ; attente
  « 2 demande(s) avant la vôtre » puis « juste après » ; complément envoyé pendant la réponse, affiché en attente puis
  placé après « Je prépare la pièce. », réponse finale sans répétition ; modification du deuxième message (le premier
  et sa réponse restent) puis du premier (tout est remplacé).
- Essai GUI du plan : bride à 2 pièces en 3 vues cotées, DXF et PDF : A3 horizontal 1:1 (A4 trop petit avec la
  nomenclature), cartouche rempli (auteur et société saisis, date du jour), nomenclature au-dessus ; DXF relu par
  ezdxf (calques CADRE, CARTOUCHE, COTES, AXES, FILETAGE, NOMENCLATURE) ; boîte 800 × 400 × 60 : A3 à 1:5, cotes de
  3,5 mm à l'impression. PDF relus par pdfinfo et rendus par pdftoppm.
- 38 tests sur 38 en C et en fr_FR ; vérification clang / libc++ des fichiers modifiés.

## Vérifié pour la bêta 0.6
- `test_drafting` (5 cas, nouveau) : textes de cote (« 60 », « 6,6 », « 12.26 », pas de « -0 »), indépendants de la
  langue du système (« 60, » corrigé : le test en français l'a révélé) ; plaque 60 × 40 × 10 à 4 taraudages M6
  borgnes : 4 trous Ø 5, profondeur 8, libellé « M6, prof. 6 », 4 filets ; tige à filetage modélisé : forme dessinée
  sans filet (volume du cylindre plein), repère « M8 », longueur 20, filet reporté après un déplacement de la pièce ;
  lamage : un repère « Ø6,6, lamage Ø11 × 6 », « Ø6.6 » sans historique ; 3 vues : places des vues (60 × 10, 60 × 40),
  « 60 » et « 40 » une fois, positions 10 / 50 / 10 / 30, un repère « 4 × M6, prof. 6 » dans le dessus, 4 trois-quarts
  de cercle à r = 3, 24 traits cachés de taraudage, 16 traits d'axe ; tige en vue de face : traits fins à d3 / 2 sur
  20 mm, trait fort de fin de filetage à z = 20 sur 8 mm, repère « M8 » ; en vue de dessus : trois-quarts de cercle à
  d3 / 2 ; DXF : codes 50 / 72, type de trait CENTER, calques COTES, AXES, FILETAGE, relu.
- `test_thread` (13 cas) : flancs à 60,000° mesurés sur le volume enlevé (taraudage et filetage) et largeur 3P/4 à D1 ;
  vis M6 et taraudage M6 du même plan : chaque point de la couronne Ø 5,02 à 5,98 dans une seule des deux pièces, à
  droite et à gauche (au plus 0,2 % d'erreurs du classement d'OpenCASCADE, mesuré aussi sans contact) ; tests de la
  bêta 0.5 repris avec le contact analytique.
- Mesures (2 cœurs) : coupe M24 × 1,5 sur 200 mm 7,4 → 4,5 s ; M30 × 2 sur 300 mm 8,1 → 3,8 s ; propriétés 1,0 → 0,25 s ;
  maillage d'affichage 0,6 → 0,3 s.
- Plans DXF générés (bride 80 × 50 × 15 à 4 × M6 modélisés et 2 lamages M8, tige M8) relus et dessinés par ezdxf : 3 vues,
  côte à côte, cotes du côté libre, repère M8 éloigné de la cote de hauteur.
- Essai GUI (Xvfb) : Plan 2D en 3 vues avec « Mise en plan cotée » et nomenclature ; projet marqué « VLCAD beta 0.5 »
  ouvert : bride recalculée, message, titre marqué modifié.

## Vérifié pour la bêta 0.5
- `test_thread` (11 cas, nouveau) : table ISO (pas gros M6 1, M8 1,25, M10 1,5, M12 1,75, M20 2,5, M24 3, M30 3,5 ;
  20 tailles en pas gros, M10 avec 2 pas fins) ; diamètres de base M6 D1 4,917 / d3 4,773 / d2 5,350, M8 D1 6,647 /
  d3 6,466 (ISO 724) ; désignations « M8 », « M8 × 1 », « M12 × 1,25 » ; filet trapézoïdal : volume exact (spires ·
  2π · aire · rayon du centre de gravité) à 1e-5 près ; arbre Ø 8 fileté M8 sur 15 mm : rien sous d3 ni sous 15 mm,
  volume enlevé entre les bornes exactes ; taraudage M6 borgne modélisé ; M6 × 0,75 à Ø 5,25 ; filet à gauche de même
  volume et distinct ; placement sur face (arbre libre aux deux bouts, trou borgne), désignation proposée (Ø 8 → M8,
  trou Ø 5 → M6, Ø 7 → M8 × 1, Ø 6,8 → M8) ; refus d'un M7 dans un trou de M8, d'un arbre Ø 7,3 ou 8,2 pour M8 ;
  historique et projet au format 8 relus à l'identique ; tige M3 × 50 entièrement filetée : volume de computeProps
  exact à 1e-6 (le calcul rapide d'OpenCASCADE donnait −3 %) ; répétition de 3 taraudages M5 modélisés : 3 fois le
  volume d'un seul.
- `test_ai` : `create_thread` (face plane refusée, longueur qui dépasse refusée, M10 dans Ø 6,8 refusé ; Ø 6,8 →
  « Taraudage 1 » M8 sur toute la longueur, volume enlevé égal à la formule à 2 % près) ; `test_customai` : 31 outils.
- Essai GUI (Xvfb) : projet bloc 40 × 30 × 20 (taraudage M8 modélisé + trou Ø 6,8) et tige Ø 8 filetée M8 :
  affichage des filets ; volume 22 449,956 mm³ = calcul à la main ; clic droit sur le trou > Tarauder ce trou :
  M8 proposé (M7 retiré de la liste après durcissement de la règle), volume 22 352,585 = 22 449,956 − 97,371 (creux
  calculé) ; perçage passé en M8 × 1 à gauche : Ø 7 proposé, volume 22 419,263 = calcul ; modification de « Filetage 1 »
  depuis l'arbre. Ruban Fonctions vérifié à 1366 px dans les 5 langues (bouton Filetage, groupe IA visible).
- Mise en plan du bloc et de la tige : 0,1 à 2,2 s par pièce (hélices dessinées).

## Vérifié pour la bêta 0.4
- `test_bom` (5 cas, nouveau) : 6 pièces → 4 lignes ; une copie tournée de 90° et déplacée, et une pièce masquée,
  regroupées avec la pièce d'origine (quantité 3) ; même géométrie en autre matériau sur une ligne à part ; masse
  unitaire 8 000 mm³ × 7,85 = 0,0628 kg ; encombrement 40 × 20 × 10 identique pour la copie tournée, axe Ø 10 × 40 →
  40 × 10 × 10 ; totaux ; options sans pièces masquées et sans regroupement ; CSV français (« ; », virgule, champ
  contenant « ; » entre guillemets) et anglais ; tableau du plan (traits, en-tête en bas, bord droit) ; textes DXF
  (codes \U+00E9, \U+00D8), fichier relu.
- `test_ai` : `bill_of_materials` (deux plaques regroupées, 0,0628 kg l'unité, 0,1256 kg au total, sans
  regroupement 3 lignes) ; `test_customai` : 30 outils déclarés.
- Essai GUI (Xvfb) : 5 pièces (3 plaques 60 × 40 × 8 en S235JR dont une tournée, un axe Ø 12 × 80 en C45, une cale
  sans matériau) → 3 lignes, 0,1507 kg × 3, 0,0710 kg, total 0,5232 kg (calcul : 0,15072 × 3 + 0,07103) ; CSV
  exporté ; plan 2D DXF avec nomenclature : 20 textes, tableau sous le plan, vérifié par lecture avec ezdxf. Onglets
  Accueil, Fonctions, Assemblage, Mise en plan et Évaluer vérifiés à 1366 px dans les 5 langues.

## Vérifié pour la bêta 0.3
- `test_assembly` (14 cas, 3 nouveaux) : parallélisme de deux plans depuis une orientation quelconque, puis angle de
  30° ; angles de 90°, 179° et 45° depuis deux faces parallèles (point plat), angle relu égal à la consigne à 1e-6° ;
  axe parallèle à un plan ; angle plan / axe refusé ; rouleau Ø 10 tangent à une plaque (axe à 5 mm au-dessus de la
  face, puis au-dessous avec « Retourner ») ; deux cylindres Ø 20 et Ø 10 tangents (entraxe 15, puis 5) ; plaque
  rehaussée de 20 à 35 mm : la face est retrouvée, le cube remonte, la référence est rafraîchie ; projet au format 7
  (angle relu, angle de 200° refusé).
- Essai GUI (Xvfb) : plaque 60 × 40 × 10 (historique) et rouleau Ø 10 debout ; Tangence → rouleau couché sur la
  plaque, centre de gravité (80 ; 10 ; 15) ; hauteur de la plaque passée à 30 → le rouleau remonte, un seul Ctrl+Z
  annule les deux ; rouleau déplacé de 10 mm selon +Z → revient sur la plaque (z = 15). Corrigé pendant l'essai : la
  vue montrait la position d'avant le recalage pour une pièce sans historique.
- 2 183 textes traduits dans les 4 langues ; 34 suites sur 34.

## Vérifié pour la bêta 0.2
- `test_holes` (9 cas, nouveau) : table normalisée (10 tailles, lamage plus grand que la tête ISO 4762, passage fin <
  moyen, foret ≈ d − P à 0,05 près, profondeur de lamage = d) ; volumes exacts enlevés d'une boîte 40 × 40 × 20 :
  simple débouchant Ø 10 (π·25·20), borgne 8 mm pointe 118° et fond plat, lamé M6 (π·3,3²·14 + π·5,5²·6), fraisé M6
  (tronc de cône + cylindre), taraudé M6 (Ø 5, 12 mm, pointe), lamé borgne ; plusieurs cercles (centres confondus
  fusionnés), sens inversé, plan d'esquisse à mi-épaisseur (rien d'enlevé au-dessus) ; répétition linéaire d'un
  perçage (4 trous) ; erreurs (aucun cercle, valeurs incohérentes, lamage plus profond que la pièce) ; projet relu.
- `test_assembly` (11 cas, nouveau) : identifiants de pièces (copie renumérotée, suppression qui emporte les
  contraintes, annulation) ; coïncidence avec mouvement minimal (seule la hauteur change), distance 5 mm, pièce fixée ;
  demi-tour (dessus contre dessus) et faces alignées ; vis Ø 10 dans une plaque percée (concentricité + tête sur la
  plaque) ; 24 départs quelconques (rotations dans tous les sens, demi-tour exact) tous résolus ; concentricité seule
  à 90° ; contraintes incompatibles refusées, face introuvable signalée ; Déplacement avec rotation (rejoué, fusionné,
  retiré au retour) ; projet relu (rotation, pièce fixe, contrainte à pièce absente ignorée).
- `test_ai` : `describe_document` liste la contrainte « non satisfaite (écart 10 mm) », puis satisfaite après
  `move_part` (la référence suit la pièce).
- Essai GUI (Xvfb) : boîte 60 × 40 × 20, 4 cercles, fraisé M6 → **44 610,448 mm³** (calcul : 44 610,4475) ; 2 cercles,
  lamé M6 → **45 901,667 mm³** (exact) ; un 3e cercle ajouté dans l'esquisse de la fonction → **44 852,501 mm³**
  (exact). Plaque percée Ø 10 et vis couchée : Concentricité → vis verticale dans l'axe, Coïncidence plaque / dessous
  de tête → vis retournée, tête posée, tige dans le trou ; projet enregistré puis rouvert (contraintes satisfaites) ;
  Retourner → faces alignées. Corrigé pendant l'essai : concentricité seule bloquée à 90° (écart d'axes sans point
  plat, deux sens essayés), texte d'aide du dialogue coupé.
- 2 159 textes traduits dans les 4 langues ; 34 suites sur 34 (C et fr_FR).

## Vérifié pour la bêta 0.1
- `test_interference` (3 cas, nouveau) : deux boîtes qui se chevauchent (volume commun exact 2 000 mm³), une boîte
  posée contre une autre (contact, pas d'interférence), une pièce lointaine non calculée (boîtes englobantes) ; axe
  Ø 10,1 dans un alésage Ø 10 (anneau de serrage π·(5,05² − 25)·10 exact), axe Ø 9,8 (jeu : rien) ; tri par volume,
  coque sans solide non vérifiée, refus avec moins de deux pièces.
- `test_ai` : `check_interferences` (refus à une pièce, interférence [1]/[2] de 2 000 mm³, contact [2]/[3], liste
  `parts`, pièce inexistante refusée), outil en lecture seule.
- `test_update` : la bêta 0.1 (v0.1.0) est plus récente que l'alpha 0.36 (0.0.36), puis 0.1.1 et 0.2.0.
- Essai GUI (Xvfb) : boîtes 40×20×10 et 20×20×20 créées par la ligne de commande, Détection d'interférences →
  **4 000 mm³** (exact), volume commun en rouge et pièces en transparence, cadrage au clic sur la ligne ; Ctrl+Z →
  volume retiré, pièces opaques, dialogue « Les pièces ont changé ». Corrigé pendant l'essai : moiré sur les faces
  confondues (décalage de profondeur du volume rouge), bouton actif sans pièce.
- 2 048 textes traduits dans les 4 langues ; 32 suites sur 32 (C et fr_FR) ; script .dmg vérifié par `bash -n`.

## Vérifié pour l'alpha 0.36
- `test_symmetry` (10 cas, nouveau) : symétrique d'un point ; deux lignes symétriques (extrémités appariées au plus
  près, ligne tracée à l'envers), une cote sur l'original pilote la copie, doublon refusé, symétries retirées avec
  l'axe ; axe pris en dernière sélection ; ligne seule (perpendiculaire, centrée), cercles (Ø piloté), arcs (sens
  inversé, rayons égaux), refus (types mêlés, cercle seul, sélection incomplète) ; demi-profil (lignes + arc)
  symétrisé : 4 copies liées, 3 symétries et 2 points sur l'axe (un lien par jonction, 0 contrainte redondante),
  volume extrudé exact 2·(1050 + 50(π/2 − 1))·10, la copie suit une cote, projet relu (axe et calque gardés) ; cas
  limites (entité sur l'axe, polyligne aux bombés inversés, axe invalide, copier-coller avec ou sans l'axe) ;
  révolution d'un demi-profil ouvert contre un axe de construction (volume de Pappus 106 957,79 mm³),
  `closeOnAxis` ; géométrie de construction hors profil (ligne touchant les sommets, cercle de construction).
- `test_curvature` (6 cas, nouveau) : échelle (R 100 → 1, R 10 → 2, plafonds), boîte plate partout, cylindre R 10
  (1/10 sur le côté, 0 sur les bouchons), sphère R 5 (1/5 partout, pôles compris), boîte percée Ø 8 et arêtes
  R 1 (1, 1/4 et 0 présents), forme vide refusée.
- Essai GUI (Xvfb) : demi-profil importé en DXF, Symétrie → 4 copies liées, axe en construction, extrusion de
  **21 570,80 mm³** (exact), centre de gravité en X = 0 ; cote de l'original passée à 20 mm dans l'esquisse de la
  fonction → la copie suit. Axe passé en construction, Révolution sans sélection → **106 957,79 mm³** (exact).
  Contrainte « Symétrique » depuis le ruban sur deux cercles. Pièce STEP (trou, sphère, congés R 2) : zébrures
  continues de la sphère au congé, plans unis, vue en coupe respectée ; carte de courbure (plans bleus, congés
  R 2 orange, trou R 6 jaune, sphère R 10 jaune-vert, conforme à l'échelle) ; retour à l'affichage normal ; deux
  pièces (copier-coller) : la carte suit la vue éclatée et la vue en coupe.
- Corrigé pendant l'essai : carte de courbure invisible (mode d'affichage) puis assombrie par l'éclairage (rendu non
  éclairé) ; message « 6 contraintes redondantes » après symétrie (un seul lien par jonction) ; libellé de l'axe de
  révolution choisi automatiquement.
- 2 033 textes traduits dans les 4 langues (`test_i18n_catalogs`).
- 31 suites sur 31 (C et fr_FR).

## Vérifié pour l'alpha 0.35
- `test_sweep` (4 cas, nouveau) : chemin (départ, tangente, longueur ; vide, morceaux séparés, deux cercles refusés)
  et repère du profil (origine au départ, normale = tangente, axe u = normale du plan du chemin) ; barre Ø 10 et tube
  cintré Ø 10 × 1 (volumes exacts, un seul solide) ; tore (2π²Rr²), carré le long d'un L à coin vif (onglet,
  volume = aire × longueur), arc trop serré refusé ; rainure balayée dans une boîte, répétée 3 fois, profil modifié (les copies suivent), projet relu à
  l'identique (format 5, même volume).
- `test_equations` (2 cas, nouveau) : cotes liées appliquées (paramètres, nombre de copies, cote d'esquisse puis
  esquisse résolue), rien à changer au 2e passage, erreurs (cote inconnue, nombre hors limites, cote d'esquisse
  impossible), qui utilise quoi ; projet relu (cotes, expressions des fonctions et des contraintes).
- `test_expression` : cotes nommées (casse ignorée, dépendances dans le désordre, boucle, nom en double, noms
  réservés mm / x / x2).
- `test_ai` : `set_named_dimensions` (création, dépendance, changement → plaque recalculée), `edit_feature` avec
  « ep * 2 » (lien gardé, montré par `describe_document`), refus sans changement (cote utilisée supprimée, boucle,
  nom invalide, cote inconnue), nombre = lien retiré ; `create_sweep` (tube cintré au volume exact, profil trop
  grand et chemin en deux morceaux refusés, rainure circulaire par enlèvement) ; un seul Ctrl+Z défait tout.
- Essai GUI (Xvfb) : chemin importé en DXF sur le plan Face, Balayage → esquisse perpendiculaire (longueur 147,1
  affichée), profil Ø 10 / Ø 8, tube de **4 159,83 mm³** (= 9π·(100 + 15π)) ; Profil et Chemin dans l'arbre, chemin
  prolongé d'un segment à 20° → coin en onglet, 6 421,8 mm³ ; Ctrl+Z. Cotes nommées ep = 3, largeur = ep * 12 (36
  en direct), boucle signalée (OK grisé) ; boîte « largeur × 30 × ep*2 » liée (« = largeur » dans l'arbre), ep = 4
  → 48 × 30 × 8, Ctrl+Z → cotes et boîte reviennent ensemble ; interface en allemand (menus, ruban).
- Corrigé pendant l'essai : à la création d'une boîte, d'un cylindre, d'une révolution, d'un congé ou d'un
  chanfrein, et dans le dialogue d'extrusion, le nom tapé était calculé mais le lien n'était pas gardé.
- 1 994 textes traduits dans les 4 langues (`test_i18n_catalogs`).
- clang / libc++ : syntaxe vérifiée sur les fichiers modifiés (géométrie, projet, dialogues, IA, tests).
- 29 suites sur 29 (C et fr_FR).

## Vérifié pour l'alpha 0.34
- `test_pattern` (9 cas, nouveau) : coque ouverte en haut (volume exact, cotes extérieures conservées, face
  retrouvée après élargissement de la boîte), coque après congés R 5 (intérieur à coins R 3), tube ouvert aux deux
  bouts, boîtier à bossage ouvert par-dessous (bossage creux relié), creux fermé à bossage (OpenCASCADE rend une coque
  à refermer en solide), vers l'extérieur, refus (paroi trop épaisse, épaisseur nulle) ; répétition linéaire de
  trou (1 et 2 directions, original modifié -> copies suivies, sens inversé -> avertissement « 6 copie(s) ») ;
  circulaire (6 réparties, 3 sur 90°, 4 à 100°) ; symétrie de trou puis répétition de la symétrie ; symétrie de la
  pièce (une pièce, ou deux corps si le plan est éloigné) ; bossage répété après un déplacement (les copies suivent) ;
  identifiants, source supprimée, source non reproductible, moins de 2 positions.
- `test_project` : coque, répétitions, symétries relues à l'identique (format 4), même volume recalculé ; ancien
  projet sans identifiants lisible.
- `test_ai` : 4 × 2 trous par `linear_pattern`, sens inversé refusé (pièce inchangée), symétrie de la pièce, coque
  puis `edit_feature` (épaisseur).
- Essai GUI (Xvfb) : plaque 100 × 60 × 10 percée avec bossage : répétition 4 × 2 du trou (volume exact), modifiée,
  direction prise sur une arête ; aperçu et avertissement d'une circulaire autour de l'axe Z ; symétrie de la pièce
  par rapport au plan Droite (200 × 60, volume doublé) ; coque fermée puis modifiée en coque ouverte par-dessous
  (bossage creux) ; suppression du trou avec suppression de sa répétition ; interface en allemand.
- clang / libc++ : syntaxe vérifiée sur les fichiers modifiés (géométrie, projet, dialogues, IA, vue).
- 27 suites sur 27 (C et fr_FR).

## Vérifié pour l'alpha 0.33
- `test_i18n` (5 cas, nouveau) : catalogue lu (notes « @ » et traductions vides ignorées, JSON invalide refusé),
  traducteur limité aux textes de VLCAD (ceux de Qt passent par leur propre table), texte absent = français,
  messages de la géométrie (`trf` : %1 à %10, numéro absent laissé tel quel, ordre changé par la traduction),
  catalogues en / de / es / it lus avec les mêmes espaces réservés que le français, 5 langues proposées.
- `test_i18n_catalogs` (nouveau, Python) : 1 834 textes marqués dans les sources, 0 manquant, 0 inutilisé,
  0 incohérent (%1…, balises HTML, liens, retours à la ligne, espaces, raccourci « & ») dans les 4 langues.
- Essai GUI (bloc 60 × 40 × 30) : interface complète en anglais, allemand, espagnol et italien (menus, ruban,
  propriétés, ligne de commande, barre au clic, sélection d'arêtes au Ctrl+clic, boîte Oui / Non de Qt traduite) ;
  Aide > Langue > Italiano depuis l'allemand : question, redémarrage, projet rouvert en italien, choix conservé.
- Projets et réglages inchangés : noms de matériaux, clés du coffre, nom des fichiers de mise à jour non traduits.
- Installateur Windows (Inno Setup) : 5 langues, choix à la première installation, langue écrite dans les réglages
  de VLCAD ; à essayer sur la compilation Windows (non compilable sous Linux).
- 26 suites sur 26 (C et fr_FR).
- Licence GNU GPL v3 ou ultérieure (Luigi Laplace et Vincent Belloy co-titulaires, nom et logo réservés, accord de
  contribution `docs/CLA.md`), `CONTRIBUTING.md` / `.fr.md`, modèles de tickets ; licences fournies avec les trois
  paquets. Texte `LICENSE` identique au texte officiel de la FSF.
- Compilations GitHub de la 0.33 : `test_customai::fullSession` en échec sous Windows (3 essais) et une fois
  sous macOS arm64. La trace QtTest, désormais écrite dans un fichier (`build_windows.bat`), montre la fermeture
  4001 (jeton révoqué) reçue comme une coupure, d'où une reconnexion au lieu de « session expirée ».
- Cause : le faux serveur du test. Il fermait la connexion TCP aussitôt après sa trame de fermeture, alors que la
  réponse `tool.result` de VLCAD n'était pas encore lue ; sous Windows (et parfois macOS), fermer avec des données
  non lues envoie un RST, et le client perd la trame de fermeture qu'il n'avait pas encore lue. Corrigé dans le
  test : le faux serveur attend l'écho de fermeture du client (RFC 6455 § 7.1.1), 2 s au plus.
- Renforcement de `WsClient` fait au 2e essai (utile, mais pas suffisant pour ce cas) : code de fermeture retenu
  avant l'écho, état « fermeture » prioritaire sur toute erreur de socket, données en attente lues avant de
  conclure ; cas `revokedThenReset` (4001 puis coupure nette), passé sous Windows au 3e essai.
- 13 cas sur 13 sous Linux ; la vérification finale reste la compilation Windows.
- macOS x86_64, 3e essai : échec de téléchargement de freetype par vcpkg (gitlab.freedesktop.org injoignable
  depuis le runner), sans lien avec le code ; se relance tel quel.
- Aussi : marges de temps du test portées à 15 s (20 s pour le maintien de connexion), horloge monotone pour la
  détection de connexion perdue.

## Vérifié pour l'alpha 0.32
- `test_customai` (12 cas) : `user.message` transmis en direct (révision 4), avec les cas de la 0.31.
- Essai GUI face au serveur Python (révisions 4 et 5, `user.message` avec `request_id`) :
  - question affichée une seule fois en direct ;
  - questions et réponses rejouées par Historique….
- `test_expression` (6 cas, nouveau) : « 200 mm - 50 mm » = 150, « 20 cm + 5 » = 205, « 1,5 cm » = 15, priorités
  et parenthèses, unités d'angle, erreurs (division par zéro, parenthèse manquante, unité inconnue), détection
  d'un calcul.
- `test_editing` : distance entre 2 points (13 mm, 1,3000 cm, ΔX ΔY ΔZ, libellés, cote).
- `test_customai` : plus de plantage sous Windows quand le serveur ferme la connexion (sortie non tamponnée pour
  voir l'éventuel cas fautif dans la CI).
- Essai GUI (bloc 60 × 40 × 30) :
  - **Ctrl+clic** sur 3 puis 2 arêtes : surlignage, barre d'outils « N arêtes », congé appliqué en une fois ;
    Ctrl+clic à côté d'une arête : sélection gardée ;
  - **valeur mémorisée** : R 6 proposé au congé suivant ;
  - **calculs** : « 10 mm - 4 » + Entrée → 6,000 mm, dialogue resté ouvert ; ΔZ « 20 + 5 » → 25 puis Entrée →
    pièce déplacée de Z +25 mm, panneau et flèches toujours actifs ; Terminer ferme le mode ;
  - **distance entre 2 points** : 2 sommets → 68,964 mm (60 / 34 / 0), 6,8964 cm ; clic dans le vide efface ;
  - **barre d'outils au clic** affichée après un clic simple.
- 24 suites sur 24 (C et fr_FR).

## Vérifié pour l'alpha 0.31
- `test_customai` (12 cas, faux serveur HTTP + WebSocket en processus) :
  - **règles d'adresse du § 4** : exemples du protocole, port conservé, chemin préfixe, http public refusé,
    plages privées IPv4 / IPv6 ;
  - **outils** : 22 outils valides (nom, description ≤ 600, effet, délai, noms réservés) ;
  - **validation des arguments** : types, entier, énumération, minimum / maximum, tableaux, objet fermé ;
  - **délais de reconnexion** 1 → 30 s ± 20 % ; trames RFC 6455 (clé d'acceptation de la RFC, longueurs 7 / 16 /
    64 bits, masque) ;
  - **session complète** : mauvais mot de passe, jeton, health, hello avec l'en-tête Authorization, conversation,
    trame fragmentée, outil, résultat tronqué à la limite du serveur ;
  - **coupure brutale** : reconnexion, reprise après le bon seq, doublons ignorés, tool.call rejoué non exécuté ;
  - **fermetures** : 4001 (session expirée, aucune reconnexion), poignée de main 401, 4002, 1001 (reconnexion),
    JSON invalide et type inconnu ignorés, fermeture volontaire 1000 ;
  - **maintien en vie** : pongs absents, connexion perdue après 3 intervalles ;
  - **fichiers** : envoi de 300 Ko avec progression, téléchargement avec nom UTF-8, SHA-256 faux refusé ;
  - **seq avec des trous** et rejeu fusionné (révision 3).
- `test_ai` (9 cas) : enlèvement dans le mauvais sens refusé (pièce intacte), percé avec reverse (volume exact) ;
  ajout noyé dans la matière refusé.
- Essai GUI face à un serveur Python conforme (http local, puis https et wss avec un certificat d'une autorité de
  test) :
  - **connexion** : http public refusé, mauvais mot de passe, connexion, mot de passe absent des réglages et du
    coffre, test de connexion, bandeau ;
  - **réponses** : réponse en Markdown ; réflexion ; cube 60 × 40 × 20 percé Ø 10, l'IA se corrigeant après le
    refus (46 429,204 mm³) ; un seul Ctrl+Z défait le tour ;
  - **accord** : Refuser (remonté `user_denied`), Autoriser + Toujours autoriser (export sans redemande) ;
  - **fichiers** : Importer depuis le lien, import par l'IA, capture PNG 800 × 439, sélection ;
  - **erreurs** : référence invalide, argument invalide, outil inconnu ;
  - **arrêt** : Arrêter (`cancelled` en moins d'une seconde) ; Historique (rejeu) ;
  - **TLS** : certificat non reconnu refusé avec le message de Qt ;
  - **pièce jointe** de 50 Mo ;
  - **révocation** : serveur coupé brutalement, reconnexion, jeton refusé → « Session expirée » ;
  - **journal** sans jeton ni chemin.
- Auto-test : `TLS (https) : OK (openssl, OpenSSL 3.0.13)`.
- 23 suites sur 23 (C et fr_FR).

## Vérifié pour l'alpha 0.30
- `test_refplanes` (15 cas, dont 3 nouveaux) : axes par 2 points (points confondus refusés), d'une arête droite, d'un
  cercle, d'une face cylindrique ; intersection de 2 plans (Face × Droite = axe Z, plans décalés, plans parallèles
  refusés) ; plan incliné autour d'un axe de référence, plan perpendiculaire à un axe par un point ; centres de cercle
  et de face. Extrusion d'un carré 10 × 10 jusqu'à un cylindre horizontal R 20 : **volume exact** (intégrale), sommet
  à 50 − √375 ; face prolongée pour un profil de 60 mm plus large que la face ; sens inverse refusé avec conseil ;
  arrêt sur une calotte de sphère. Projet : format 3, axes / points / face relus, pièce reconstruite au même volume ;
  annuler / rétablir des axes et points.
- `test_ai` : tube Ø 40, pied jusqu'à la face cylindrique (volume exact), axe du tube, plan perpendiculaire, point
  au centre d'une face, état du document avec axes et points, un seul Ctrl+Z défait tout.
- Essai GUI (tube Ø 40 d'axe X à z = 50) : Axe sur la face cylindrique (direction X), Point cliqué sur le bout,
  clic droit sur l'axe > plan perpendiculaire (au milieu du tube) ; esquisse sur Dessus, rectangle 40 × 10 de
  y = −10 à 0, extrusion « jusqu'à » la face cylindrique proposée d'office → **12 347,108 mm³**, hauteur 32,679 mm,
  identiques au calcul à la main (40 × (500 − ∫ √(400 − y²) dy) ; 50 − √300). Champ de décalage masqué pour la face
  courbe.
- 22 suites sur 22 (C et fr_FR).

## Vérifié pour l'alpha 0.29
- `test_ai` (9 cas) : schémas des 15 outils (noms uniques, tous reconnus) ; platine avec 4 trous dans une esquisse
  (volume exact), arêtes verticales retrouvées dans describe_part puis congés R5 (volume exact), un seul undo défait
  tout ; trou débouchant, hauteur modifiée par edit_feature (le trou suit), matériau (refus avec suggestions, masse) ;
  plan incliné de 30° puis pièce dessus (15 000 mm³), arbre étagé tourné (volume exact), oblong et hexagone sur plats
  (volume exact), déplacement, mesure entre pièces, suppression ; requêtes et réponses Anthropic (cache de la notice
  et des outils, résultats d'outils regroupés, erreur 401 expliquée), OpenAI (arguments en texte JSON), Ollama natif
  (num_ctx, authentification Basic, identifiants d'appels générés), listes de modèles ; coffre Linux (droits 600).
- Essai GUI avec un **faux serveur Ollama** local (réponses écrites d'avance, pas un vrai modèle) : réglages (adresse
  « 127.0.0.1 » complétée, liste des modèles), demande envoyée (Ctrl+Entrée), boucle d'outils complète (extrusion,
  description, congés sur les 4 arêtes repérées), vue cadrée sur la pièce, un seul Annuler l'efface ; mode plan :
  outils de construction refusés, bouton « Construire ce plan ».
- **Pas encore essayé avec les vrais services** (Claude, OpenAI, Ollama) : pas de clé ni de serveur ici. Le coffre
  Windows est vérifié à la compilation (MinGW) ; le Trousseau macOS n'a pas pu être compilé ici.
- 22 suites sur 22 (C et fr_FR).

## Vérifié pour l'alpha 0.28
- `test_refplanes` : plan Dessus tourné de 30° autour de l'axe X de l'origine (normale (0 ; −0,5 ; 0,866)), axe
  normal au plan refusé.
- Essai GUI, document vide : Incliné (plan Dessus, axe X, 30°) → Plan 1 cadré ; double-clic, rectangle 50 × 30,
  extrusion 10 mm → pièce inclinée de 15 000 mm³, encombrement Y 30,981 (= 30 cos 30° + 10 sin 30°) et Z 23,660
  (= 30 sin 30° + 10 cos 30°). Même commande avec le bloc d'essai ouvert : plan créé à travers la pièce.
- Test de projection `progressAndCancel` : maximum atomique (échec aléatoire vu sur la CI Linux de la 0.27).
  21 suites sur 21 (C et fr_FR).

## Vérifié pour l'alpha 0.27
- `test_refplanes` (14 cas) : plans décalé, 3 points (alignés / confondus refusés), milieu (parallèles en vis-à-vis,
  parallèles de même sens, sécants, toit), perpendiculaire à une arête (arête inversée comprise), incliné (arête non
  parallèle refusée), plan d'une face (normale extérieure) ; annuler / rétablir ; extrusions plan milieu
  (z −15 … +15), 2 directions (et inversée), jusqu'au plan (avec décalage, plan derrière / parallèle / décalage trop
  grand refusés), jusqu'à un plan incliné à 45° (volume exact 2 500 mm³), poche jusqu'au plan et enlèvement à travers
  tout des deux côtés, « à travers tout » refusé pour un ajout ; projet : relecture complète (format 2) et format 1
  conservé sans les nouvelles options.
- Essai GUI (bloc 60 × 40 × 30) : plan décalé de 25 mm de la face du dessus (clic droit), esquisse par double-clic sur
  le plan, cylindre R 20 ajouté jusqu'à la face du dessus (erreur « Sens inverse » d'abord, puis volume 103 415,927 mm³
  = 72 000 + π·20²·25) ; « Extrusion 1 » modifiée jusqu'au Plan 1 (hauteur 55) puis en 2 directions 30 + 10 (hauteur
  40, 96 000 mm³) ; plan milieu de Dessus et Plan 1 (z = 27,5) puis vue en coupe sur ce plan ; plan perpendiculaire au
  milieu d'une arête verticale (z = 15) ; plan par 3 sommets ; plan incliné de 30° ; esquisse par clic sur un plan de
  référence ; enregistrement et réouverture (plans relus).
- Pas encore essayé sous Windows ni macOS. 21 suites sur 21 (C et fr_FR).

## Vérifié pour l'alpha 0.26
- Essai GUI sur le M200 : clic sur la tôle du dessus près d'un bord → barre avec groupe arête (congé, chanfrein,
  mesure) puis face (esquisse, regarder, longueur, congé, chanfrein, coupe, mesure) et pièce (matériau, déplacer) ;
  barre fermée en s'éloignant et au passage en mode Mesure ; clic droit près de l'arête → « Arête : Arête droite —
  245,000 mm », « Congé sur cette arête » ouvre le congé avec 1 arête présélectionnée, congé R 2 appliqué.
  Mode Mesure : infobulle « Face cylindrique Ø 8,000 / R 4,000 / aire 8 737,712 mm² » sur une tige, « Arête droite
  245,000 mm » sur un bord. Document vide : exports, coupe, congé, chanfrein, copier, coller, déplacer, supprimer,
  éclater grisés.
- La transparence progressive de la barre n'est pas visible sous Xvfb (pas de compositeur) : à voir sous Windows /
  macOS. 20 suites sur 20 (C et fr_FR) ; MainWindow et OcctViewport compilés aussi avec clang + libc++.

## Vérifié pour l'alpha 0.25
- Bug d'affichage au lancement (vue 3D en 200 × 200 dans le coin, signalé sous Windows) **reproduit sous Linux** en
  lançant avec l'écran d'accueil (les essais précédents utilisaient `--no-splash`), puis vérifié corrigé : document
  vide, fichier STEP passé au lancement, style « Ombré » mémorisé réappliqué. `Aspect_Window::Size` vérifiée dans
  OCCT 8.0.1. À confirmer par l'utilisateur sous Windows.
- Dossiers mémorisés : ouverture du M200 puis nouveau dialogue Ouvrir dans son dossier ; export STEP dans /tmp puis
  nouveau dialogue d'export dans /tmp (clés `dirs/open`, `dirs/save`). 13 dialogues de fichiers concernés.
- 20 suites sur 20 ; MainWindow, OcctViewport, QuoteDialogs compilés aussi avec clang + libc++.

## Vérifié pour l'alpha 0.24
- `test_materials` : 72 matériaux, noms uniques, masses volumiques dans les plages de chaque famille, familles
  groupées, masse d'un cube d'acier et d'un bloc d'alu, chaque lien vers les tarifs du devis existe.
- `test_clipboard` : copie d'un rectangle contraint + cercle tangent (8 contraintes gardées ; copie partielle : seules
  les contraintes internes), collage : identifiants uniques, contraintes reportées sur les copies, décalage 45 mm.
- Essai GUI : châssis du M200 en Aluminium 5754 (3,4642 kg = 1 297,449 cm³ × 2,67) puis Inox 316L par recherche
  « inox 316 » + Entrée (10,3796 kg = × 8,00) ; propriétés et fenêtre Masse (total, centre de gravité, pièces sans
  matériau signalées) ; Ctrl+A / Ctrl+C / Ctrl+V du M200 complet : copies à 381,7 puis 763,4 mm (347 + 10 %),
  noms « (copie) », « (copie 2) », centre de gravité décalé d'autant ; une pièce de 20 mm collée à 25,0 mm (boîte
  exacte) ; esquisse : rectangle + cercle collés avec leurs relations H / V ; export JPEG (taille de la vue) et PNG 4K.
- 20 suites sur 20 (locales C et fr_FR) ; fichiers modifiés compilés aussi avec clang + libc++ ; API
  OpenCASCADE utilisées (matériaux d'affichage, ToPixMap, Image_PixMap) vérifiées dans OCCT 8.0.1.

## Vérifié pour l'alpha 0.23
- Noms des plans écrits dans les plans, un par côté : essai GUI (Xvfb) en isométrique (Face, Dessus, Droite), vues
  Arrière, Dessous, Gauche puis rotations à la souris : le nom du côté vu s'affiche, l'autre non, texte à l'endroit.
  Défauts trouvés et corrigés pendant l'essai : texte trop petit en hauteur « mm » (passé en pixels), noms et repère
  d'angle exclus du cadrage (sinon la vue se cadrait mal), tracé périmé d'un nom réaffiché (recalcul forcé).
  API AIS_TextLabel / SetToUpdate vérifiées dans OCCT 8.0.1. Remarque : une version « 0.22.5 » ne serait pas vue par
  la mise à jour automatique (versions à 3 nombres), d'où la 0.23.

## Vérifié pour l'alpha 0.22
- Plans nommés par les vues (Face / Arrière, Dessus / Dessous, Gauche / Droite), origine en pointillés, repère d'angle :
  essai GUI sur document vide (cadrage sur les plans) et sur le M200 ; coupes Face et Arrière : côtés opposés retirés.
  18 suites sur 18 ; MainWindow et OcctViewport compilés aussi avec clang + libc++ ; API du repère d'angle vérifiées
  dans OCCT 8.0.1.

## Vérifié pour l'alpha 0.21
- **Mac** : exécution manuelle de la compilation (run #17) : les deux Mac (arm64, x86_64) compilent, passent les
  17 tests et l'auto-test de l'application autonome (fix_bundle.py) ; la fusion universelle, d'abord bloquée par
  un manque de Mac Apple Silicon chez GitHub, relancée avec succès ; **.dmg ouvert et VLCAD lancé par l'utilisateur
  sur son Hackintosh (Intel, macOS 15)**. Reste à essayer sur un Mac Apple Silicon réel.
- `test_section` : boîte 10 × 20 × 30 coupée (aire 200, Iu = 10·20³/12, Iv = 20·10³/12), tube R10 / r6 (aire et
  inerties de la couronne), sphère (disque de rayon 8), plan hors pièce, deux pièces cumulées = section de l'ensemble
  (Huygens), plan incliné à 45° (100 × 20√2), pièce partagée déplacée (géométrie d'origine intacte). 18 suites sur 18
  en locale C et fr_FR. Fichiers modifiés compilés aussi avec clang + libc++ (comme sur Mac).
- Essai GUI (Xvfb) : coupe d'une boîte (remplissage bleu), du M200 sur les 3 plans, curseur, propriétés (châssis
  2 162,760 mm² + courroie 16,300 mm², décocher une pièce met le total à jour), coupe selon une face intérieure de
  paroi (côté masqué tourné vers l'observateur, distance comptée vers les pièces) ; les 5 styles sur le M200 ;
  perspective, vue de dessous ; fond « Clair » appliqué en direct et retrouvé au redémarrage ; menu Espace.
- API OpenCASCADE utilisées vérifiées dans les sources d'OCCT 8.0.1 (Windows et Mac) : plan de coupe et bouchage,
  modèle d'ombrage « Unlit », lignes cachées, caméra, fond.
- Correction : la touche M était en double (Mesure et Déplacer) depuis la 0.18, aucune des deux ne fonctionnait
  (« Ambiguous shortcut overload: M ») ; M = Mesure, G = Déplacer, vérifié.

## Vérifié pour l'alpha 0.20
- Mises à jour : `test_update` : fichier `…-macos-universal.dmg` choisi pour macOS, version sans .dmg -> page de la version.
- Lecture des nombres (Strtod d'OpenCASCADE, toujours en point décimal) : les 17 suites passent en locale C et fr_FR.
- Fusion universelle (`tools/macos/make_universal.py`) essayée sous Linux avec de faux binaires Mach-O : frameworks et
  liens symboliques recréés, droits d'exécution conservés, refus (code 1) si un binaire n'existe que pour une architecture.
- Branche Cocoa de la vue 3D : compilée avec les en-têtes OpenCASCADE (`Cocoa_Window(NSView*)`, `__APPLE__`).
- Tout le code compilé avec clang + libc++ 18 (proches d'Xcode), sans erreur.
- Exécution GitHub de la 0.20 : sur Mac arm64 ET Mac Intel, vcpkg (Qt 6.12, OpenCASCADE 8.0.1) compilé, VLCAD
  compilé, **17 tests sur 17** ; échec au contrôle des dépendances du paquet (plugins Qt -> @rpath/libQt6Core.6.dylib
  absent), corrigé ensuite par `tools/macos/fix_bundle.py` (essayé sous Linux sur de vrais Mach-O arm64 + x86_64,
  puis fusion `lipo` : 6 binaires `x86_64 arm64`).
- **Non vérifié** : aucune compilation sur un vrai Mac avant la publication (elle se fait dans GitHub Actions :
  Qt et OpenCASCADE à compiler par vcpkg une à deux heures par architecture la première fois) ; affichage Retina,
  souris et raccourcis (Cmd au lieu de Ctrl) sur Mac ; Hackintosh.

## Vérifié pour l'alpha 0.19
- `geom/EdgeFeatures` : suite `test_edgefeatures` (4 cas) : congé R 2 sur une arête de boîte (volume − (4 − π)·30, exact à 1e-3), chanfrein 2 (− 60 exact), arête donnée deux fois, rayon trop grand refusé ; contour d'une face (4 arêtes), cylindre (couture exclue), erreurs (aucune arête, rayon nul, arête d'une autre pièce) ; fonction de l'arbre : largeur modifiée en amont puis rayon 2 -> 3 (volumes exacts), ancienne référence sans signature refusée proprement, chanfrein paramétrique ; signature : boîte 50 x 30 x 20 -> 80 x 45 x 35 avec congé sur 5 arêtes (les 5 retrouvées, arêtes déplacées suivies), trou Ø 6 -> Ø 8 (cercle du dessus retrouvé, pas celui du dessous), deux trous à égale distance -> ambiguïté refusée, trou décalé de 4 mm -> retrouvé.
- `project` : chanfrein relu avec sa signature et rejoué (volume exact) (`test_project`).
- `geom/PartColors` : suite `test_partcolors` (2 cas) : instance (même géométrie déplacée), copie tournée + déplacée, autre longueur, boîte tournée de 90° ; maillages (même boîte déplacée, décalage float 3e-5, autre boîte, boîte exacte vs maillée) ; couleurs automatiques par groupe, couleur choisie transmise aux identiques, masque des nouvelles pièces. `test_project` : couleur `#04a0ff` relue, absence = défaut.
- Groupes : M200 68 pièces -> 19 groupes en 0,09 à 0,14 s (surface et volume calculés seulement quand la topologie est ambiguë ; 2,0 s sinon) ; cube_gears.3mf 17 pièces -> 4 groupes (8 goupilles dont les surfaces diffèrent de 3e-5 par arrondi float).
- Essai GUI couleurs : M200 ouverte -> châssis gris, pièces colorées, pastilles dans l'arbre ; clic droit > Couleur… sur un axe X : rouge appliqué aux 2 axes X ; case décochée : vert sur un seul ; Ctrl+Z ; Entrée valide le dialogue (corrigé : lançait « Prendre une couleur à l'écran ») ; deux boîtes identiques : même couleur. cube_gears.3mf : 4 couleurs, une par groupe. OBJ de 3 objets (2 cubes identiques à des places différentes + 1 pavé) : cubes de la même couleur, pavé d'une autre ; gris neutre réservé à une pièce au moins 8 fois plus encombrante que chacune des autres (châssis M200 : oui ; pavé de l'OBJ : non).
- Essai GUI congé : boîte, clic droit sur la face du dessus > Congé : 4 arêtes pré-choisies (surlignées), clic sur l'arête verticale avant -> 5 ; R 2 -> « Congé 1 — R 2 mm, 5 arêtes », 29 849,127 mm³ ; double-clic -> R 5 recalculé (29 091,169) ; boîte passée à 80 mm -> congé suivi (46 769,266). M200 : châssis (STEP sans historique), Fonctions > Congé, clic sur l'arête verticale avant, R 2 -> volume − 310,743 mm³ = (4 − π) × 362.
- **Non vérifié** : Windows ; congés sur arêtes de faces gauches (B-splines de STEP) au-delà du châssis M200 ; aperçu en direct du congé (pas encore : on voit les arêtes, pas le résultat avant OK).

## Vérifié pour l'alpha 0.18
- `geom/MoveSnap` : suite `test_movesnap` (3 cas) : appui face contre face (70 mm), faces alignées / centres (100 mm), arrondi au pas hors accroche, position de départ, contact réel 70 mm en +Y et rien en −Y, contact « collant » (tenu jusqu'à 70 + 3 × rayon, libre au-delà), axe Ø 8 aligné sur un alésage (38 mm), pas ronds.
- `geom/DirectEdit` : `stretchRodFromCylinderFace` : axe Ø 8 x 300 allongé de 25 côté clic (x 0 -> 325, volume + π·16·25), raccourci de 50 côté opposé, sens imposé, direction non parallèle refusée ; un alésage reste refusé.
- M200 : les 4 axes Ø 8 (X 334,96 mm, Y 347,66 mm) allongés de 20 mm depuis la face cylindrique, volume + 1005,31 mm³ exact, extrémité côté clic. Accroches de déplacement préparées en 21 à 26 ms (228 à 453 cibles), contact dans les deux sens en 1,3 à 1,6 s (en arrière-plan).
- Essai GUI (Xvfb) : deux boîtes, Boîte 1 reculée de 100 mm, « Déplacer à la souris », flèche verte glissée : +49 mm par pas de 1 mm, puis accroche « contact avec « Boîte 2 » » à +70,000 mm, tenue en tirant au-delà ; relâché -> fonction « Déplacement 1 » cumulée à Y −30 mm, trièdre replacé ; Ctrl+Z -> retour à −100, mode toujours actif. M200 : axe X sélectionné dans l'arbre, Fonctions > Déplacer, flèche Z glissée (accroche « centres alignés avec Y Axis Axle »), Échap -> retour sans modification. Cylindre R 15 x 40 : clic droit sur la face latérale > « Longueur de l'axe » -> 60 mm de l'autre côté (volume 42 411,5, centre Z 10), plan de coupe manuel affiché Z = 20.
- **Non vérifié** : Windows ; glisser avec une vraie souris (seulement xdotool) ; écran haute densité (taille du trièdre multipliée par le facteur d'échelle, non essayé).

## Vérifié pour l'alpha 0.17
- `geom/Feature` : suite `test_features` (4 cas) : extrusion + enlèvement « à travers tout » recalculés après changement d'épaisseur et d'esquisse (volumes exacts), boîte + ajout, cylindre, révolution (tube : volume exact à 1e-5) avec axe par identifiant et message si l'axe disparaît, forme figée, échec localisé sur la bonne fonction.
- `project` : historique relu à l'identique (corps de départ, enlèvement, forme figée, boîte, déplacement), rejoué avec le même volume ; fonction inconnue -> historique de la pièce ignoré, forme conservée (`test_project`, 10 cas).
- `geom/Contact` : suite `test_contact` (2 cas) : boîtes face à face (20 mm exacts), obstacle plus petit trouvé par les rayons inverses, obstacle le plus proche, contact déjà établi (0), glissement côte à côte non bloqué, direction diagonale, cylindre sur plaque (18 mm exacts), sphère contre paroi (15 mm, jamais avant la vraie surface, écart < 0,05 mm), cube STL.
- M200 (68 pièces) : contact vers −Z calculé pour 10 pièces ; 0,2 à 0,6 s par pièce, 4,3 s pour le châssis (300 000 triangles).
- Essai GUI (Xvfb) : boîte 50 x 30 x 20, esquisse par clic droit sur la face du dessus, cercle extrudé (ajout 10 mm) ; double-clic sur la boîte -> 80 mm, pièce recalculée ; double-clic sur l'extrusion -> enlèvement à travers tout (volume 47 434,5 = 48 000 − π·3²·20) ; double-clic sur l'esquisse -> Ø 12 coté, « Extruder » -> 45 738,1 mm³ (= 48 000 − π·6²·20). Déplacement −Y 100 mm (fonction « Déplacement 1 »), puis « Aller au contact » +Y : 70,000 mm avec « Boîte 2 ». Plans affichés, clic sur le plan XY -> esquisse ; cote saisie en place 76 -> 120.
- **Non vérifié** : Windows ; molette enfoncée + Ctrl / Maj et clic droit glissé (code relu, non essayé au pointeur réel) ; ouverture d'un projet 0.17 par un VLCAD 0.16 (doit ignorer l'historique : champs supplémentaires seulement).

## Vérifié pour l'alpha 0.16
- `geom/SketchSolver` : suite `test_constraints` (11 cas) : identifiants stables (doublons, suppression, annulation), rectangle H/V (4 degrés de liberté puis 0 avec cotes + point fixe), cote modifiée, conflit refusé avec la contrainte en cause et esquisse intacte, parallèle / perpendiculaire / angle 30°, tangentes ligne-cercle et cercle-cercle, concentrique, Ø, rayons égaux, congé dont le rayon est imposé (raccords et tangences conservés), milieu, entraxe, distance point-ligne, point sur cercle, ligne fixe, redondance compatible signalée, refus (polyligne, types, valeur négative), cote qui suit le dialogue Modifier, 60 rectangles (660 équations) en 36 ms.
- `project` : contraintes et identifiants relus à l'identique, type inconnu ignoré (`test_project`, 9 cas).
- Essai GUI (Xvfb) : rectangle (H/V posées), cercle, tangente cercle / côté, cotes 100 / 45 / Ø 40, extrusion : 100 x 45 x 10, volume 32 433,6 mm³ (= 45 000 - π·20²·10). Dialogue Modifier : longueur 80 acceptée (rectangle conservé), angle 300° sur une ligne verticale refusé (« Contraintes en cause : Verticale »).
- `geom/MeshIO` : suite `test_meshio` (10 cas) : OBJ (objets, groupes, quadrilatères, indices négatifs, lignes continuées, erreurs), zip stocké / deflate / corrompu, 3MF (transformations, unités, composants dans un autre fichier, erreurs, boucle de composants), arêtes vives, faces de maillage refusées proprement par mesures exactes / esquisse / édition directe.
- Fichiers réels : 80 fichiers 3MF du consortium 3MF (exemples + validation) : tous les « MUSTPASS » lus ; 5 refusés avec message (treillis de poutres sans triangles, objets manquants) ; kinect_scan (282 544 triangles) en 116 ms. 24 OBJ de référence (jusqu'à 268 686 triangles, 46 ms). cube_gears.3mf (17 pièces) ouvert dans VLCAD, rendu comparé à la vignette officielle.
- Clic droit : en sélection de pièces sur le châssis M200 -> face plane retrouvée (69 359 mm²), « Changer la longueur » 347 -> 370 mm appliqué ; Mesurer, Regarder cette face, Isoler, Esquisse sur cette face essayés ; sur une face de maillage 3MF : menu sans plantage.
- Mise à jour : faux serveur local (version 0.0.99) -> fenêtre au lancement avec les nouveautés ; case « Sauter cette version » enregistrée, plus de fenêtre au lancement suivant.
- **Non vérifié** : Windows (compilation MSVC de ces nouveautés, zlib via vcpkg, associations `.obj` / `.3mf` de l'installateur), lecture 3MF de fichiers zip64 (> 4 Go, refusés avec message).

## Vérifié pour l'alpha 0.15
- Ruban (`ui/Ribbon`) essayé sous Xvfb à 1400 x 850 : les 7 onglets s'affichent, libellés non tronqués, onglet Esquisse entièrement visible sans défilement à 1400 px ; boutons Esquisse / Vue éclatée / Projection (3 vues) / Faces + clic droit (Changer la longueur) / Nouveau devis / Importer SVG + Extruder utilisés par clics réels ; passage automatique à l'onglet Esquisse puis retour à Accueil ; thème clair (commande `theme clair`) : icônes claires rechargées.
- Icônes : planches de contact relues (sombre et clair), 32 et 64 px.
- Workflow « publication à chaque version » : script de décision exécuté localement sur 5 cas (push main nouvelle version -> publie ; push main version déjà étiquetée -> tests seulement ; étiquette manuelle -> publie ; pull request -> rien ; lancement manuel -> paquets sans publication). **Non vérifié** sur GitHub : création de l'étiquette par `gh release create --target` (à confirmer au premier push de l'alpha 0.15).
- **Non vérifié** : rendu du ruban sous Windows (polices, échelle 125 / 150 %) et sous KDE Fedora.
- Connu : la touche F sert à la fois à « Ajuster » (vue 3D) et à « Congé » (esquisse) ; conflit déjà présent, non corrigé.

## Vérifié pour l'alpha 0.14
- `core/UpdateInfo` : suite `test_update` (versions et comparaison numérique, choix du fichier par plateforme, réponses invalides / brouillon / sans fichier, étiquette de la version courante).
- Parcours complet de mise à jour Linux sous Xvfb avec un faux serveur local (`VLCAD_UPDATE_URL`) : fenêtre « VLCAD alpha 0.99 est disponible », Installer -> téléchargement -> nouvelle « AppImage » exécutable, ancienne supprimée, nouvelle lancée, VLCAD fermé. Taille incorrecte -> « Téléchargement incomplet… Rien n'a été modifié », ancien fichier intact.
- **Non vérifié** : appel réel à l'API GitHub (le dépôt n'existe pas encore ; réseau limité ici), mise à jour Windows (lancement de l'installateur par ShellExecute), workflow GitHub Actions (syntaxe YAML et commandes sed / awk de publication testées localement seulement).

## Vérifié pour l'alpha 0.13
- `geom/DirectEdit.cpp` + `moveHole` (Hole.cpp) : suite `test_directedit` (12 cas : boîte allongée / raccourcie avec volumes et cotes exacts et 6 faces recollées ; trou côté fixe intact et rond, trou côté mobile déplacé ; tranche non uniforme refusée puis plan automatique valable ; tôle en L ; trou débouchant et borgne déplacés, volumes conservés ; trou hors matière refusé ; congé R5 -> R12 -> R2 avec volumes exacts, rayon impossible refusé ; pli de tôlerie détecté ; faces inadaptées refusées).
- Châssis M200 (1 solide, 107 faces) : largeur 347 -> 372 (0,66 s) et -> 317 (1,2 s) ; coin de fenêtre R18 -> R8 (0,15 s) ; trou Ø3 déplacé ; résultats valides.
- Essai GUI Linux : clic droit -> passage en sélection de faces -> clic droit sur le châssis -> « Changer la longueur (391 mm selon Y) » -> 430 mm -> châssis 347 x 430 x 362, Ctrl+Z disponible.
- Expériences écartées : pli de tôlerie (deux cylindres coaxiaux) — la suppression d'une seule face de pli donne un solide invalide au recongé ; refusé avec message, à traiter avec un vrai module tôlerie.

## Vérifié pour l'alpha 0.12
- `project/Project.cpp` (bibliothèque cao_project, Qt Core) : suite `test_project` (pièces : noms accentués, visibilité, matière, volumes, positions, pièce vide ; instances partagées après relecture ; esquisse : 4 types d'entités, bulges, repère, référence, valeurs exactes ; projet vide ; fichier au nom accentué ; refus : non-JSON, autre format, version future, nombre de pièces incohérent, géométrie tronquée, fichier absent).
- M200 (68 pièces) : enregistrement 51 ms (580 Ko sans maillage, 1,7 Mo avec), relecture 26 ms, volumes et noms identiques.
- Essai GUI Linux : STEP + ligne d'esquisse -> Enregistrer sous -> titre sans * -> Nouveau -> Ouvrir le .vlcad (68 pièces, esquisse en bleu) -> suppression d'une pièce -> titre « * » -> quitter -> question en français -> « Ne pas enregistrer » ferme l'application, fichier inchangé. Ouverture d'un .vlcad passé en argument.
- **Non vérifié** (pas de Windows) : associations de fichiers de l'installateur ([Registry], HKA).

## Vérifié pour l'alpha 0.11
- `geom/Svg.cpp` (sans Qt) : suite `test_svg` (12 cas : unités/viewBox, axe Y, échelle, cercle exact, tolérance des arcs, logo avec trous extrudé au volume exact, use/defs/masqués/texte, syntaxe compacte, rect arrondi + matrix, fichiers invalides). Corpus de 1 500 SVG réels du système : 1 497 lus, 3 refusés à raison (polices SVG sans formes) ; sur 400, 397 donnent des faces extrudables.
- Logo « VLCAD » (lettres d'une vraie police, quadratiques) : 8 contours, 6 faces, A et D évidés ; 387 faces latérales avec des segments seuls, 81 avec la reconstruction en arcs ; volume identique à 0,01 %.
- Essai GUI Linux : menu, dialogue de taille, esquisse, extrusion de 10 mm.
- Signalement « impossible d'éditer l'esquisse après ouverture d'un STEP » : non reproduit (F3, bouton Esquisse, nouvelle esquisse et extrusion fonctionnent avec le M200 ouvert). Précisions demandées à l'utilisateur.

## Vérifié pour l'alpha 0.10
- `package_linux.sh` exécuté de bout en bout ici (Ubuntu 24.04, Qt 6.4, OCCT 7.6.3) : AppImage de 45 Mo produite, auto-test de l'AppImage OK (offscreen), puis VLCAD lancé depuis l'AppImage sous X11 (Xvfb) avec le STEP Zortrax M200 en argument : écran d'accueil, puis 68 pièces chargées et affichées.
- Contenu vérifié : 28 bibliothèques OpenCASCADE, Qt (Core, Gui, Widgets, XcbQpa, DBus), plugins xcb/offscreen/images (JPEG) ; libc, libstdc++, libGL, fontconfig pris sur le système (liste d'exclusion standard de linuxdeploy). Lanceur « type2-runtime » statique (pas de FUSE 2).
- Fedora 44 (utilisateur) : qmake6 trouvé, compilation + tests OK, puis échec de linuxdeploy : son `strip` intégré ne connaît pas `.relr.dyn` → `NO_STRIP=1` ajouté. 2e essai : AppImage produite mais auto-test code 127 (chargement d'une bibliothèque, cause non identifiée faute de sortie). Hypothèse : patchelf 0.15 du module Qt sur les bibliothèques Fedora 44 → `PATCHELF` = patchelf 0.19.1 extrait de linuxdeploy (vérifié ici : le module Qt l'utilise bien, 136 appels). Le script affiche maintenant le diagnostic en cas d'échec. Lancement sur une autre distribution non vérifié.

## Vérifié pour l'alpha 0.09
- Échec signalé par l'utilisateur sous Fedora 44 (GCC 16.2, Qt 6.11.2, langue française) reproduit ici avec `LC_ALL=fr_FR.UTF-8` (mêmes 3 échecs), corrigé, puis 6/6 en langue C et en français. Le nouveau test échoue sur l'ancien code et passe sur le nouveau.
- Règle : ne jamais formater ni lire un nombre avec printf/strtod/stod/ostringstream sans locale classique ; utiliser `fixedNumber` (NumFormat.h) ou std::to_chars / from_chars.

## Vérifié pour l'alpha 0.08
- Écran d'accueil vu sous Linux (Xvfb) : sans bordure, version « alpha 0.08 » en bas, fenêtre principale affichée après ~2 s. `--selftest` : « Architecture : 64 bits », « Écran d'accueil : OK ». Tests 6/6.
- **Non vérifié** (pas de Windows ni d'Inno Setup ici) : `installer/vlcad.iss` (mode administrateur / Program Files, page de dossier, code Pascal de contrôle du dossier et de désinstallation de l'ancienne version « profil »).

## Vérifié pour l'alpha 0.07
- Linux : compilation, 6 suites de tests vertes, `--selftest` code 0 (PNG et JPEG).
- Avertissements d'obsolescence OCCT 8 supprimés : les 4 en-têtes concernés (`TopTools_ListOfShape.hxx`, `TopTools_IndexedMapOfShape.hxx`, `TopTools_IndexedDataMapOfShapeListOfShape.hxx`, `TDF_LabelSequence.hxx`) ne sont plus inclus ; `geom/OcctAliases.h` utilise les types NCollection identiques (vérifié dans les sources OCCT V8_0_1). Compilation OCCT 8 à confirmer chez l'utilisateur.
- **Non vérifié** (pas de PowerShell ici) : la nouvelle étape dumpbin de `package_windows.ps1` et le journal windeployqt.

## Vérifié pour l'alpha 0.06
- Chez l'utilisateur (Windows, OCCT 8.0.1, Qt 6.11.3, MSVC 19.44) : compilation complète, `ctest` 6/6, `package_windows.bat` jusqu'à l'auto-test inclus (RESULTAT OK). Inno Setup n'était pas installé. Défaut trouvé : JPEG absent (jpeg62.dll, dépendance de qjpeg.dll, non copiée par windeployqt), corrigé en 0.07.
- `vlcad --selftest` compilé et exécuté sous Linux : code 0, rapport complet.
- **Non vérifié** (pas de Windows ni de PowerShell ici) : `package_windows.ps1` et `installer/vlcad.iss`. Relus ligne à ligne ; encodages contrôlés (UTF-8 avec BOM, exigé par Windows PowerShell 5.1 et Inno Setup pour les accents). Premier essai à faire par l'utilisateur.

## Vérifié pour l'alpha 0.05
- `ctest` : 6 suites, 100 % (test_projection : 30 cas, dont congé (aire exacte d'un rectangle arrondi), changement / suppression de rayon, chanfrein, révolution : cylindre, demi-tour, tube, profil traversant refusé).
- Interface : vue éclatée sur le Zortrax M200 (aller / retour F4) ; rectangle 60 × 40, congés R8, rayon passé à R15 (côtés 45 et 25 : tangence conservée) ; révolution à 270° autour d'une ligne (encombrement 140 × 40 × 140 conforme).
- Précision de l'utilisateur sur les « 3 côtés manquants » : il était en disposition « une vue par pièce » (chaque pièce seule) : comportement normal.

## Vérifié pour l'alpha 0.04
- Fichier de l'utilisateur « Zortrax M200 - Assembly.stp » (Inventor 2025, 68 pièces) : plantage à l'ouverture reproduit (corruption mémoire, maillage parallèle d'instances partagées), corrigé, ouverture vérifiée dans l'interface.
- Projection rapide du Zortrax : 6 vues en 4,1 s, 3 vues en 2,7 s (2 cœurs) ; vue de dessus identique au mode exact.
- `ctest` : 6 suites, 100 % (test_projection : 26 cas, dont reconstruction de courbes, mode rapide vs exact, pièces instanciées, 6 vues, esquisse placée en 3D).
- Interface : bascule 3D / esquisse (boutons et F3), esquisse affichée en bleu sur la face avant de la machine.
- Signalé par l'utilisateur, non reproduit : « il manquait 3 côtés de ma machine » (avec l'alpha 0.02). Avec l'alpha 0.04, tous les côtés du cadre sont présents ; la mise en plan 3 vues ne montre par définition que 3 côtés (6 vues ajoutées). À reconfirmer.

## Vérifié pour l'alpha 0.03
- `ctest` : 6 suites, 100 % (test_projection : 20 cas, dont équivalence avec le calcul global d'OpenCASCADE, indépendance au nombre de threads, progression et annulation).
- Interface : STEP de 300 pièces (24 Mo) ouvert avec barre d'activité ; projection 3 vues avec arêtes cachées (900 tâches, 51 000 arêtes) en 9,7 s sur 2 cœurs avec fenêtre de progression ; annulation en cours de calcul (« Projection annulée », esquisse précédente conservée).
- Problème signalé par l'utilisateur (« Esquisse depuis les pièces 3D ne m'emmène pas dans l'esquisse ») : cause probable = calcul long sans aucun retour visible ; la fenêtre de progression le montre désormais. À reconfirmer sur son fichier.

## Vérifié pour l'alpha 0.02
- `ctest` : 6 suites, 100 % (dont test_projection 17 cas, test_quote 10 cas).
- Interface (écran virtuel Linux) : devis sur un STEP de 4 pièces (platine détectée en tôle → laser, autres en CNC), tarifs modifiés et enregistrés, PDF DEV-2026-0001 généré et relu, numéro suivant passé à 2 ; projection 3 vues avec arêtes cachées ; projection de la platine en vue de dessus avec toutes les cotes ; Ø20 → Ø25 dans l'esquisse ; angle 90° → 80° entre deux lignes avec contour qui suit.
- **Non vérifié** : compilation Windows des alpha 0.01 et 0.02.

## Vérifié pour l'alpha 0.01
- Compilation complète sous Linux (Ubuntu 24.04, GCC 13, Qt 6.4.2, OpenCASCADE 7.6.3) via `build_linux.sh`, depuis un dossier vide.
- `ctest` : 4 suites, 100 % (test_core, test_geom, test_drawing 13 cas, test_editing 18 cas).
- Application lancée dans un écran virtuel et pilotée au clavier / souris : ouverture d'un STEP (4 pièces), masquage, mesure d'un trou (Ø20, débouchant, profondeur 12), changement Ø20 → Ø25 (écart de volume = π·(12,5²−10²)·12 au millième), annulation (volume d'origine retrouvé), mesure d'arête (30 mm), angle entre arêtes (90°), cote conservée, conversion d'entités dans l'esquisse.
- **Non vérifié** : compilation Windows de l'alpha 0.01 (à faire par l'utilisateur avec `build_windows.bat`).

## Bugs corrigés dans l'alpha 0.01
- Pièces impossibles à sélectionner après affichage avec mode -1 (corrigé : affichage en mode 0 puis activation des modes).
- Message de l'outil Ligne affiché au démarrage hors esquisse.
- Dimensions affichées avec la marge de tolérance (120,067 au lieu de 120).
- `DetectedShape()` obsolète remplacé (risque de non-compilation avec OpenCASCADE récent).

## Bugs / limites connus
- Règle pour tout nouveau calcul parallèle : les pièces d'un assemblage peuvent PARTAGER leur géométrie (instances). Lecture concurrente : sans risque. Écriture (maillage, modification) : copier d'abord ou dédoublonner par TShape.
- Mode rapide : précision des arêtes cachées et des silhouettes liée au maillage (flèche 0,1 % de la taille de la pièce, entre 0,005 et 0,2 mm).
- Devis : estimations simplifiées (brut parallélépipédique, débit d'ébauche moyen, longueur de coupe = contour de la plus grande face plane). Une platine avec congés sur les arêtes donne un contour légèrement intérieur. Pas encore de remises par quantité ni de gestion des clients (saisie libre).
- Projection : maillages STL ignorés (pas d'arêtes exactes) ; ellipses et courbes gauches converties en polylignes (flèche 0,01 mm) ; pas encore de cotes automatiques ni de cartouche sur la mise en plan.
- Vue éclatée : écartement radial depuis le centre de l'ensemble (pas encore d'éclaté par sous-ensemble ni le long d'un axe choisi).
- Congé / chanfrein : uniquement entre deux lignes droites (pas ligne-arc ni arc-arc).
- Édition directe : étirer coupe tout ce que traverse le plan (une fenêtre traversée s'allonge avec la pièce ; imposer le plan pour choisir) ; les autres pièces d'un assemblage ne suivent pas (pas encore de contraintes d'assemblage) ; trou borgne déplacé : fond plat ; rayon de pli de tôlerie et arrondis toriques (arêtes courbes) non pris en charge.
- Import SVG : texte non vectorisé et images ignorés ; feuilles de style CSS (classes) non lues, seul l'attribut / style en ligne `display:none` masque un élément ; règle de remplissage « nonzero » traitée comme pair/impair (différence seulement pour des contours imbriqués de même sens) ; pas de courbes B-spline exactes (segments + arcs à la tolérance).
- Contraintes : pas de symétrie, pas de relations posées automatiquement pendant le tracé (sauf rectangle), pas de déplacement à la souris d'une esquisse contrainte ; polylignes non contraignables (à éclater) ; solveur dense limité à 1 500 équations ; une cote garde sa valeur jusqu'au congé / chanfrein qui la met à jour.
- Maillages (STL, OBJ, 3MF) : une face triangulée par pièce, sans géométrie exacte : pas de Ø / rayon mesurable, pas d'esquisse sur face ni d'édition directe ; couleurs et matériaux des OBJ / 3MF ignorés.
- Modification de trou : lamages, fraisures et trous qui se croisent non gérés en réduction (message clair). Trou borgne réduit : fond plat.
- Opérations booléennes et trous calculés sur le thread de l'interface (curseur d'attente) ; à déplacer en arrière-plan pour les grosses pièces.
- Congés / chanfreins : une arête est retrouvée après recalcul par sa signature (type, direction, faces planes voisines) ; si deux candidates se valent, le recalcul s'arrête (message) ; rayon constant (pas de rayon variable) ; pas d'aperçu avant OK.
- Historique : plans d'esquisse absolus (une esquisse posée sur une face ne suit pas la face si la pièce change en amont) ; les modifications directes restent figées (non recalculables) ; pas encore de congés / chanfreins 3D, perçages ni répétitions comme fonctions ; « à travers tout » dans un seul sens depuis le plan.
- Contact : calculé sur maillage (exact sur faces planes, ±0,05 mm sur faces courbes) ; pièces déjà imbriquées au départ non détectées ; pas encore de déplacement à la souris ni de contraintes d'assemblage.
- Vue en coupe : un seul plan à la fois ; le remplissage demande des solides fermés (un maillage ouvert ou une coque
  n'est pas rempli) ; les propriétés de section ignorent les maillages ; la vue éclatée est désactivée à l'ouverture
  de la coupe.
- Lignes cachées apparentes : calcul d'OpenCASCADE pièce par pièce (une arête cachée par une AUTRE pièce reste en trait
  plein). « Lignes cachées supprimées » n'a pas cette limite.
- Case « masquée » peu visible dans le thème sombre (le nom grisé compense).
- Sous Wayland, la vue 3D passe par XWayland (`QT_QPA_PLATFORM=xcb` forcé si non défini).
- Chargement STL jugé lent par l'utilisateur au départ (lecture RWStl ajoutée, plus rapide d'après lui).

## Modules à développer (ordre proposé)
Feuille de route validée par l'utilisateur le 23/11/2026 (« allons-y ») :
1. ~~Format natif `.vlcad`~~ — fait en alpha 0.12 (format 1 : pièces + une esquisse ; l'arbre paramétrique s'ajoutera au format 2).
2. ~~Contraintes et cotes pilotantes d'esquisse (solveur)~~ — fait en alpha 0.16 (reste : symétrie, relations automatiques, glisser).
3. ~~Arbre de construction paramétrique~~ — premier niveau fait en alpha 0.17 (esquisse -> extrusion / enlèvement / révolution, boîte, cylindre, déplacement ; modifiable après coup). Reste : suivi des faces (esquisse liée à une face), fonctions 3D dans l'arbre.
4. Fonctions 3D : ~~congés et chanfreins sur arêtes~~ (alpha 0.19) ; restent coque, perçages, répétitions, symétrie.
5. Mise en plan complète (cartouche ISO 7200, cotes, PDF) puis nomenclature (BOM).
6. Assemblages avec contraintes entre pièces.
- Édition directe des STEP : demandée par l'utilisateur le 23/11 (paroi, alésage, trou, longueur, courbe) — faite en alpha 0.13 (sauf rayon de pli de tôlerie).
- Plus tard : import .blend (reporté par l'utilisateur).
- **Réunion du 03/12/2026** (Vincent, démonstration SolidWorks / CATIA) : ordre détaillé dans `docs/REUNION_2026-12-03.md`.
  0.21 vue de coupe + propriétés de section, styles d'affichage, iso / perspective, fond, Espace = orientation ;
  0.22 Ctrl+C / V / A, matériau et masse par pièce, mesure au survol, mini-barre, export JPEG ;
  0.23 plans de référence, conditions de fin d'extrusion ; 0.24–0.25 coque, répétitions, symétrie, balayage,
  cotes nommées ; 0.26 zébrures, courbure, rendu réaliste, interférences ; 0.27+ assemblages contraints.

## Dernière compilation réussie
- Linux : alpha 0.20 (Claude), 17 suites, tests 100 % en langue C et fr_FR. Fedora 44 (utilisateur) : compilation OK en 0.08, 2 suites en échec (virgule décimale) corrigées en 0.09.
- Windows : alpha 0.06 — `ctest` 6/6 vert chez l'utilisateur (OCCT 8.0.1, Qt 6.11.3).

## Dépôt et publication
- Dépôt GitHub public `Luigi084/VLCAD` (branche `main`), versions publiées automatiquement à chaque push sur `main` dont le numéro CMake n'est pas encore publié (étiquette `vX.Y.Z` créée par la CI, `docs/PUBLIER.md`). Mises à jour in-app depuis `releases/latest`. Site : https://vlcad.crea-dictive.fr. Auteur : Luigi Laplace.

## Distribution Linux
- `package_linux.sh` → AppImage (linuxdeploy + plugin Qt, outils dans `tools/linux`, ignorés). Détails : `docs/APPIMAGE.md`.

## Distribution Windows
- `package_windows.bat` (enveloppe de `package_windows.ps1`) puis `installer/vlcad.iss` (Inno Setup ≥ 6.3). Détails : `docs/INSTALLATEUR.md`.
- Installation dans Program Files (admin), dossier choisi à la 1re installation, 64 bits uniquement.
- `AppId` de l'installateur FIXE : {8E4B7C2A-5D1F-4A9E-B3C6-2F7D9A1E4B58}. Ne jamais le changer (sinon plus de mise à jour en place).

## Reprendre le développement
1. Windows : copier le contenu du zip par-dessus le dossier existant (conserver `build\`), puis `build_windows.bat` (compile et lance les tests).
2. Linux : `./build_linux.sh` (indique les paquets manquants).
3. Commandes texte utiles pour tester sans souris : `ouvrir <chemin>`, `boite L l h`, `mesure`, `diametre <d>`, `eclater`, `devis`, `tarifs`, `plan2d`, `annuler`, `retablir`, `version`, `aide`.
4. Mettre à jour ce fichier et `CHANGELOG.md` à chaque lot.
