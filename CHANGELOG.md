# Historique des versions de VLCAD

## beta 0.18 — 30 décembre 2026

### Fichiers
- **Glisser-déposer** : un ou plusieurs fichiers glissés sur la fenêtre s'ouvrent, formats des plugins compris (zip
  Forza, `.blend`…). La notice l'annonçait déjà, à tort.
- **Fichier > Exporter avec un plugin** : les plugins peuvent maintenant ajouter des formats d'export. Premier plugin de
  ce type : **GLB** (glTF 2.0) pour les jeux vidéo, avec noms, sous-ensembles, couleurs et pièces identiques partagées.
- Plugin **Blender 1.1** : enregistre aussi en `.blend`, pour Blender 4.0 et suivants, sans Blender installé.
- **STEP des maillages** : une pièce importée en maillage (Forza, `.blend`, STL, OBJ, 3MF) est écrite dans le STEP en
  petites faces planes, une par triangle, à son nom et dans son sous-ensemble ; solide si le maillage est fermé. Au-delà
  de 20 000 triangles, niveau de détail au choix, avec le nombre de faces et la taille du fichier.
- **Matières gardées jusqu'au GLB et au `.blend`** : un modèle Forza (plugin 1.1) s'ouvre avec ses matières, visibles dans
  la vue 3D : peinture vernie à la teinte d'origine, vitres transparentes, plastiques, métaux, cuir, caoutchouc… Une
  couleur donnée à une pièce remplace les teintes (« Couleur par défaut » les rend), un matériau remplace tout.

### Matériaux
- **Verres et plastiques transparents** : verre flotté, trempé, feuilleté, teinté, dépoli, borosilicate, quartz,
  vitrocéramique ; polycarbonate et PMMA clairs, fumés ou opales, PETG, PVC cristal, PS, SAN, résine transparente…
  Transparents dans la vue 3D et dans les exports.

### Arborescence
- **Outils > Traduire l'arborescence** (plugin) : pièces et sous-ensembles renommés en un clic dans la langue de VLCAD,
  hors ligne (`wingMirrorR_a` devient « Rétroviseur droit »).

### Corrections
- Exporter en STL une pièce importée en maillage (STL, OBJ, 3MF, plugins) échouait ; dans un assemblage, elle manquait
  sans avertissement.
- Exporter en STEP un maillage importé donnait un fichier vide ou fermait VLCAD.

## beta 0.17 — 30 décembre 2026

### Plugins
- **Outils > Plugins…** : catalogue de plugins à télécharger au choix depuis le dépôt de VLCAD (installer, mettre à
  jour, supprimer). Un plugin est un programme séparé qui ajoute un format à l'ouverture ; son empreinte est vérifiée.
- Premier plugin, **Forza** : zips de voitures, `.carbin` et `.modelbin` des jeux Forza, assemblés, en mm. Maillages
  sans textures ni pneus ; archives chiffrées refusées. D'après ForzaTech extraction tools, de Doliman100.

## beta 0.16 — 27 décembre 2026

### Assemblages
- **Répétition de composants paramétrique** : la répétition est gardée dans le projet (arbre > « Répétitions de
  composants ») et ses copies, en italique, **suivent l'original** : forme, historique, matériau, couleur et
  déplacement. Double-clic sur la répétition : nombre, pas, direction ou pièces répétées modifiables (copies ajoutées
  ou retirées). Une copie supprimée le reste ; clic droit : « Rendre les copies indépendantes » ou « Supprimer la
  répétition et ses copies ». Les copies sont fixes et non contraintes. Aussi dans les assemblages de fichiers
  (`.vlasm` version 3).
- **Contrainte d'engrenage** : rotations de deux roues liées par un rapport (proposé : rapport des rayons), en sens
  inverse ou de même sens (courroie, couronne intérieure), à partir de la position actuelle.
- **Contrainte pignon-crémaillère** : rotation du pignon liée à la translation de la crémaillère (rayon primitif
  proposé : celui du pignon). Groupe « Mécanique » de l'onglet Assemblage ; Glisser, résolution et degrés de liberté en
  tiennent compte.
- Assistant IA : `pattern_components` crée une répétition paramétrique et modifie une répétition existante
  (`pattern`) ; `describe_document` liste les répétitions.

### Tôlerie
- **Facteur K selon le matériau** : table par famille de matériaux (aciers, inox, aluminiums, cuivreux, titane) ou par
  matériau précis, trois facteurs K selon R / t, modifiable (bouton « Table… ») et gardée sur l'ordinateur ; les
  facteurs choisis sont enregistrés dans la pièce.
- **Longueur des rabats** : droite après le pli (comme avant), ou jusqu'à l'arête vive extérieure ou intérieure (cotes
  d'un plan sans les rayons). Un rabat trop court pour la longueur choisie est refusé.

### Mise en plan
- **Feuille de nomenclature** (bouton « Nomenclature ») : le tableau de l'ensemble seul, en tête de feuille, sur
  plusieurs colonnes quand il est long ; lignes qui ne tiennent pas signalées. Assistant IA : `create_drawing_sheet`
  avec `bom_sheet`.
- **Cote arête – point** : distance d'un point à une arête droite, mesurée perpendiculairement à l'arête. Assistant
  IA : `add_drawing_dimension` avec `"kind": "edge_point"`.

### Notice
- Notice PDF française et anglaise mise à jour : répétition paramétrique, engrenage, facteur K selon le matériau,
  longueur des rabats, feuille de nomenclature, cote arête – point ; 35 captures.

### Format
- Projet au format 15 dès qu'une de ces nouveautés est utilisée.

### Pas encore fait
- Contrainte de came, rabat sur un arc du contour, position du rabat (matière intérieure / extérieure) : à venir.

## beta 0.15 — 23 décembre 2026

### Notice d'utilisation
- **Notice PDF complète** en français (`VLCAD-Notice-fr.pdf`) et en anglais (`VLCAD-Manual-en.pdf`) : installation,
  interface, 3D, fichiers, esquisses, pièces, édition directe, mesures, tôlerie, assemblages, mise en plan, assistant
  IA, devis, raccourcis et commandes ; 32 captures d'écran. Refaite à chaque version : les captures sont prises
  automatiquement dans le logiciel (`vlcad --capture-notice=<dossier>`), le PDF est composé à partir de
  `docs/notice/fr.md` et `docs/notice/en.md` (`tools/notice/make_notice.sh`) et joint à chaque version publiée sur
  GitHub ; les PDF de la version sont aussi dans `docs/notice/`.

### Tôlerie
- **Rabats sur un rabat** : colonne « Rabats suivants » du dialogue de tôle ; chaque rabat peut porter une suite de
  plis (angle, longueur droite, rayon, sens) : retour en U ou en C (même sens), marche en Z (sens inverse), profil en
  chapeau… Pièce, aperçu, zones de paroi (perçages reportés) et développé (une ligne de pliage par pli) en tiennent
  compte. Projet au format 14 dès qu'ils sont utilisés.

### Mise en plan
- **Cote entre arêtes** : distance entre deux arêtes parallèles, mesurée perpendiculairement à elles, à n'importe quel
  angle ; on clique n'importe où sur chaque arête (l'arête survolée est surlignée). Arêtes non parallèles ou vues en
  bout : refusées.
- **Coupe oblique** : trait de coupe incliné, défini par deux clics dans une vue ; double-clic : angle exact, côté
  regardé. Hachures, trait mixte fort aux bouts, flèches et lettres comme les autres coupes.
- Assistant IA : `add_drawing_dimension` accepte `"kind": "parallel"`, `add_drawing_view` un `angle` de coupe.
- Projet au format 14 dès qu'elles sont utilisées.

### Assemblages
- **Aperçu des contraintes** : avant d'être ajoutée, la contrainte montre la pièce à la place qu'elle prendra ;
  « Inverser le sens » la retourne quand l'autre sens donne une autre place ; OK ou Annuler.
- **Répétition de composants** linéaire ou circulaire (onglet Assemblage > Répétition) : copies des pièces choisies le
  long d'une direction ou autour d'un axe (X, Y, Z, axe de référence, arête ou face cylindrique cliquée). Les copies
  sont des pièces indépendantes (« Cube (2) », « Cube (3) »…) qui partagent la géométrie de l'original ; une étape
  d'annulation. Assistant IA : outil `pattern_components` (IA personnalisée : 39 outils déclarés).

### Corrections
- Arbre : le nombre de plis d'une tôle compte les rabats sur un rabat.
- Windows : numéro de version du fichier `vlcad.exe` (resté à 0.13.1 dans la 0.14).

## beta 0.14 — 23 décembre 2026

### Assemblages
- **Contraintes sur arêtes et sommets** : coïncidence et distance entre sommets (sommet sur sommet, à distance), sommet
  sur un plan ou sur un axe, arête droite dans un plan, arêtes alignées (même droite), arête circulaire concentrique
  à un alésage ou à une autre arête ; parallélisme et angle entre arêtes. On clique une face, une arête ou un sommet
  de chaque pièce ; une paire qui ne convient pas est refusée avec la raison.
- **Bornes** : une distance ou un angle peut varier librement entre un minimum et un maximum (coulisse à course
  limitée, charnière à débattement limité) ; double-clic sur la contrainte > « … libre entre deux bornes ».
- **Degrés de liberté** dans l'arbre : pour chaque pièce contrainte, « complètement contrainte », « libre en
  1 translation(s) et 1 rotation(s) », fixe ou référence du groupe ; les contraintes **redondantes** (qui ne retirent
  rien que les autres ne retirent déjà) sont signalées en bleu.
- **Glisser en respectant les contraintes** (onglet Assemblage > Glisser) : on saisit une pièce et on glisse ; elle ne
  bouge que selon ce qui lui reste libre (coulisse, rotation autour d'un axe), entraîne les pièces qui lui sont liées et
  s'arrête aux bornes ; les pièces liées seulement au bâti fixe ne bougent pas. Une étape d'annulation par glisser.
- Résolution : une contrainte que satisfait une simple translation ne fait plus tourner la pièce.
- Projet au format 13 (assemblage `.vlasm` en version 2) dès qu'une de ces contraintes est utilisée.

### Mise en plan par l'assistant IA
- 7 outils : `describe_drawing`, `drawing_view_points` (points d'accroche d'une vue), `create_drawing_sheet` (3 vues,
  format et échelle normalisés ou imposés, cartouche), `add_drawing_view` (vue standard alignée, coupe, détail,
  développé), `add_drawing_dimension` (cotes horizontales, verticales, alignées, Ø, R, angle, chanfrein, avec
  tolérances ±, écarts, ajustements, limites), `add_drawing_annotation` (texte, bulle, état de surface, tolérance
  géométrique, référence, soudure), `edit_drawing` (cartouche, format, échelle, déplacer, modifier, supprimer).
  Les points se désignent par leur numéro ou leurs coordonnées 3D ; une vue ajoutée se pose à une place libre (feuille
  pleine signalée) ; l'éditeur de plan s'ouvre sur le résultat ; un Ctrl+Z défait la demande.
- IA personnalisée : 38 outils déclarés.

### Tôlerie
- **Rabat sur une partie d'un côté** : retraits de début et de fin (colonnes « Retrait début » / « Retrait fin »).
- **Dégagements de pliage** au bout d'un rabat en retrait : entaille rectangulaire ou oblongue (fond rond) dans la
  plaque, largeur et profondeur automatiques (t, R + t) ou imposées.
- **Dégagements d'angle** là où deux rabats se rejoignent : trou rond ou carré centré sur le sommet (2 (R + t) par
  défaut) ; les rabats commencent au bord du dégagement.
- Dégagements retirés de la plaque avant le pliage : identiques dans la pièce 3D et dans le développé (DXF, mise en
  plan). Projet au format 13 dès qu'ils sont utilisés.

## beta 0.13.1 — 23 décembre 2026

### Publication macOS
- Les Mac Apple Silicon de GitHub sont saturés : le job macOS arm64 n'est jamais attribué puis est annulé, et les
  versions 0.12 et 0.13 sont sorties sans image disque macOS. Désormais l'image disque est faite même s'il manque une
  architecture : universelle si les deux sont là, sinon `VLCAD-…-macos-x86_64.dmg` (Mac Intel, et Apple Silicon par
  Rosetta 2) ou `…-macos-arm64.dmg`, avec un avertissement. L'assemblage se fait sur un Mac Intel (moins demandé).
- Mise à jour automatique sur Mac : l'image universelle d'abord, sinon celle de l'architecture du Mac, sinon l'image
  Intel sur Apple Silicon ; jamais une image arm64 sur un Mac Intel.

## beta 0.13 — 22 décembre 2026

### Tôlerie
- **Perçages et enlèvements dans le développé** : les trous (assistant de perçage) et les enlèvements faits après la
  tôle sont reportés sur le développé exporté, qu'ils soient dans la plaque ou dans la paroi d'un rabat (dépliés à
  leur place). Un perçage débouchant traverse toutes les zones qu'il croise ; un perçage ou un enlèvement borgne d'au
  moins l'épaisseur va dans la zone la plus proche de son esquisse. Les fonctions non reprises (trou oblique ou à
  cheval sur un pli, enlèvement moins profond que la tôle, congés…) sont nommées à l'export ; une découpe qui coupe la
  tôle en deux est signalée.
- **Rabat en cliquant une arête** : clic droit sur un bord de la plaque en 3D > « Rabat sur ce côté de la tôle… » : le
  dialogue de la tôle s'ouvre avec ce côté coché.
- **Rayon propre à un pli** (colonne « Rayon » ; « tôle » = celui de la tôle) ; avec R 0 et 180° : **ourlet écrasé**.
  Facteur K automatique calculé pli par pli.
- **Développé dans la mise en plan** (Vue > Développé) : contour à plat, perçages compris, lignes de pliage en trait
  mixte fin avec « HAUT 90° R2 », légende « DÉVELOPPÉ — ÉP. 2 », cotes associatives sur ses sommets, milieux et trous.
- Contour du développé calculé par opérations booléennes 2D : côtés alignés fusionnés (bord de plaque et flanc de
  rabat), plus de traits en double.

### Mise en plan
- **Tolérances géométriques ISO 1101** (Annotation > Tolérance géométrique) : cadre avec le symbole de la
  caractéristique (14 : forme, orientation, position, battement), Ø de zone cylindrique, modificateur Ⓜ / Ⓛ, jusqu'à
  trois références (pas de référence pour les tolérances de forme), ligne de repère fléchée.
- **Références spécifiées** (A, B… ; lettre suivante proposée) : lettre dans un carré reliée à un triangle noirci posé
  sur la surface.
- **Symboles de soudure ISO 2553** : soudure d'angle, en I, en V, en demi-V, côté flèche ou autre côté (ligne
  d'identification en tirets), cote et longueur, « tout autour », « sur chantier ».
- **Accroche au milieu des arêtes droites** (points carrés) pour les cotes et les annotations.
- **Nomenclature déplaçable** à la souris ; clic droit sur la feuille > « Remettre la nomenclature sur le cartouche ».
- Projet au format 12 dès qu'un de ces éléments est utilisé (sinon 11 ou moins, lisible par la bêta 0.12).

## beta 0.12 — 22 décembre 2026

### Tôlerie (Esquisse > Tôle, onglet Fonctions > Tôlerie)
- **Tôle à partir d'une esquisse** : le contour fermé (trous compris) devient une plaque d'épaisseur constante. Un
  dialogue montre le développé et numérote les côtés droits du contour : un clic sur un côté (ou sa case) y ajoute un
  rabat, avec son angle (1 à 180°, 180° = ourlet), sa longueur droite après le pli et son sens (vers le haut ou vers
  le bas). Épaisseur, rayon intérieur de pliage, facteur K (automatique selon la DIN 6935, ou imposé), épaisseur d'un
  côté ou de l'autre du plan d'esquisse. Le pli commence au bord de la plaque : la plaque garde les cotes de
  l'esquisse.
- **Développé** en direct dans le dialogue (dimensions, nombre de plis, facteur K utilisé, rabats qui se chevauchent
  à plat signalés) et **export DXF** (Fichier > Exporter le développé de tôle, ou clic droit sur la pièce) : contour à
  plat sur le calque 0, une ligne de pliage au milieu de chaque pli sur le calque PLIAGE (trait mixte) avec
  « HAUT 90° R2 » / « BAS 90° R2 ». Longueur à plat d'un pli : angle × (R + K × t).
- Fonction « Tôle » dans l'arbre : double-clic pour changer épaisseur, rayon, rabats ; « Modifier l'esquisse » pour
  changer le contour (les rabats suivent leurs côtés) ; épaisseur et rayon liables aux cotes nommées et réglables par
  l'assistant IA. Projet au format 11.

### Mise en plan : annotations
- **Cotes d'angle** (sommet, un point de chaque côté, puis l'arc : le côté où on le pose choisit l'angle ou son
  supplément) et **de chanfrein** (« 10 × 45° », « 2 × 30° »).
- **Tolérances** sur toutes les cotes (double-clic, ou clic droit > Texte et tolérance) : symétrique (« 100 ±0,1 »),
  écarts supérieur / inférieur superposés, ajustement (« Ø20 H7 », « 40 h9 »), cotes limites (« 100,1 / 99,95 »).
- **Bulles de repère** (le numéro de la ligne de la nomenclature, mis à jour), **symboles d'état de surface** ISO
  1302 (« Ra 1,6 », enlèvement de matière exigé ou non) et **texte libre** sur plusieurs lignes, déplaçables à la
  souris, modifiables par double-clic, Suppr pour effacer.

### Mise en plan : vues avancées
- **Vues projetées alignées** : un clic sur une vue, un autre à côté (au-dessus, en dessous, à gauche, à droite) :
  la vue projetée correspondante, gardée dans l'alignement de sa vue d'origine (rappel de projection). Les vues de la
  feuille de départ sont alignées ; clic droit > Rompre l'alignement, ou Aligner sur une autre vue.
- **Vues auxiliaires** : les deux extrémités d'une arête inclinée cliquées dans une vue donnent la vue
  perpendiculaire à cette arête (« VUE C », flèche et lettre sur la vue mère).
- **Coupes brisées** (trait de coupe à plusieurs marches à angle droit, cliqué point par point, double-clic ou Entrée
  pour finir) et **demi-coupes** (un clic au centre : moitié en coupe, moitié en vue extérieure, séparées par l'axe).
- Barre d'outils regroupée (Vue, Coupe, Cote, Annotation : chaque bouton garde le dernier outil choisi) ; une
  nouvelle vue se pose à la place la moins encombrée quand la feuille est pleine.

## beta 0.11 — 17 décembre 2026

### Mise en plan éditable (Fichier > Mise en plan, ruban Mise en plan)
- **Le plan devient un document**, enregistré dans le projet (.vlcad, ou l'assemblage principal .vlasm ; format 10) :
  une fenêtre de mise en plan avec ses feuilles en onglets, chaque feuille avec son format, son échelle, son cartouche
  et, au choix, la nomenclature. Une feuille neuve reçoit 3 vues (face, dessus, gauche, méthode européenne) des pièces
  sélectionnées dans l'arbre, sinon de toutes, au plus petit format où elles tiennent à 1:1.
- **Les vues suivent le modèle** : elles sont recalculées quand une pièce change (en arrière-plan, les vues déjà
  calculées restent en mémoire) ; glisser une vue la déplace ; double-clic : direction, cotation automatique, arêtes
  cachées.
- **Cotes manuelles** : horizontale, verticale, alignée (deux points), diamètre et rayon (un cercle), accrochées aux
  sommets et aux centres de cercles des pièces (le point le plus proche de l'observateur), placées d'un clic, déplacées
  à la souris, texte modifiable (« <> H7 », « 4 × <> »), Suppr pour effacer. **Associatives** : accrochées aux points
  3D des pièces, elles suivent la pièce quand elle change de taille ou bouge (point retrouvé à la même place relative
  dans la pièce) ; un point disparu (trou supprimé) laisse la cote « en l'air », signalée en rouge.
- **Vues de coupe** (ISO 128-40 / 128-50) : trait de coupe horizontal ou vertical cliqué dans une vue, matière côté
  observateur retirée, section hachurée à 45° (orientation et pas alternés d'une pièce à l'autre), trait de coupe
  mixte à extrémités fortes, flèches et lettres sur la vue mère, « COUPE A-A » sous la vue ; retournable.
- **Vues de détail** : cercle cliqué sur une vue (centre puis bord), agrandi 2:1 par défaut (au choix), cercle et
  lettre sur la vue mère, « DÉTAIL B (2:1) » ; les cotes d'un détail donnent la vraie valeur.
- Les nouvelles vues se posent sur une place libre de la feuille. Ctrl+Z commun avec la 3D. Export PDF (une page par
  feuille, chacune à son format) et DXF (feuilles côte à côte en vraie grandeur).

### Assemblages, finitions
- **Contraintes gardées pour un composant introuvable** : au lieu d'être écartées, elles restent en attente, sont
  réécrites à l'enregistrement et reviennent quand le composant est retrouvé (« Rechercher… » dans l'arbre).
- **Sous-ensembles vides** : clic droit dans l'arbre > « Nouveau sous-ensemble vide… » ; un sous-ensemble ne
  disparaît plus avec sa dernière pièce (glisser-déposer, sortir, supprimer) ; enregistré en .vlasm sans composant.
- **Plan 2D > Plusieurs feuilles** : une feuille par sous-ensemble (ses pièces, sa nomenclature, n° « -SE1 »…) entre
  le plan d'ensemble et les feuilles de pièces.

## beta 0.10 — 16 décembre 2026

### Assemblages, suite
- **Glisser-déposer dans l'arbre des pièces** : une pièce, une sélection ou un sous-ensemble glissé sur un
  sous-ensemble y est placé ; déposé sur une pièce, il rejoint le sous-ensemble de cette pièce ; déposé dans le vide,
  il remonte à la racine. Un sous-ensemble ne peut pas être placé dans lui-même. Un Ctrl+Z annule le déplacement.
- **Nomenclature par sous-ensemble** (Outils > Nomenclature, case « Par sous-ensemble », cochée d'office s'il y a des
  sous-ensembles) : nomenclature indentée comme SolidWorks, chaque sous-ensemble (en gras) suivi de son contenu,
  repères 1, 2, 2.1, 2.2…, quantités par exemplaire du sous-ensemble ; deux exemplaires identiques (« Roue (1) »,
  « Roue (2) ») font une ligne « Roue », quantité 2. Total des pièces multiplié en conséquence. L'export CSV et la
  copie gardent les repères hiérarchiques et indentent les désignations.
- **Un sous-ensemble utilisé deux fois = un seul .vlasm** : « Roue (1) » et « Roue (2) », mêmes pièces aux mêmes
  places relatives, enregistrées dans Roue.vlasm, placé deux fois par l'assemblage parent (nouvelle position
  `placement` d'un composant sous-ensemble). Un exemplaire modifié (pièce ajoutée, retirée, déplacée) part dans son
  propre fichier, « Roue (2).vlasm ».
- **Fichier > Pack and Go…** : copie l'assemblage ouvert et tous ses fichiers (pièces, sous-ensembles, pièces de
  bibliothèque hors du dossier, STEP) dans un dossier choisi, chemins relatifs, pour l'envoyer ou l'archiver. Aucun
  fichier existant n'est écrasé ; le document ouvert reste lié à ses fichiers d'origine ; un composant introuvable
  n'est pas copié mais sa référence est gardée (signalé).

### Plan sur plusieurs feuilles
- **Plan 2D > « Plusieurs feuilles »** : feuille 1 = plan d'ensemble (vue et nomenclature comme avant), puis une
  feuille par ligne de la nomenclature : 3 vues de la pièce (cotées si la mise en plan cotée est cochée), format et
  échelle automatiques, cartouche à son nom, n° de plan « machine-2 » (repère de la nomenclature), matériau et masse
  de la pièce, « Feuille 2/4 ».
- **PDF de plusieurs pages**, chacune à son format (plan d'ensemble en A2, plan de la vis en A4 2:1…).
- **DXF** : les feuilles côte à côte dans l'espace objet, en vraie grandeur.

## beta 0.9 — 15 décembre 2026

### Assemblage de fichiers (demande de Vincent : « les chemins dans l'ordi directement »)
- **Enregistrer sous > Assemblage de fichiers (.vlasm)** : une pièce = un fichier **.vlpart** (arbre de construction
  compris) avec son **.step** à côté, un sous-ensemble = un fichier **.vlasm**, l'assemblage principal = un .vlasm qui
  désigne ses pièces et sous-ensembles par leur chemin, comme SolidWorks. Les exemplaires d'une pièce (les deux vis)
  partagent un seul fichier.
- **Chemins** : relatif à l'assemblage, plus le chemin absolu. À l'ouverture : relatif, puis absolu, puis même nom
  dans le dossier de l'assemblage, puis « Rechercher… » (une seule question par fichier, tous ses exemplaires suivent).
  Un dossier de projet déplacé ou copié (clé USB, autre PC) s'ouvre tel quel ; une pièce de bibliothèque hors du
  dossier garde son chemin (« ../bibliotheque/Axe.vlpart »).
- **Fichier introuvable** : gardé dans l'assemblage et dans l'arbre (« Vis M6 (1) (introuvable) », en rouge), réécrit
  à l'identique à l'enregistrement, jamais perdu en silence ; clic droit > **Rechercher…** le remet à sa place.
- **Enregistrer (Ctrl+S)** ne réécrit que les fichiers modifiés (« 0 fichier(s) écrit(s), 7 inchangé(s) »). Pièce
  déplacée dans l'assemblage : seul le .vlasm change. Pièce modifiée depuis l'assemblage : son fichier est réécrit et
  ses autres exemplaires la reprennent, chacun à sa place ; un autre assemblage qui l'utilise la voit à l'ouverture.
  Deux exemplaires modifiés différemment : le second va dans « Cale (2).vlpart », signalé. Fichier modifié ailleurs
  depuis l'ouverture puis remplacé : signalé.
- **Fichier > Insérer une pièce ou un sous-ensemble…** : réutilise un .vlpart ou un .vlasm existant, lié à son fichier.
- **Ouvrir** accepte les .vlasm et .vlpart ; **Enregistrer sous > Pièce VLCAD (.vlpart)** pour une pièce seule. Les
  projets .vlcad restent tels quels (tout dans un fichier).
- Infobulle des pièces et sous-ensembles : leur fichier.

### Correction de la compilation Windows (bêta 0.7 et 0.8)
- L'installateur Windows des bêtas 0.7 et 0.8 n'a pas été publié : le test du PDF (`test_sheet`) demandait la
  plateforme Qt « offscreen », absente à côté des tests sous Windows ; Qt s'arrêtait sur une boîte de dialogue
  d'erreur et la compilation restait bloquée jusqu'à son annulation (5 h). Le plugin est maintenant copié à côté des
  tests, et tout test bloqué échoue au bout de 10 minutes (Windows, Linux, macOS) au lieu de bloquer la publication.

## beta 0.8 — 15 décembre 2026

### Arborescence d'assemblage (demande de Vincent)
- **Sous-ensembles** dans l'arbre des pièces, sur autant de niveaux que voulu : case à cocher = visibilité de toutes
  leurs pièces (case partielle si certaines sont masquées), F2 = renommer, clic droit = sélectionner ses pièces,
  isoler, regrouper, **dissoudre** (les pièces remontent d'un niveau).
- Clic droit sur une pièce (ou une sélection) > **Sous-ensemble** : **Regrouper en sous-ensemble…** (créé dans le
  sous-ensemble commun des pièces), **Placer dans** un sous-ensemble existant ou à la racine, **Sortir du
  sous-ensemble**. Tout s'annule par Ctrl+Z.
- **Import STEP** : l'arbre du fichier est gardé (avant : pièces mises à plat, noms des sous-ensembles perdus). Nom de
  l'exemplaire s'il en a un (« Vis-1 » de SolidWorks, « Part1.1 » de CATIA), sinon de la pièce-type ; deux
  exemplaires d'un même sous-ensemble numérotés « Roue (1) », « Roue (2) ».
- **Export STEP** : même arbre, mêmes noms ; les exemplaires d'une même pièce (géométrie partagée) deviennent un seul
  produit STEP placé plusieurs fois, comme dans SolidWorks (avant : une liste plate de pièces, chaque vis écrite
  à part). Une pièce de la racine est écrite à sa position comme une pièce simple.
- **Projet .vlcad** : sous-ensembles et pièce-type enregistrés (format 9 seulement s'il y a des sous-ensembles ; un
  fichier sans sous-ensemble reste lisible par les versions précédentes).
- Assistant IA : le sous-ensemble de chaque pièce figure dans la description du document.
- Correction : avec des plans de référence dans l'arbre, un clic sur une pièce dans la vue 3D, « Tout sélectionner »
  et la sélection des pièces collées visaient des éléments de l'arbre décalés.

## beta 0.7 — 14 décembre 2026

### Plan imprimable : cartouche et PDF
- **Plan 2D** : deux nouvelles destinations, « Enregistrer en PDF (plan à imprimer, à l'échelle) » et « Enregistrer en
  DXF et en PDF » (le PDF à côté du DXF, même nom).
- **Feuille ISO 5457** : formats A4 vertical ou horizontal, A3, A2, A1, A0 ; bord de la feuille, cadre à 20 mm à
  gauche et 10 mm ailleurs, repères de centrage.
- **Échelle normalisée ISO 5455** (5:1, 2:1, 1:1, 1:2, 1:5, 1:10, 1:20, 1:50, 1:100 ; 10:1 sur demande). En
  automatique : le plus petit format où le plan tient à l'échelle la plus grande, au moins 1:1 ; sinon la plus grande
  réduction qui tient sur A3, puis sur un format plus grand. Format et échelle peuvent être imposés.
- **Cartouche ISO 7200** (180 × 30 mm, coin bas droit) : titre, n° de plan, dessiné par, société, matériau (prérempli
  s'il est unique), échelle, format, masse (somme de la nomenclature si toutes les masses sont connues), date
  (AAAA-MM-JJ), feuille, symbole de projection européenne (ISO 5456-2). Titre et n° prérempli avec le nom du projet ;
  auteur et société mémorisés.
- Nomenclature posée au-dessus du cartouche (ISO 7573), à sa largeur papier.
- Les cotes gardent leur taille papier quelle que soit l'échelle : texte de 3,5 mm, flèches de 2,5 mm, rangées à
  10 mm puis 7 mm du dessin, une fois imprimé. Les valeurs restent les vraies cotes.
- **PDF vectoriel** à la taille exacte de la feuille, à imprimer à 100 % : contours 0,5 mm, cadre 0,7 mm, traits fins
  0,25 mm (cotes, axes en trait mixte, arêtes cachées en traits interrompus, filets), flèches pleines, police
  embarquée.
- **DXF** : la feuille et le cartouche entourent le plan en vraie grandeur (cadre agrandi de 1 / échelle), calques
  CADRE et CARTOUCHE. Option « Cadre et cartouche dans le DXF ».
- Dialogue de projection plus bas (cartouche sur deux colonnes) pour les écrans de 768 px.

### Assistant IA : révision 9 du protocole
- **Compléter** pendant une réponse : le bouton Envoyer devient « Compléter ». Le complément s'affiche en attente
  au-dessus de la saisie, puis dans la conversation à l'endroit où le modèle l'a lu, et la suite de la réponse
  s'affiche dessous. Un complément non lu (tour arrêté avant) est marqué.
- **Modifier un message envoyé** : lien « modifier » à côté de chaque message. Le texte revient dans la saisie
  (Échap annule) ; à l'envoi, le serveur efface ce message et toute la suite, et VLCAD les retire de l'affichage avant
  la nouvelle réponse.
- **File d'attente** du serveur partagé : « En attente : 2 demande(s) avant la vôtre… », « votre demande passe juste
  après celle en cours », « changement de modèle en cours sur le serveur… ».
- État de la connexion avec le nom de l'utilisateur (« Connecté (Luigi Laplace, modèle …) »).

## beta 0.6 — 14 décembre 2026

### Mise en plan cotée
- **Plan 2D (DXF)** : nouvelle option « Mise en plan cotée » (cochée par défaut, mémorisée). Le plan reçoit :
  - les **cotes d'encombrement**, chacune une seule fois : en 3 ou 6 vues, largeur au-dessus de la vue la plus haute
    de la colonne de la face, hauteur à droite de la vue la plus à droite de sa rangée, profondeur à gauche de la vue
    de dessus ; une vue seule ou chaque pièce côte à côte reçoit largeur et hauteur, du côté où il n'y a pas de
    pièce voisine ;
  - les **repères de perçage** regroupés : « 4 × M6 », « M8 × 1, prof. 9 », « 2 × Ø9, lamage Ø15 × 8 »,
    « Ø6,6, fraisure Ø13,44 × 90° », dans la première vue où les trous sont des cercles, de préférence côté
    entrée ; désignations tirées de l'historique (assistant de perçage, filetages), « Øx » sinon ; les copies d'une
    répétition gardent le libellé de leur perçage ;
  - les **cotes de position** des centres des trous, en parallèle depuis le bord gauche et le bord bas de la vue ;
  - les **axes** : croix sur les trous vus de bout, trait d'axe des trous vus de côté (lamage compris) ;
  - les **filetages selon ISO 6410** au lieu des hélices modélisées : vus de bout, trois quarts de cercle fin au
    fond du filet ; vus de côté, traits fins au fond du filet et trait fort de fin de filetage (vis), traits
    interrompus (taraudage) ; repère « M8 » d'un filetage extérieur. Les taraudages cosmétiques sont représentés
    de la même façon.
- Cotes ISO 129 : texte de 3,5 mm, flèches fermées à 15°, lignes d'attache à 1 mm du contour et dépassant de 2 mm,
  cotes courtes à flèches extérieures, cotes verticales lisibles de la droite ; virgule décimale si le système est
  en français ou en allemand. Calques COTES (vert), AXES (trait mixte, rouge), FILETAGE (bleu).
- DXF : textes tournés et centrés (codes 50 et 72), type de trait mixte CENTER.

### Filetages plus rapides
- Le sommet de l'outil (filetage) ou son fond (taraudage) est posé sur la surface cylindrique de la pièce : le
  booléen n'a plus à calculer les hélices d'intersection. Coupe d'un M24 × 1,5 sur 200 mm : 4,5 s au lieu de 7,4 s
  sur 2 cœurs. Les spires de l'outil sont construites en parallèle.
- Volume, masse et centre de gravité des pièces filetées calculés face par face sur tous les cœurs (4 fois plus
  vite) ; maillage d'affichage d'une pièce seule réparti sur les cœurs. Le reste du booléen d'OpenCASCADE est en
  partie séquentiel.

### Corrections
- **Taraudages modélisés de la bêta 0.5** : sous D1, l'outil rétrécissait le creux au lieu de l'élargir (signe
  inversé). Les flancs faisaient environ 51° au lieu de 60°, et le creux mesurait 0,64 P au lieu de 0,75 P à D1 :
  une vis modélisée de même désignation aurait interféré. Un projet enregistré par la bêta 0.5 est corrigé à
  l'ouverture : les pièces qui ont un taraudage modélisé sont recalculées, un message les nomme, et il reste à
  enregistrer le projet. Les filetages des arbres n'étaient pas touchés.
- Phase des filets fixée : une vis et un taraudage de même désignation, partis du même plan dans le même sens,
  s'emboîtent exactement (vérifié point par point).
- Les faces de maillage (STL, OBJ, 3MF) ne sont plus prises pour des surfaces gauches dans le calcul des volumes.

## beta 0.5 — 14 décembre 2026

### Filetages et taraudages modélisés
- **Fonctions > Filetage** (ou clic droit sur une face cylindrique > Modifier la face > Fileter cet arbre / Tarauder
  ce trou) : filet hélicoïdal réel, pas un repère cosmétique. Sur un arbre, filetage ; dans un trou déjà percé,
  taraudage.
- **Désignations** : ISO 262 (choix 1 et 2) de M1,6 à M30, pas gros et fins (M8 × 1,25 et M8 × 1, M10 × 1,5,
  × 1,25 et × 1, M12 × 1,75, × 1,5 et × 1,25…), plus M3 × 0,35, M4 × 0,5, M5 × 0,5 et M6 × 0,75 de l'ISO 261 ; ou
  diamètre et pas libres. La liste ne propose que ce qui convient au cylindre choisi : trou de Ø 6,8 → M8,
  Ø 7 → M8 × 1 ; arbre de Ø 8 → M8. Le filet doit garder au moins la moitié de sa hauteur (perçage entre D1 et
  d − 0,5 P, arbre entre d − 0,5 P et d) : un M7 dans un trou de M8 est refusé, avec la cote attendue.
- **Profil de base ISO 68-1** (60°, H = 0,866 P), sans tolérance : une vis et un taraudage de même désignation se
  touchent sur les flancs, sans jeu ni interférence. Taraudage : creux entre D1 et D ; filetage : creux entre d et
  d3 (ISO 724), fond plat à d3 au lieu du fond arrondi R = P/6. Le filet commence un pas avant l'entrée et s'arrête
  net à la longueur filetée ; « Sur toute la longueur » le fait sortir d'un trou débouchant. Départ à l'extrémité
  débouchante (ou libre), « Partir de l'autre extrémité » sinon ; **filet à gauche** possible.
- **Assistant de perçage** : un perçage taraudé peut être modélisé (case « Filet modélisé »), avec le choix du
  **pas normalisé** de la taille (le Ø de perçage suit : foret usuel pour le pas gros, d − P pour un pas fin) et le
  filet à gauche. Les répétitions de perçages taraudés modélisés fonctionnent.
- La fonction se modifie dans l'arbre (désignation, pas, longueur, sens du filet).
- Assistant IA : nouvel outil `create_thread` ; 31 outils déclarés à l'IA personnalisée.
- Projets : format 8 dès qu'un filet est modélisé (refusé par les versions précédentes, qui le perdraient), format
  inchangé sinon.

### Volumes et masses
- Le volume, la masse, l'aire et le centre de gravité d'une pièce à surfaces gauches (filets, B-splines) sont
  maintenant calculés par intégration adaptative : le calcul rapide d'OpenCASCADE se trompait de plusieurs % sur un
  filet (−3 % sur une tige M3 × 50). Propriétés, mesure, nomenclature, devis et interférences en profitent ; les
  pièces à faces planes, cylindriques, coniques, sphériques, toriques, de révolution ou d'extrusion gardent le calcul
  rapide, juste pour elles.

### Corrections
- La refonte des faces coplanaires après un booléen (confort) est sautée sur les pièces à surfaces gauches :
  OpenCASCADE 7.6 ne s'y arrêtait pas avec un taraudage débouchant.

## beta 0.4 — 14 décembre 2026

### Nomenclature
- **Outils > Nomenclature** (onglets Assemblage et Mise en plan) : une ligne par pièce, les pièces identiques
  regroupées avec leur quantité. Deux pièces sont identiques si elles ont la même géométrie (volume, aire et moments
  d'inertie principaux) et le même matériau, quelles que soient leur position et leur orientation.
- Colonnes : repère, désignation, quantité, matériau, masse unitaire et totale (kg), encombrement (boîte orientée
  minimale, côtés du plus grand au plus petit). Total des pièces et de la masse ; lignes sans matériau signalées.
  Options : regrouper ou non, compter ou non les pièces masquées ; double-clic sur une ligne pour sélectionner la
  pièce.
- **Export CSV** (UTF-8, lisible directement par Excel : séparateur « ; » et virgule décimale quand le système est
  réglé en français ou en allemand, « , » et point sinon) et **Copier** (collage dans un tableur).
- **Plan 2D (DXF)** : option « Nomenclature sous le plan » (cochée par défaut, mémorisée) : tableau repère,
  quantité, désignation, matériau, masse unitaire, texte de 3,5 mm, rangées de 7 mm, calque NOMENCLATURE, aligné sur
  le bord droit du plan et 10 mm sous lui ; comme ISO 7573 au-dessus d'un cartouche, en-tête en bas et repères vers
  le haut. Les accents sont écrits en codes Unicode (\U+00E9) compris par AutoCAD, ZWCAD et LibreCAD.
- Assistant IA : nouvel outil `bill_of_materials` (lecture seule) ; 30 outils déclarés à l'IA personnalisée.

### Interface
- Les onglets Accueil et Fonctions tiennent maintenant sur un écran de 1366 px de large dans les 5 langues :
  Enregistrer sous et les exports STEP / STL en icônes, Annuler / Rétablir, Axe, Point, Déplacer, Éclater et
  Supprimer en petits boutons (ils étaient coupés à droite).

## beta 0.3 — 13 décembre 2026

### Contraintes d'assemblage, deuxième niveau
- **Parallélisme** : deux faces planes, deux axes (faces cylindriques ou coniques), ou un axe parallèle à une face
  plane.
- **Angle** : angle entre les normales de deux faces planes, ou entre deux axes, de 0 à 180° (l'angle actuel est
  proposé ; modifiable par double-clic dans l'arbre).
- **Tangence** : cylindre posé sur une face plane (du côté extérieur de la face, ou de l'autre côté avec
  « Retourner »), ou deux cylindres tangents extérieurement (entraxe = somme des rayons) ou intérieurement
  (différence des rayons).
- **Recalage automatique** (onglet Assemblage, activé par défaut, mémorisé) : après la modification d'une pièce
  contrainte (cote, fonction, esquisse, cotes nommées, édition directe, assistant IA) ou son déplacement, les
  contraintes sont résolues à nouveau, dans la même étape d'annulation (un seul Ctrl+Z). Une pièce déplacée garde
  le déplacement permis par ses contraintes et revient sur les autres. Les faces de référence sont mises à jour
  après chaque recalage, pour être retrouvées aux modifications suivantes.
- Le solveur sort des positions de départ où les directions sont confondues ou opposées alors qu'un autre angle est
  visé (par exemple un angle de 90° entre deux faces parallèles au départ).

### Projets
- Format 7 si le projet utilise le parallélisme, l'angle ou la tangence (une bêta 0.2 le refuse et demande la mise à
  jour) ; sinon le format reste le même qu'en bêta 0.2.

## beta 0.2 — 9 décembre 2026

### Perçages normalisés
- **Esquisse > Perçage normalisé aux centres des cercles** (ruban Esquisse > Vers la 3D, et Fonctions > Perçage et
  arêtes) : esquisse sur la face à percer, un cercle par trou (son centre donne la position, cotable par rapport aux
  bords), puis « Perçage ». Hors esquisse, avec une face sélectionnée, la commande ouvre l'esquisse sur cette face.
- Quatre types, tailles M3 à M20 (M3, M4, M5, M6, M8, M10, M12, M14, M16, M20), valeurs normalisées proposées et
  toujours modifiables :
  - **trou simple** : passage ISO 273 série fine ou moyenne, ou Ø libre ;
  - **taraudé** : foret de taraudage usuel (≈ d − pas, ISO 2306 : M6 → Ø 5, M8 → Ø 6,8, M10 → Ø 8,5), borgne
    2·d avec longueur filetée 1,5·d ; le filetage n'est pas modélisé (indiqué dans le nom de la fonction) ;
  - **lamé pour vis CHC (ISO 4762)** : passage ISO 273, Ø de lamage DIN 974-1 rangée 1 (M6 → Ø 11, M8 → Ø 15,
    M10 → Ø 18), profondeur = hauteur de tête k max (= d) : tête affleurante ;
  - **fraisé pour vis FHC (ISO 10642)** : passage ISO 273, fraisure à 90° au Ø de tête théorique maximal
    (M6 → Ø 13,44, M8 → Ø 17,92, M10 → Ø 22,4) : tête affleurante.
- Débouchant (à travers tout) ou borgne (pointe de foret 118°, ou fond plat), sens de perçage inversable. Fonction
  « Perçage » dans l'arbre : double-clic pour changer le type ou les cotes, esquisse modifiable (ajouter, déplacer ou
  coter des cercles) ; diamètre et profondeur liables aux cotes nommées ; un perçage se répète (linéaire,
  circulaire, symétrie) comme une extrusion.

### Contraintes d'assemblage
- Nouvel onglet **Assemblage** (et Outils > Assemblage) : **Coïncidence** (deux faces planes plaquées), **Distance**
  (deux faces planes parallèles à une distance donnée), **Concentricité** (deux faces cylindriques ou coniques sur
  le même axe). Cliquer la face de la pièce qui reste en place, puis celle de la pièce à placer : la pièce se
  positionne aussitôt (translation et rotation), en bougeant le moins possible.
- **Pièce fixe** (onglet Assemblage, ou clic droit sur la pièce) : les contraintes ne la déplacent pas ; sans pièce
  fixe, la première pièce de chaque groupe reste en place.
- Groupe « Contraintes d'assemblage » dans l'arbre : état de chaque contrainte (satisfaite ; écart restant ; face
  introuvable après une modification de pièce), double-clic pour changer la distance ou retourner (faces alignées au
  lieu d'être en vis-à-vis), suppression, **Résoudre** pour replacer les pièces. Des contraintes incompatibles sont
  refusées avec leur nom et l'écart restant.
- Le déplacement d'une pièce avec historique est une fonction **Déplacement**, qui peut maintenant contenir une
  rotation (affichée dans l'arbre) ; tout s'annule avec Ctrl+Z. Une pièce déplacée à la main garde ses contraintes
  (leurs faces la suivent).
- Limites de ce premier niveau : pas encore de contrainte d'angle, de tangence ni de parallélisme ; les contraintes
  se résolvent quand on les crée, les modifie ou clique « Résoudre » (pas automatiquement après la modification
  d'une pièce).

### Assistant IA
- `describe_document` décrit les pièces fixes et les contraintes d'assemblage, avec leur état ; `move_part` garde
  les contraintes de la pièce déplacée. Toujours 29 outils déclarés à l'IA personnalisée.

### Projets
- Format 6 (perçages, contraintes d'assemblage, pièces fixes, déplacements avec rotation) : une bêta 0.1 refuse ces
  projets et demande la mise à jour. Les projets qui n'utilisent pas ces fonctions gardent leur format précédent.

### Interface
- Ruban Esquisse : Révolution, Balayage et Perçage en petits boutons et case de saisie un peu plus étroite :
  l'onglet tient maintenant sur un écran de 1366 px de large dans les 5 langues (le bouton Quitter était coupé).
  En allemand, « Extruder » s'affiche « Extrusion » dans le ruban, comme Rotation et Austragung.

## beta 0.1 — 8 décembre 2026

### Passage en bêta
- Après 36 versions alpha, VLCAD passe en **bêta** : esquisses contraintes, historique paramétrique, fonctions 3D
  (extrusion, révolution, balayage, congés, coque, répétitions, symétrie), cotes nommées, mise en plan, devis,
  analyse des surfaces et assistant IA forment un ensemble utilisable pour du vrai travail. Vérifiez toujours les
  cotes, plans et devis produits.
- Numérotation : bêta 0.1 = version 0.1.0 (étiquette `v0.1.0`) ; les fichiers publiés s'appellent
  `VLCAD-Setup-beta-0.1.exe`, `VLCAD-beta-0.1-x86_64.AppImage`… La fenêtre de mise à jour affiche « beta 0.1 »,
  et les versions alpha installées proposent bien cette mise à jour (0.1.0 est plus récent que 0.0.36).

### Interférences
- **Outils > Détection d'interférences** (Évaluer > Assemblage) : volume commun de chaque paire de pièces visibles,
  en mm³, du plus gros au plus petit. Volumes communs affichés en rouge, pièces en transparence ; un clic sur une
  ligne cadre la zone. Les pièces qui se touchent sans s'interpénétrer sont listées à part (contact normal) ; les
  pièces maillées (STL, OBJ…) sont signalées comme non vérifiables.
- Le résultat disparaît dès que les pièces changent (annuler, recalcul, déplacement) : « Recalculer » vérifie à
  nouveau.
- Assistant IA : outil `check_interferences` (lecture seule), 29 outils déclarés à l'IA personnalisée.

### Publication
- macOS : la fabrication de l'image disque (.dmg) réessaie jusqu'à 3 fois quand `hdiutil` échoue de façon
  passagère sur les machines de compilation.

## alpha 0.36 — 8 décembre 2026

### Symétrie d'esquisse
- **Contrainte « Symétrique »** (Esquisse > Contraintes, ruban) : sélectionner deux lignes, deux cercles ou deux arcs,
  puis la ligne d'axe en dernier. Lignes : extrémités appariées au plus près ; cercles : centres symétriques et rayons
  égaux ; arcs : extrémités symétriques (sens inversé) et rayons égaux. Une ligne ou un arc seul avec l'axe : ses
  extrémités deviennent symétriques. L'axe peut lui-même bouger avec l'esquisse.
- **Esquisse > Symétrie des entités sélectionnées** (ruban, groupe « Modifier ») : copie miroir des entités par
  rapport à la dernière ligne sélectionnée, **liée** à l'original (modifier l'original déplace la copie). Les points
  posés sur l'axe y restent ; les entités sur l'axe ne sont pas copiées ; les polylignes sont copiées sans lien.
  Dessiner une moitié puis la symétriser donne un profil fermé.
- **Géométrie de construction** (Esquisse > Géométrie de construction, ruban) : lignes, cercles et arcs en trait mixte,
  hors des profils et des chemins de balayage ; ils servent d'axe ou de repère. L'axe d'une symétrie le devient
  automatiquement.
- **Révolution** : sans sélection, la seule ligne de construction de l'esquisse sert d'axe ; un demi-profil ouvert dont
  les deux extrémités sont sur l'axe est refermé le long de l'axe (comme SolidWorks).
- **Changement** : les entités du calque DXF « AXE » sont désormais de la géométrie de construction ; elles ne font plus
  partie des profils (avant, seuls les chemins de balayage les ignoraient).

### Analyse des surfaces
- **Zébrures** (Évaluer > Surfaces, ou Vue > Analyse des surfaces) : reflets de bandes sur les faces, calculés par la
  carte graphique. Bandes continues d'une face à l'autre : raccord tangent ; bandes cassées : arête vive. La vue en
  coupe est respectée.
- **Carte de courbure** : couleur selon le plus petit rayon local, du bleu (plat, R ≥ 1000 mm) au rouge (R ≤ 1 mm),
  échelle logarithmique en bas à droite. Les faces maillées (STL, OBJ…) restent grises (courbure inconnue). Suit la
  vue éclatée et la vue en coupe ; la sélection et les mesures restent sur la pièce.

### Projets
- La contrainte « Symétrique » est enregistrée avec son axe. Une alpha 0.35 ouvre ces projets en ignorant cette
  contrainte (géométrie intacte) ; le format ne change pas.

## alpha 0.35 — 8 décembre 2026

### Balayage
- **Esquisse > Balayage** (ou ruban, groupe « Vers la 3D ») : un profil fermé suit un chemin, en **deux esquisses**.
  1. Dessiner le **chemin** : lignes et arcs bout à bout (ouvert ou fermé), ou un cercle ; puis « Balayage ».
  2. VLCAD ouvre une esquisse **perpendiculaire au début du chemin** (origine = premier point) : dessiner le profil
     fermé (un contour intérieur fait un tube creux), puis « Balayage » ; nouvelle pièce, ajout ou enlèvement.
- Tubes cintrés, mains courantes, joints, rainures circulaires (« Enlèvement balayé »). Les angles vifs du chemin
  donnent un raccord en onglet.
- Refus clairs : chemin en plusieurs morceaux, profil plus large que le plus petit arc du chemin (le rayon est
  indiqué), profil ouvert. Quitter l'esquisse abandonne le balayage en cours.
- Dans l'arbre, la fonction porte deux sous-éléments **Profil** et **Chemin** : double-clic (ou clic droit
  > Modifier le profil / le chemin) pour les retoucher ; la pièce est recalculée. Répétitions et symétries
  reproduisent aussi un balayage.

### Cotes nommées
- **Outils > Cotes nommées** (ruban, groupe « Paramètres ») : tableau Nom / Expression / Valeur / Utilisée par.
  Une cote peut en citer d'autres (« largeur = épaisseur * 12 ») ; valeur calculée en direct, boucle ou nom
  inconnu signalés (OK grisé).
- **Taper un nom dans une case de valeur** (« épaisseur * 2 ») : boîte, cylindre, distance d'extrusion, angle de
  révolution, congé, chanfrein, déplacement, coque, pas, nombre et angle des répétitions. La fonction reste liée
  (« = épaisseur * 2 » dans l'arbre, infobulle sur la case) ; taper un nombre retire le lien.
- **Clic droit sur une fonction > Lier aux cotes nommées** : relie aussi les cotes de ses esquisses (profil et
  chemin d'un balayage compris).
- Changer une cote recalcule toutes les pièces liées en une fois ; si une pièce échoue, rien ne change et la raison
  est donnée. Ctrl+Z annule cotes et pièces ensemble.

### Assistant IA
- 2 outils : `create_sweep` (chemin dans un plan, profil perpendiculaire au départ) et `set_named_dimensions` ;
  `edit_feature` accepte une valeur texte qui cite des cotes nommées et lie le paramètre. `describe_document`
  liste les cotes nommées et les liens.
- IA personnalisée : 28 outils déclarés au serveur.

### Projets
- Format 5 quand le projet contient un balayage, des cotes nommées ou des paramètres liés : les versions
  précédentes refusent ce fichier avec un message clair. Les autres projets restent au format précédent.

## alpha 0.34 — 8 décembre 2026

### Coque
- **Fonctions > Coque** (ou menu Outils) : clic sur les faces à retirer (ouvertures), surlignées en orange ; épaisseur
  des parois (la dernière est reprise) ; matière vers l'intérieur (cotes extérieures conservées) ou vers l'extérieur
  (cotes intérieures conservées). Sans face retirée : pièce creuse fermée.
- Fonction de l'arbre : double-clic pour changer l'épaisseur ou les faces (la pièce d'avant la coque est affichée le
  temps du choix). Les faces retirées sont retrouvées quand la pièce change en amont (boîte élargie…).
- Pièce importée sans historique : la coque s'applique directement (Ctrl+Z pour annuler).
- Limite connue : ouvrir le dessus d'une plaque qui porte un bossage échoue (OpenCASCADE) ; le message conseille
  d'ouvrir le dessous ou de faire la coque avant les bossages.

### Répétitions linéaire et circulaire
- Répètent des **fonctions** de l'arbre, comme SolidWorks : extrusion, enlèvement (trou), révolution, boîte, cylindre,
  ou une autre répétition ou symétrie. La fonction sélectionnée dans l'arbre est cochée d'avance.
- **Linéaire** : direction (axe X, Y, Z, axe de référence, ou arête cliquée dans la vue), pas, nombre (original
  compris), « Inverser » ; **deuxième direction** facultative (grille de trous).
- **Circulaire** : axe (axe de l'origine, axe de référence, arête droite ou circulaire, face cylindrique), nombre,
  angle réparti (360° : tour complet) ou angle entre deux copies.
- **Aperçu en direct** dans la vue pendant les réglages ; avertissement quand des copies tombent hors de la pièce
  (sens à inverser, pas trop grand) ou forment des corps séparés.
- Modifier l'original (diamètre du trou, profondeur…) met toutes les copies à jour. Supprimer l'original retire la
  fonction des répétitions ; une répétition qui ne reproduit plus rien est supprimée aussi, après confirmation.

### Symétrie
- **Des fonctions** choisies, ou **de toute la pièce** : dessiner une moitié puis la symétriser (une seule pièce si
  les deux moitiés se touchent).
- Plan : Face, Dessus, Droite, plan de référence, ou plan / face plane cliqué dans la vue. Aperçu en direct.
- Pièce importée : la symétrie de toute la pièce s'applique directement.

### Assistant IA
- 4 outils : `shell`, `linear_pattern`, `circular_pattern`, `mirror` (fonctions désignées par leur numéro
  d'historique) ; `edit_feature` change aussi l'épaisseur d'une coque, le pas, le nombre et l'angle d'une
  répétition. Une répétition dont toutes les copies tombent hors de la pièce est refusée (l'IA corrige le sens).
- IA personnalisée : 26 outils déclarés au serveur.

### Projets
- Format 4 quand une pièce utilise une coque, une répétition ou une symétrie : les versions précédentes de VLCAD
  refusent ce fichier avec un message clair. Les autres projets restent au format précédent.
- Chaque fonction reçoit un identifiant stable (projets anciens : attribué à l'ouverture).

## alpha 0.33 — 7 décembre 2026

### VLCAD devient un logiciel libre
- Licence **GNU GPL version 3 ou ultérieure** (texte officiel dans `LICENSE`), à la place de « tous droits
  réservés » : chacun peut utiliser, étudier, modifier et partager VLCAD, y compris le forker, à condition que les
  versions dérivées restent libres.
- **Luigi Laplace et Vincent Belloy** co-titulaires des droits (`NOTICE.md`, `AUTHORS.md`, fenêtre À propos).
- Nom et logo « VLCAD » réservés : un fork porte un autre nom.
- Contributions selon un **accord de contribution** (`docs/CLA.md`, français et anglais) : le contributeur garde
  ses droits, les titulaires peuvent aussi proposer VLCAD sous d'autres conditions, chaque contribution reste
  disponible sous GPL.
- Appel à contribuer et à forker dans les README, guide `CONTRIBUTING.md` / `CONTRIBUTING.fr.md` (compilation,
  traductions, règles), modèles de tickets GitHub (bogue, fonction, traduction) et de demande de fusion.
- `THIRD_PARTY.md` : OpenSSL ajouté (connexions https sur macOS et Linux).

### VLCAD en 5 langues
- Interface en **français, anglais, allemand, espagnol et italien** : menus, ruban, dialogues, messages, infobulles,
  messages d'erreur de la géométrie, devis (PDF et CSV), noms des matériaux, boutons standard (OK, Annuler…).
- **Windows** : la langue se choisit au début de la première installation (langue de Windows proposée) ;
  l'installateur lui-même est traduit. Les mises à jour gardent la langue, sans question.
- **Linux et macOS** : langue du système (anglais si elle n'est pas proposée).
- **Aide > Langue** : changer de langue à tout moment ; VLCAD propose de redémarrer (le projet ouvert est rouvert,
  avec proposition d'enregistrer s'il a été modifié).
- Les nouveautés affichées par la mise à jour automatique sont en français ou en anglais selon la langue.
- Les noms enregistrés dans les projets ne changent pas : un projet fait en français s'ouvre dans toutes les langues
  (les matériaux s'affichent traduits).

### GitHub en anglais et en français
- `README.md` en anglais, `README.fr.md` en français, lien de l'un à l'autre en tête de page.
- Notes de version bilingues (`CHANGELOG.en.md` pour la partie anglaise).

### Pour les traducteurs
- Textes écrits en français dans les sources, catalogues `src/resources/i18n/<langue>.json`.
- `tools/i18n/i18n.py check` : texte manquant, espace réservé %1… ou balise différents, raccourci « & » perdu ;
  lancé par CTest. `tools/i18n/i18n.py missing <langue>` : ce qui reste à traduire.

### Corrections
- IA personnalisée : une fermeture demandée par le serveur (jeton révoqué, version de protocole incompatible, arrêt
  normal) est reconnue même si la connexion est coupée juste après : le code de fermeture prime sur l'erreur
  réseau, et les données déjà reçues sont lues avant de conclure à une coupure.
- IA personnalisée : la détection de connexion perdue utilise une horloge monotone (un changement de l'heure
  système ne coupe plus la connexion à tort).
- Compilation Windows (GitHub) : la trace complète d'un test en échec est enregistrée puis affichée dans le
  journal. Le faux serveur du test de l'IA personnalisée ferme désormais comme un vrai serveur (il attend la
  réponse de VLCAD) : il coupait trop tôt, ce qui faisait échouer le test sous Windows et macOS ; marges de temps
  élargies pour les machines lentes.

## alpha 0.32 — 7 décembre 2026

### Mesure
- **Distance entre 2 points** (menu Sélection, ruban Évaluer, Maj+M) : cliquez le point A puis le point B.
  - Accroche aux sommets proches (sinon le point cliqué sur la face ou l'arête).
  - Résultat en mm et en cm, avec ΔX, ΔY, ΔZ et les coordonnées des deux points ; cote dans la vue.
  - Clic dans le vide : recommencer ; un 3e clic commence une nouvelle mesure.

### Calculs dans les cases de valeur
- Toutes les cases de valeur acceptent un calcul : « 200 mm - 50 mm » puis Entrée donne 150 mm.
  - Opérations + − × ÷ (ou * /), parenthèses, virgule ou point décimal.
  - Unités mm, cm et m dans les cases de longueur, ° dans les cases d'angle.
  - Entrée sur un calcul affiche le résultat sans fermer le dialogue ; Entrée de nouveau pour valider.
  - Calcul faux ou hors limites : explication en infobulle, la valeur n'est pas modifiée.

### Congés et chanfreins sur plusieurs arêtes
- **Ctrl+clic** près d'une arête l'ajoute (ou la retire) d'une sélection d'arêtes, surlignée en orange. La barre
  d'outils au clic propose alors « Congé / Chanfrein sur les N arêtes » ; Congé et Chanfrein du ruban les reprennent
  aussi. Clic simple ou Échap : abandonner.
- La **dernière valeur** appliquée (rayon de congé, distance de chanfrein) est proposée la fois suivante : il ne
  reste qu'à cliquer OK.

### Déplacement de pièce par valeur
- Pendant le déplacement à la souris, un petit panneau permet de taper ΔX, ΔY, ΔZ (calculs acceptés) puis
  Appliquer : la pièce se déplace et le mode continue (flèches et accroches toujours disponibles). Bouton
  « Distance / contact… » pour le déplacement selon un axe ou jusqu'au contact.
- « Déplacer d'une distance… » ajouté à la barre d'outils au clic.

### Barre d'outils au clic
- Elle n'apparaissait pas quand la souris bougeait de quelques pixels pendant le clic (écran à 150 ou 200 %).
  La tolérance suit maintenant le réglage du système (8 px au moins, à l'échelle de l'écran).

### Corrections de la publication
- macOS : le module TLS de Qt n'était pas copié dans l'application ; les assistants IA ne pouvaient pas se
  connecter en https. Il est maintenant copié d'office et vérifié.
- Client WebSocket : fermeture plus sûre quand le serveur coupe la connexion au même moment (Windows).

### IA personnalisée : révisions 4 et 5 du protocole
- **Historique complet** : une conversation reprise (Historique…) affiche aussi les questions de l'utilisateur
  (événement `user.message`), pas seulement les réponses de l'assistant.
- En direct, la question n'apparaît qu'une fois : VLCAD reconnaît son propre tour par son `turn_id` ou par le
  `request_id` de sa demande. Une question envoyée depuis un autre appareil ou l'interface web s'affiche.
- Capture de la vue envoyée avec le numéro de conversation : le serveur la montre au modèle (vision). Le résumé du
  document (`context.summary`) est transmis au modèle par le serveur.
- Message de reprise d'une conversation simplifié.

## alpha 0.31 — 5 décembre 2026

### IA personnalisée (votre serveur d'IA)
- Nouveau fournisseur **IA personnalisée** dans Réglages de l'assistant IA. Il implémente le protocole « VLCAD ↔ IA
  locale personnalisée » v1, révision 3 (détail : `docs/IA_PERSONNALISEE.md`).
- **Connexion :**
  - adresse du serveur, identifiant et mot de passe, **Se connecter** ;
  - le serveur délivre un jeton propre au poste, rangé dans le coffre du système ; le mot de passe n'est jamais
    conservé ;
  - **Tester la connexion** et **Se déconnecter** ;
  - http:// refusé vers une adresse publique ; bandeau « Connexion non chiffrée (réseau local) » en http local ;
  - certificat TLS toujours vérifié.
- **Panneau :**
  - état permanent : Connecté / Reconnexion… (tentative n) / Hors ligne / Session expirée ;
  - réponse affichée au fil de l'eau puis remplacée par le texte final en Markdown ;
  - réflexion du modèle (« Réflexion… (n tokens) ») et activité (outil en cours) ;
  - **Arrêter**, **Joindre…** (fichier envoyé au serveur), **Historique…** (conversations du serveur) ;
  - fichiers produits par l'assistant : **Enregistrer sous…** et **Importer dans le document** (STEP, STL, OBJ,
    3MF), SHA-256 vérifié.
- **22 outils déclarés à chaque connexion :** les 17 de l'assistant, plus :
  - `vlcad_notice` (mode d'emploi) ;
  - `get_selection` ;
  - `capture_view` (image PNG de la vue, envoyée au serveur) ;
  - `import_file` ;
  - `export_file` (STEP / STL vers le serveur, avec votre accord dans le panneau : Autoriser, Refuser,
    Toujours autoriser).
- **Contexte :** chaque demande emporte l'état du document (nom sans chemin, pièces, boîte, sélection, résumé
  lisible), 8 Kio au plus.
- **Un seul Ctrl+Z** annule tout ce que l'assistant a fait pendant un tour.
- **Robustesse :**
  - ping régulier ; reconnexion automatique (1 → 30 s) avec reprise sans perte ni doublon ;
  - un outil rejoué n'est jamais réexécuté ;
  - jeton révoqué : écran de connexion « Session expirée », sans boucle de reconnexion ;
  - fermeture propre à la sortie de VLCAD.
- **Journal de l'assistant** facultatif (diagnostic), sans jeton ni contenu des fichiers.
- Client WebSocket intégré : aucune bibliothèque de plus à installer.

### Assistant IA (tous fournisseurs)
- Un ajout ou un enlèvement **sans effet** (volume inchangé, le plus souvent extrudé du mauvais côté) est refusé,
  avec le conseil d'inverser le sens. L'IA corrige au lieu d'annoncer un trou qui n'existe pas.

### Installation
- L'auto-test des paquets vérifie le module TLS (https), indispensable aux assistants. Le module est copié
  d'office dans l'AppImage et dans l'installateur Windows.

## alpha 0.30 — 4 décembre 2026

### Axes et points de référence
- Nouveaux boutons **Axe** et **Point** (onglet Fonctions, groupe Référence ; aussi Créer > Axe de référence / Point de
  référence). Ils se rangent avec les plans dans le groupe **Géométrie de référence** de l'arbre (masquer, renommer,
  supprimer, Ctrl+Z).
- **Axe** : d'une arête droite, d'un cercle ou d'un arc (son axe), d'une face cylindrique ou conique (son axe) ; par
  2 points (sommets, points de référence) ; à l'intersection de 2 plans ou faces planes.
- **Point** : sur un sommet ou au point cliqué ; centre d'un cercle ou d'un arc, milieu d'une arête ; centre d'une
  face ; par coordonnées. Clic droit : copier les coordonnées.
- Un axe de référence sert d'arête droite : **plan incliné autour d'un axe**, **plan perpendiculaire à un axe par un
  point** (nouveau), axe d'un plan normal à une arête. Clic droit sur un axe : plan perpendiculaire par son origine,
  regarder le long de l'axe.

### Extrusion jusqu'à une surface courbe
- La fin « Jusqu'à un plan ou une face » propose aussi les **faces courbes** des pièces (cylindre, cône, sphère,
  tore, surface libre), les plus grandes d'abord. La face est **prolongée** si le profil la dépasse ; si elle n'est
  jamais atteinte, l'erreur conseille « Sens inverse ». Pas de décalage pour une face courbe (le champ se masque).
- Projets : format 3 seulement si une extrusion va jusqu'à une face courbe (la face est enregistrée) ; sinon le
  format reste 1 ou 2, lisible par les versions précédentes.

### Assistant IA
- 2 outils de plus (17) : `create_reference_axis`, `create_reference_point` ; plan de référence perpendiculaire à un
  axe ; fin d'extrusion `up_to_face` (pièce et numéro de face, courbe comprise). Axes et points figurent dans l'état
  du document envoyé à chaque demande.

## alpha 0.29 — 4 décembre 2026

### Assistant IA
- Nouveau panneau **Assistant IA** (Outils > Assistant IA, Ctrl+Maj+I, ou onglet Fonctions > IA) : on décrit la pièce
  ou la modification en français (« platine 120 × 80 × 8, 4 trous Ø 6,5 à 10 mm des bords, congés R5 ») et l'IA la
  construit dans VLCAD.
- Trois fournisseurs (Outils > Réglages de l'assistant IA) :
  - **Claude** (API Anthropic) et **ChatGPT** (API OpenAI) : **clé API** à créer sur la console du fournisseur,
    facturée à l'usage (un abonnement Claude.ai ou ChatGPT ne suffit pas) ;
  - **Ollama** (serveur local ou du réseau) : adresse IP et port (11434 par défaut) ; jeton ou identifiant / mot de passe
    facultatifs pour un serveur derrière un proxy ; taille du contexte réglable.
  - Bouton **Lister les modèles** (interroge le fournisseur) ; modèle libre.
- **Clés et mots de passe** rangés dans le Gestionnaire d'identification Windows ou le Trousseau macOS ; sous Linux
  dans un fichier réservé au compte (droits 600, non chiffré). Jamais dans les projets.
- L'IA « voit » le document sans image : à chaque demande, l'état des pièces (boîte englobante, volume, matériau,
  historique numéroté, plans de référence) ; sur demande, les faces (plane avec normale, cylindrique trou / arbre
  avec Ø et axe…) et les arêtes (droites, cercles, arcs avec coordonnées) numérotées.
- 15 outils : décrire, repère d'un plan, extrusion (rectangle, cercle, polygone, polygone régulier, oblong ; toutes
  les conditions de fin), révolution, congé, chanfrein, plan de référence (décalé, incliné, 3 points, milieu,
  perpendiculaire), modification d'une fonction de l'historique, matériau, liste des matériaux, renommer / masquer /
  supprimer, déplacer, mesurer, masse et centre de gravité.
- **Notice complète** envoyée une fois par conversation (repères, méthode de travail) ; avec Claude, notice et outils
  sont mis en cache (relus à prix réduit). Tokens lus / écrits affichés dans le panneau.
- **Un seul Ctrl+Z** annule tout ce que l'IA a fait pendant une demande. Option **« Proposer un plan avant de
  construire »** : l'IA peut lire le modèle mais ne construit qu'après le bouton « Construire ce plan ». Bouton
  Arrêter ; garde-fou de 40 étapes par demande (réglable).

## alpha 0.28 — 4 décembre 2026

### Plan incliné sans pièce
- Nouveau bouton **Incliné** (onglet Fonctions, groupe Référence ; aussi Créer > Plan de référence) : le plan Dessus,
  Face, Droite ou un plan de référence **tourne d'un angle autour d'un axe X, Y ou Z de l'origine** (ou de l'axe X / Y
  d'un plan de référence), avec aperçu. Aucun clic dans la vue : fonctionne sur un document vide comme avec des
  pièces. Ensuite, double-clic sur le plan dans l'arbre, esquisse, extrusion : la pièce est inclinée.
- Clic droit sur un plan de référence > **Plan incliné depuis ce plan…**.
- L'ancienne commande (autour d'une arête droite d'une pièce) reste disponible : « Plan incliné autour d'une arête
  de pièce… ».
- Document sans pièce : la vue se cadre sur l'aperçu et sur le plan créé (il était minuscule).

## alpha 0.27 — 4 décembre 2026

Quatrième lot de la réunion du 3/12 : géométrie de référence et conditions de fin d'extrusion, comme SolidWorks.

### Plans de référence
- Nouveau bouton **Plan** (onglet Fonctions, groupe Référence ; aussi Créer > Plan de référence) : on désigne les
  éléments dans la vue, un aperçu ambré montre le plan pendant le réglage.
  - **Décalé** d'un plan (Face, Dessus, Droite, plan de référence) ou d'une face plane, d'une distance, des deux côtés ;
  - **par 3 points** (sommets, ou points cliqués sur des arêtes ou des faces) ;
  - **plan milieu** de deux plans ou faces : à mi-distance s'ils sont parallèles, bissecteur s'ils sont sécants
    (faîte d'un toit) ;
  - **perpendiculaire à une arête**, au point cliqué ou au début, au milieu, à la fin (position en % de la longueur) ;
  - **incliné** d'un angle autour d'une arête droite parallèle au plan de départ.
- Raccourcis : clic droit (ou barre d'outils au clic) sur une face plane > **Plan de référence décalé de cette face** ;
  sur une arête > **Plan perpendiculaire à cette arête**.
- Les plans apparaissent en tête de l'arbre (**Plans de référence**) avec leur nom dans la vue. Double-clic : **esquisse
  sur ce plan**. Clic droit : esquisse, plan décalé, **vue en coupe sur ce plan**, regarder le plan de face,
  masquer / afficher, renommer, supprimer (touche Suppr). Case à cocher : visibilité.
- « Nouvelle esquisse » accepte aussi un clic sur un plan de référence. Les plans sont enregistrés dans le projet
  et suivent Annuler / Rétablir.
- Comme les esquisses, un plan est enregistré en position absolue : il ne suit pas la face qui a servi à le construire.

### Conditions de fin d'extrusion
- Le dialogue d'extrusion (création et modification) propose, pour la **direction 1** : **borgne** (distance),
  **à travers tout** (enlèvement), **plan milieu** (moitié de chaque côté du plan d'esquisse), **jusqu'à un plan ou
  une face plane** avec un **décalage** facultatif avant ce plan ; et une **direction 2** facultative (borgne, à travers
  tout, jusqu'à un plan), de l'autre côté du plan d'esquisse.
- Plans proposés pour « jusqu'à » : plans de référence, plans Dessus / Face / Droite et faces planes de la pièce visée
  (une entrée par plan), avec leur distance le long de la normale de l'esquisse ; un plan incliné est accepté (la pièce
  est coupée selon ce plan). Les plans jamais atteints (perpendiculaires) ne sont pas proposés.
- Erreur claire si le plan visé est derrière l'esquisse (« cochez Sens inverse »), parallèle à l'extrusion, ou si le
  décalage dépasse la distance ; le dialogue revient avec les valeurs saisies.
- Format du projet : version 2 seulement si ces options sont utilisées ; sinon le projet reste lisible par les
  versions précédentes.

## alpha 0.26 — 4 décembre 2026

Troisième lot de la réunion du 3/12 avec Vincent : sélection et mesure « à la SolidWorks ».

### Barre d'outils au clic
- **Clic sur une face** (sélection de pièces ou de faces) : une petite barre d'icônes apparaît à côté du curseur
  avec les fonctions possibles pour cette face — nouvelle esquisse, regarder la face, changer la longueur, diamètre
  du trou, congé / chanfrein de ses arêtes, vue en coupe, mesurer — puis matériau et déplacement de la pièce. Elle
  **s'efface quand la souris s'éloigne** (transparence progressive), ou au clic suivant, au changement de mode.
  Désactivable : Vue > Barre d'outils au clic sur une face.
- **Clic près d'une arête** (à moins de ~8 pixels) : la barre commence par les fonctions de l'arête — **congé**,
  **chanfrein** (arête présélectionnée) et mesure.
- **Clic droit près d'une arête** : menu « Arête : Arête droite — 245,000 mm » avec congé, chanfrein et mesure
  de cette arête, avant les fonctions de la face.

### Mesure au survol
- En **mode Mesure**, une infobulle donne en direct la mesure de l'élément survolé : longueur d'arête, diamètre et
  rayon, aire de face, **courbure et rayon de courbure** au point survolé sur les surfaces gauches. Désactivable :
  Vue > Mesure au survol.

### Commandes grisées
- Les commandes qui ne s'appliquent pas sont **grisées** : exports, vue en coupe, propriétés de section et masse
  sans pièce ; supprimer, copier, matériau, déplacer, congé, chanfrein, éclater en corps sans pièce sélectionnée ;
  coller sans rien de copié.

## alpha 0.25 — 3 décembre 2026

### Corrections
- **Vue 3D dessinée dans un petit carré en bas à gauche au lancement** (zone noire autour) tant que la fenêtre
  n'était pas redimensionnée, sous Windows (signalé sur 2 PC), depuis l'alpha 0.21. Cause : le fond et le style
  mémorisés étaient appliqués pendant l'écran d'accueil, ce qui créait la vue 3D avant l'affichage de la fenêtre,
  à une taille provisoire jamais mise à jour. Les réglages sont maintenant appliqués quand la vue est créée, à
  l'affichage ; en plus, la vue vérifie à chaque dessin que sa taille correspond à celle de la fenêtre. Reproduit
  puis vérifié corrigé sous Linux avec l'écran d'accueil (document vide et fichier ouvert au lancement).
- Le **style d'affichage mémorisé** (ombré sans arêtes, filaire…) n'était pas réappliqué au démarrage : corrigé par
  la même occasion.

### Dossiers mémorisés
- VLCAD retient le **dernier dossier où l'on a ouvert ou importé** un fichier (ouvrir, import DXF / SVG, profil DXF,
  logo du devis) et, séparément, le **dernier dossier d'enregistrement ou d'export** (projet, STEP, STL, DXF, plan 2D,
  image, devis PDF / CSV), d'une session à l'autre. Premier lancement : le dossier Documents.

## alpha 0.24 — 3 décembre 2026

Deuxième lot de la réunion du 3/12 avec Vincent (voir `docs/REUNION_2026-12-03.md`).

### Matériaux de l'industrie et masse
- **Bibliothèque de 72 matériaux** en 11 familles, avec leur **désignation normalisée** et leur masse volumique :
  aciers (S235JR, S355J2, C45, 42CrMo4, 16MnCr5, 100Cr6, 11SMnPb30, DC01, DX51D+Z), inox (304, 304L, 316L, 303,
  430, 420, 17-4 PH), fontes (EN-GJL-250, EN-GJS-400-15), aluminiums (1050A, 2017A, 2024, 5083, 5754, 6060, 6061,
  6082, 7075, AlSi10Mg), cuivreux (Cu-ETP, CuZn39Pb3, CuZn37, CuSn8, CuSn12-C, CuAl10Fe5Ni5, CuBe2), titane (grades 2
  et 5), Zamak 5, magnésium AZ91D, plastiques techniques (POM-C / H, PA6, PA66, PA6 GF30, PEHD, PE-UHMW, PP, PVC,
  PMMA, PC, ABS, PTFE, PEEK, PET), impression 3D (PLA, PETG, ABS, ASA, TPU, PA12-CF, PA12 SLS / MJF, résine), bois
  (hêtre, chêne, contreplaqué, MDF), élastomères (NBR, EPDM, silicone).
- **Clic droit > Matériau…** (ou Évaluer > Matériau) : recherche par nom ou désignation (« 316 », « 1.0038 »,
  « CW614N »…, Entrée valide le premier résultat), familles, aperçu de la **masse de la pièce** ; option « appliquer
  aux objets identiques » ; « Aucun matériau ».
- **Aspect du matériau** dans la vue : couleur et rendu métal (brillant), plastique, bois ou élastomère (mats) ;
  la couleur reste modifiable par Couleur….
- **Masse automatique** dans les propriétés (matériau, désignation, masse volumique, masse) ; **Évaluer > Masse** :
  tableau des pièces visibles (matériau, volume, masse), **masse totale et centre de gravité** des pièces cochées,
  copiable.
- Devis : un matériau de la bibliothèque est chiffré avec la matière équivalente de ses tarifs, et le devis ne le
  remplace plus. Projets anciens : les matières des tarifs restent reconnues (masse comprise).

### Copier, coller, tout sélectionner (Ctrl+C / Ctrl+V / Ctrl+A)
- **Pièces** : Ctrl+C copie les pièces sélectionnées, **Ctrl+V les colle décalées** à côté de l'original (largeur
  de l'ensemble + 10 %, au moins 5 mm, selon X ; chaque nouveau collage un pas plus loin), noms « (copie) »,
  « (copie 2) »…, couleur, matériau et **historique conservés** (le décalage devient une fonction Déplacement) ;
  un seul Ctrl+Z annule le collage.
- **Esquisse** : Ctrl+C / Ctrl+V sur les entités sélectionnées, **avec leurs contraintes internes** (relations et
  cotes entre entités copiées), copie décalée et sélectionnée.
- **Ctrl+A** : toutes les pièces (ou toutes les entités de l'esquisse). **Sélection multiple** dans l'arbre
  (Ctrl / Maj + clic) et dans la vue (Ctrl + clic) ; Suppr supprime toutes les pièces sélectionnées.
- Les champs de texte (ligne de commande, journal) gardent leur propre Ctrl+C / Ctrl+V.

### Export d'image
- **Mise en plan > Export image** (et menu Fichier) : PNG ou JPEG de la vue telle qu'affichée (orientation, coupe,
  style, fond), à la taille de la vue, double, Full HD, 4K ou A4 300 dpi.

## alpha 0.23 — 3 décembre 2026

### Noms des plans écrits dans les plans, de chaque côté (demande de Vincent)
- Chaque plan porte ses **deux noms, chacun sur son côté**, écrits **dans le plan** comme dans SolidWorks :
  « Face » se lit depuis l'avant et « Arrière » depuis l'arrière, de même « Dessus » / « Dessous » et
  « Gauche » / « Droite ». Seul le côté vu par l'observateur est affiché (pas de texte à l'envers à travers le plan).
- Texte **blanc**, gras, de taille fixe à l'écran (lisible à tous les zooms), dans le coin haut gauche du plan vu de
  ce côté ; il reste **à l'endroit** quand on tourne la vue (sens de lecture recalculé selon la caméra, toujours
  aligné sur les bords du plan).

## alpha 0.22 — 3 décembre 2026

### Plans nommés comme dans SolidWorks (demande de Vincent)
- Plans de référence nommés par les vues : **« Face / Arrière », « Dessus / Dessous », « Gauche / Droite »** au lieu
  de XZ, XY, YZ (vue 3D, menu Esquisse, arbre).
- **Origine en pointillés** : les trois axes, intersections des plans, tracés en tirets (comme SolidWorks).
- Petit **repère X / Y / Z en bas à gauche** de la vue : il suit la rotation, pas le zoom.
- Document vide : la vue se cadre sur les plans (100 mm) au lieu de les laisser minuscules au centre.

### Vue en coupe
- Plan de coupe désigné par la vue : **Face, Arrière, Dessus, Dessous, Gauche, Droite** ; le côté de l'observateur
  de cette vue est retiré (Face : l'avant est enlevé ; Arrière : l'arrière). Coupe selon une face plane : inchangée
  (côté tourné vers l'observateur retiré).

## alpha 0.21 — 3 décembre 2026

Première version publiée **avec l'image disque Mac** (`VLCAD-0.0.21-macos-universal.dmg`) : le paquet construit par
la compilation automatique a été lancé avec succès sur un Mac Intel sous macOS 15 (Hackintosh de Luigi).

### Vue en coupe (réunion du 3/12 avec Vincent)
- **Vue en coupe** (Accueil > Vue en coupe, Évaluer > Coupe, menu Vue, clic droit) : un plan de coupe choisi parmi
  Face (XZ), Dessus (XY), Droite (YZ) ou **parallèle à une face plane** (clic droit sur la face > Vue en coupe selon
  cette face), **déplacé au curseur** ou à la valeur près ; le côté masqué est celui tourné vers l'observateur
  (« Inverser le côté coupé » pour l'autre). La coupe est **remplie en bleu**, comme dans SolidWorks. Affichage
  seulement : le document n'est pas modifié.
- **Propriétés de la section** : aire (mm²), nombre de zones, centre de gravité et moments quadratiques autour des
  axes du plan passant par le centre de gravité (et polaire), **par pièce et au total des pièces cochées** (théorème de
  Huygens pour le total) ; texte copiable, total recopié dans le journal. Les maillages (STL, OBJ, 3MF) n'ont pas de
  matière définie : ils sont signalés et ignorés.

### Affichage
- **Styles d'affichage** (Accueil > Style, menu Vue, clic droit dans le vide) : ombré avec arêtes, ombré, **lignes
  cachées supprimées** (faces unies masquantes : juste sur tout l'assemblage, une pièce derrière une autre est bien
  cachée), **lignes cachées apparentes** (en pointillés gris), **filaire** ; style mémorisé.
- **Perspective** ou projection parallèle (mémorisée) ; cadrage adapté à la perspective.
- **Fond de la vue** réglable : dégradé haut / bas ou couleur unie, couleurs au choix, modèles (VLCAD, clair,
  SolidWorks, CATIA, gris, noir, blanc), aperçu en direct, mémorisé.
- Touche **Espace** : menu d'orientation (isométrique, face, arrière, dessus, dessous, gauche, droite, normale à la
  face sélectionnée, perspective). Nouvelles vues arrière, dessous et gauche.
- Ruban Accueil : nouveau groupe « Affichage » ; « Plans et origine » en petit bouton (le ruban tient sur 1 400 px).

### macOS
- Correction du paquet Mac (la 0.20 est sortie sans .dmg) : les plugins Qt (Cocoa, styles, formats d'image)
  pointaient vers des noms de bibliothèques absents de l'application, Qt de vcpkg étant fourni en .dylib et non
  en frameworks. Nouveau `tools/macos/fix_bundle.py` après macdeployqt : une seule copie de chaque bibliothèque,
  toutes les références en `@rpath/<fichier présent>`, chemins de recherche réglés, chemins absolus retirés,
  vérification complète. Essayé sous Linux sur de vrais binaires Mach-O arm64 et x86_64 (clang + ld64.lld),
  fusion universelle comprise. La 0.20 avait déjà prouvé sur les deux Mac : compilation complète et 17 tests sur 17.

### Corrections
- La touche **M** était attribuée à deux commandes (Mesure et Déplacer à la souris) : Qt n'en déclenchait aucune.
  M = Mesure (comme avant l'alpha 0.18), **G** = Déplacer à la souris.

### Feuille de route
- Réunion du 3/12 avec Vincent (démonstration SolidWorks / CATIA) analysée dans `docs/REUNION_2026-12-03.md` :
  chaque demande comparée à VLCAD, ordre de réalisation des versions 0.21 à 0.27.

### Publication
- Actions GitHub passées aux versions Node.js 24 (checkout v5, upload-artifact v6, download-artifact v7, cache v5) :
  plus d'avertissement « Node.js 20 is deprecated ».
- Cache macOS enregistré même si la compilation échoue après les bibliothèques (Qt et OpenCASCADE ne sont plus
  recompilés à l'essai suivant) ; nouvel entretien hebdomadaire des caches vcpkg (Windows et les deux Mac), pour
  qu'ils ne soient pas effacés après 7 jours sans publication.

## alpha 0.20 — 3 décembre 2026

### Version macOS
- **VLCAD pour Mac**, en **application universelle** : une seule `VLCAD.app` pour les Mac **Intel** et
  **Apple Silicon** (M1 à M4), livrée en image disque `VLCAD-0.0.20-macos-universal.dmg`. macOS 14.4 (Sonoma)
  minimum, limite fixée par Qt 6.12.
- Fabrication : Qt et OpenCASCADE compilés par vcpkg pour chaque architecture (Mac Apple Silicon et Mac Intel
  de GitHub), tests et auto-test de l'application sur chacun, puis fusion des deux en binaires universels
  (`lipo`), contrôle que chaque fichier contient les deux architectures, signature ad hoc et auto-test depuis
  l'image disque.
- Vue 3D sur Mac : fenêtre Cocoa native d'OpenCASCADE ; affichage Retina demandé.
- **Rotation de la vue par Alt (Option sur Mac) + clic gauche glissé**, sur tous les systèmes : indispensable sur
  trackpad et Magic Mouse, qui n'ont pas de bouton du milieu. Le zoom se fait au défilement à deux doigts.
- Mises à jour automatiques sur Mac : la nouvelle image disque est téléchargée dans Téléchargements et ouverte ;
  glisser VLCAD dans Applications (Remplacer).
- Application non signée par un compte développeur Apple : à la première ouverture, Réglages Système >
  Confidentialité et sécurité > « Ouvrir quand même » (voir le README).
- Lecture des nombres décimaux (STL, OBJ, DXF, SVG) rendue portable : la bibliothèque C++ d'Apple ne fournit pas
  `std::from_chars` pour les nombres à virgule.
- Si la compilation macOS échoue, la version sort quand même pour Windows et Linux (avertissement « Pas de
  version macOS » dans GitHub Actions).

## alpha 0.19 — 1er décembre 2026

### Congés et chanfreins sur arêtes (fonctions 3D)
- Fonctions > **Congé** / **Chanfrein**, ou clic droit sur une face > « Congé (arêtes de cette face pré-choisies)… ». Un petit dialogue reste ouvert à côté de la vue : **clic sur une arête** pour l'ajouter ou la retirer, **clic sur une face** pour toutes ses arêtes ; les arêtes choisies sont surlignées en orange. Rayon ou distance, puis OK.
- Sur une pièce construite dans VLCAD (boîte, extrusion…), le congé devient une **fonction de l'arbre** (« Congé 1 — R 5 mm, 5 arêtes ») : double-clic pour changer le rayon, et il est **recalculé quand la pièce change en amont**. Les arêtes sont retrouvées même allongées ou déplacées (boîte passée de 50 à 80 mm, trou Ø 6 -> Ø 8) grâce à leur signature (type, direction, faces planes voisines) ; en cas de doute, le recalcul s'arrête avec un message clair plutôt que d'arrondir une autre arête.
- Sur une pièce STEP (sans historique), la forme est modifiée directement (Ctrl+Z pour annuler). Vérifié sur le châssis de la M200 : congé R 2 sur une arête de 362 mm, volume −310,7 mm³ = (4 − π) × 362.
- Rayon trop grand, arêtes incompatibles, pièce maillée (STL / OBJ / 3MF) : refus avec message, pièce intacte.
- Congés et chanfreins enregistrés dans le projet `.vlcad` (fonctions `fillet` / `chamfer`).

### Couleurs des pièces
- **Une couleur par objet** à l'ouverture d'un fichier qui en contient plusieurs (STEP, OBJ, 3MF, et un fichier ajouté à un assemblage déjà coloré). Les **objets identiques ont la même couleur** : instances d'une même pièce STEP, copies déplacées ou tournées, maillages identiques. La plus grosse pièce (châssis, bâti) reste en gris neutre quand elle domine nettement (encombrement au moins 8 fois celui de chacune des autres).
- Reconnaissance des objets identiques : même géométrie partagée, ou même topologie, même surface et même volume (maillages : même nombre de triangles, écart < 1e-4 pour absorber l'arrondi des coordonnées float). M200 : 68 pièces en 19 groupes en 0,1 s (8 roulements, 3 colliers, 2 axes X…) ; cube_gears.3mf : 8 goupilles, 4 petits et 4 grands engrenages.
- **Clic droit > Couleur…** (vue 3D ou arbre) : sélecteur de couleur avec la case **« Appliquer aussi aux objets identiques »** (cochée par défaut, avec le nombre de pièces concernées) et « Couleur par défaut ». Ctrl+Z annule.
- Pastille de couleur devant chaque pièce dans l'arbre ; couleurs enregistrées dans le projet `.vlcad` (champ `color`, facultatif).
- Sélecteur de couleur de Qt traduit en français.

### Publication
- Un push dont la version est déjà publiée affiche désormais un avertissement **« Pas de publication »** dans le résumé GitHub Actions (la 0.18 a été publiée avec le correctif Windows ; les couleurs, poussées ensuite sous le même numéro, n'avaient donc produit aucun fichier).

## alpha 0.18 — 30 novembre 2026

### Déplacer une pièce à la souris, avec accroches (assemblages)
- Clic droit sur une pièce > **Déplacer à la souris**, ou Fonctions > **Déplacer** (touche M) : un trièdre de flèches (rouge X, verte Y, bleue Z) apparaît sur la pièce ; on attrape une flèche et on glisse, la pièce suit l'axe.
- **Accroches** pendant le glisser, affichées en haut à gauche de la vue avec la course :
  - **contact** avec la première pièce rencontrée, dans les deux sens (calcul en arrière-plan, environ 1,5 s sur la M200) ; la pièce reste en appui si on tire un peu trop loin, on passe au-delà en tirant franchement ;
  - **appui face contre face** et **faces alignées** (faces planes perpendiculaires à l'axe) ;
  - **axes alignés** (un axe ou alésage passe par l'axe d'une autre pièce) ;
  - **centres alignés** et position de départ.
- Hors accroche, la course est arrondie à un pas rond qui dépend du zoom (0,1 / 0,5 / 1 / 5 mm…). **Maj** enfoncée : course libre.
- Échap annule le glisser en cours, puis quitte le mode ; clic droit pour terminer ; clic sur une autre pièce pour la déplacer à son tour. Ctrl+Z annule un déplacement et laisse le mode actif.
- Le déplacement par distance reste disponible (clic droit > « Déplacer d'une distance… », avec « Aller au contact »).
- Plusieurs déplacements successifs d'une pièce à historique se cumulent dans une seule fonction « Déplacement ».

### Édition directe
- **Allonger ou raccourcir un axe depuis sa face cylindrique** : clic droit sur un axe, un arbre ou une entretoise (STEP) > Modifier la face > **Longueur de l'axe**. C'est l'extrémité côté clic qui avance (case « Allonger de l'autre côté » pour l'inverse). Il n'était plus nécessaire de viser la petite face d'extrémité (Ø 8 mm sur les axes de la Zortrax M200). Vérifié sur les 4 axes de la M200 : +20 mm, volume +1005,31 mm³ (π × 4² × 20).
- Le plan de coupe se saisit en coordonnée du document (X, Y ou Z), y compris pour une direction négative.

## alpha 0.17 — 30 novembre 2026

Demandes de Vincent Belloy et de Luigi Laplace.

### Arbre de construction (historique paramétrique, feuille de route étape 2)
- Chaque pièce créée dans VLCAD garde ses **fonctions** dans l'arbre de gauche : boîte, cylindre, extrusion, enlèvement, révolution, déplacement, avec l'esquisse en sous-élément.
- **Double-clic sur une fonction** : nouvelle distance, sens, ajout / enlèvement, « à travers tout », angle, dimensions… et la pièce est recalculée.
- **Double-clic sur une esquisse** : elle se rouvre (contraintes et cotes comprises) ; « Extruder » ou « Terminer » recalcule la pièce, « Quitter » annule.
- Clic droit sur une fonction : modifier, modifier l'esquisse, supprimer (pièce recalculée sans elle).
- Pièce importée (STEP, STL…) : un enlèvement ou un ajout la fait entrer dans l'arbre (« Corps de départ » figé, puis les fonctions). Les modifications directes (longueur, trou, rayon) y apparaissent comme formes figées ; modifier une fonction placée avant elles demande confirmation, car elles ne peuvent pas être recalculées.
- Échec de recalcul (esquisse ouverte, axe supprimé…) : message avec la fonction en cause, pièce inchangée. Tout s'annule avec Ctrl+Z.
- Historique enregistré dans le projet `.vlcad`. **Format ouvert documenté** : `docs/FORMAT_VLCAD.md` (licence CC-BY 4.0).

### Déplacer une pièce jusqu'au contact (assemblages)
- Clic droit sur une pièce (vue 3D ou arbre) : **Déplacer la pièce…** selon X, Y, Z ou la perpendiculaire à la face cliquée, dans un sens ou l'autre, d'une distance donnée.
- Bouton **Aller au contact** : calcule la course jusqu'à la première pièce visible rencontrée (jeu réglable). Calcul sur maillage fin : exact pour les faces planes, à 0,05 mm près sur les faces courbes ; fonctionne aussi avec STL, OBJ et 3MF. Les pièces qui glissent face contre face ne sont pas bloquées.
- Pièce avec historique : le déplacement devient une fonction modifiable ; sinon la forme est simplement déplacée.

### Vue 3D
- **Translation à la souris** : clic droit glissé, ou Ctrl / Maj + molette enfoncée (le clic droit sans glisser ouvre toujours le menu). Dans l'esquisse, le clic droit glissé déplace aussi la vue.
- **Plans XY, XZ, YZ et origine** affichés (Accueil > Vue > « Plans et origine », état mémorisé), à la taille des pièces, sans gêner le cadrage ni la sélection.
- **Choisir le plan d'une nouvelle esquisse** : bouton Esquisse (ou Esquisse > Nouvelle esquisse…) puis clic sur un plan ou une face plane ; une face plane déjà sélectionnée est prise directement.

### Esquisse
- **Cotes plus rapides** : « Coter » pose la cote avec sa valeur actuelle et ouvre directement une **saisie sur la cote** (taper la valeur, Entrée ; Échap annule). Double-clic sur une cote : même saisie en place. Clic droit sur une cote : modifier ou supprimer.
- Clic droit sur une face : « Nouvelle esquisse sur cette face » au premier niveau du menu.
- Après une extrusion, l'esquisse est rangée dans la fonction : la suivante repart d'une feuille vierge (plus de question « l'esquisse sera remplacée »).

## alpha 0.16 — 30 novembre 2026

### Contraintes d'esquisse (feuille de route, étape 1)
- **Relations** : horizontale, verticale, coïncidente, parallèle, perpendiculaire, égale (longueurs ou rayons), tangente (ligne / cercle / arc), concentrique, fixe, milieu, point sur. Sélection des entités (Ctrl+clic), puis bouton de la palette **Contraintes** de l'onglet Esquisse (ou menu Esquisse > Contraintes).
- **Cotes pilotantes** (bouton **Coter**, touche D) : longueur d'une ligne, Ø d'un cercle, R d'un arc, angle entre deux lignes, distance entre lignes parallèles, entre une ligne et un cercle, entre deux centres. L'esquisse se redessine ; **double-clic sur une cote** pour changer sa valeur ou la supprimer.
- Solveur : la géométrie bouge le moins possible ; les extrémités raccordées restent raccordées. Après chaque opération, les **degrés de liberté restants** sont indiqués (« Esquisse entièrement contrainte » à 0). Une contrainte ou une modification incompatible est **refusée**, esquisse intacte, avec le nom de la contrainte en cause.
- Le **rectangle** est créé avec ses relations horizontales et verticales. Le dialogue **Modifier** respecte les contraintes (la cote de l'entité modifiée prend la nouvelle valeur ; un angle changé sur une ligne verticale est refusé). Congés et chanfreins mettent à jour les cotes des lignes raccourcies.
- Symboles des relations affichés sur l'esquisse (case **Afficher les relations**), bouton **Supprimer les contraintes** (sélection, ou toutes).
- Contraintes enregistrées dans le projet `.vlcad` (format ouvert : type en clair, entités désignées par identifiant). Un VLCAD plus ancien ouvre le projet en ignorant les contraintes.

### Import OBJ et 3MF
- **OBJ** : une pièce par objet (`o`) ou par groupe (`g`), polygones découpés en triangles, indices négatifs, lignes continuées.
- **3MF** : une pièce par objet du plateau, composants et fichiers d'objets séparés (Bambu Studio, Orca, PrusaSlicer), transformations et unités (µm, mm, cm, pouce, pied, m). Vérifié sur les 80 fichiers d'exemple et de validation du consortium 3MF (tous les fichiers « doivent passer » sont lus) et 24 OBJ de référence.
- Arêtes vives nettes à l'affichage pour tous les maillages (STL compris) : sommets dédoublés au-delà de 30°.
- Mesure d'une face de maillage : aire et nombre de triangles ; entre deux éléments d'un maillage, distance entre les points cliqués. Esquisse sur face et édition directe refusées proprement sur un maillage.
- Associations Windows : `.obj` et `.3mf` proposés dans « Ouvrir avec » (installateur).

### Clic droit sur une face
- Fonctionne aussi en sélection de pièces : la face sous le curseur est retrouvée.
- **Face** (type et aire en titre) : Mesurer cette face, Mesurer entre deux éléments, **Regarder cette face** (vue normale, face plane), Esquisse (nouvelle esquisse sur la face, depuis son contour, export du contour DXF), Modifier la face (longueur, Ø et position de trou, rayon d'arrondi selon la face).
- **Pièce** : Propriétés, volume et masse, Masquer, Isoler, Afficher toutes les pièces, Éclater en corps séparés, Supprimer.
- Clic dans le vide : vues, afficher toutes les pièces, mode de sélection.

### Mise à jour proposée à chaque lancement
- Plus de limite d'une vérification par jour : une nouvelle version publiée est proposée dès le lancement suivant, dans une fenêtre qui affiche ses nouveautés, avec la case **Sauter cette version** (elle ne sera plus proposée au démarrage ; la recherche manuelle du menu Aide la montre toujours).

### Corrections
- Mesure d'une face de STL : VLCAD se fermait (plantage sur une surface absente).
- « -0.000 mm » affiché au lieu de « 0.000 mm ».

## alpha 0.15 — 30 novembre 2026

### Interface à icônes (ruban), demande de Vincent Belloy
- Nouveau **ruban à onglets** façon SolidWorks / ZW3D sous la barre de menus : **Accueil** (fichier, mode 3D / esquisse / vue éclatée, vues, annuler), **Esquisse** (créer, outils de dessin, modifier, grille et cotes, saisie, import / export DXF-SVG, extruder / révolution), **Fonctions** (boîte, cylindre, éclater, supprimer), **Édition directe** (longueur, Ø et position de trou, rayon d'arrondi), **Évaluer** (sélection pièces / faces / mesure, cotes), **Mise en plan** (projection, plan 2D DXF, contour de face) et **Devis**.
- 57 icônes dessinées pour VLCAD (variantes thème sombre et clair, nettes sur écrans haute densité), aussi affichées dans les menus. Libellés courts dans le ruban, texte complet en info-bulle.
- L'onglet **Esquisse** s'affiche automatiquement en entrant dans une esquisse ; retour à **Accueil** en quittant. Les raccourcis (L, R, C, A, F, H, S, E, F3, F4…) restent actifs quel que soit l'onglet.
- Sur un écran étroit, l'onglet défile horizontalement au lieu d'élargir la fenêtre. Les menus restent complets.
- Remplace l'ancienne barre « Mode » et la barre de texte de l'esquisse.

### Publication : chaque évolution devient une mise à jour
- Un push sur `main` avec un nouveau numéro de version compile Windows + Linux, crée l'étiquette et publie automatiquement la version : VLCAD installé la propose en mise à jour. Plus d'étiquette à créer à la main (voir `docs/PUBLIER.md`).

### README
- Captures refaites avec la nouvelle interface (dont le thème clair et l'esquisse).

## alpha 0.14 — 30 novembre 2026

### Mises à jour automatiques
- Au démarrage (au plus une fois par jour), VLCAD vérifie s'il existe une nouvelle version publiée et propose « Installer », « Plus tard » ou « Ignorer cette version ».
- Windows : l'installateur est téléchargé puis lancé (autorisation Windows), VLCAD se ferme et l'installateur le relance.
- Linux : la nouvelle AppImage est téléchargée à côté de l'ancienne, rendue exécutable, l'ancienne est supprimée et la nouvelle démarre.
- Téléchargement vérifié (taille) : en cas de coupure, rien n'est modifié. Question « Enregistrer ? » avant de fermer si le projet a des modifications.
- Menu **Aide** : Rechercher des mises à jour, vérification au démarrage (désactivable), site de VLCAD, À propos.

### Publication sur GitHub
- Dépôt public `Luigi084/VLCAD` : compilation et tests automatiques (GitHub Actions) ; une étiquette `v0.0.14` produit et publie l'installateur Windows, l'AppImage Linux et le zip portable (voir `docs/PUBLIER.md`).
- AppImage compilée sur Ubuntu 24.04 : compatible avec beaucoup plus de distributions qu'une AppImage faite sur Fedora 44.
- README avec captures, fonctions disponibles et prévues ; licence (© Luigi Laplace, tous droits réservés) et liste des bibliothèques tierces, copiées dans l'installateur et l'AppImage.

## alpha 0.13 — 23 novembre 2026

### Édition directe des pièces importées (STEP sans historique)
Sélection de faces, puis **clic droit sur une face** : le menu propose ce qui s'applique (aussi dans Outils > Édition directe).
- **Changer une longueur** (face plane, Ctrl+Maj+L) : la pièce est coupée par un plan parallèle à la face, le côté de la face avance ou recule, l'écart est comblé (ou une tranche uniforme est retirée). Trous et découpes du côté déplacé suivent sans être déformés. Plan de coupe automatique (section la plus simple, loin des trous) ou imposé.
- **Déplacer un trou** (Ctrl+Maj+M) : nouvelle position du centre ; le trou d'origine est rebouché, le même trou (diamètre, profondeur, débouchant / borgne) est recoupé à la nouvelle place.
- **Rayon d'un arrondi** (Ctrl+Maj+R) : congés et angles arrondis cylindriques (ex. coins des fenêtres du châssis M200) ; l'arrondi est supprimé puis refait au nouveau rayon.
- **Diamètre d'un trou / alésage** (Ctrl+D) : déjà présent, regroupé dans ce menu.
- Toutes ces modifications s'annulent avec Ctrl+Z ; en cas de résultat invalide, la pièce n'est pas modifiée et un message explique pourquoi.

## alpha 0.12 — 23 novembre 2026

### Projet natif .vlcad (Fichier > Nouveau / Ouvrir / Enregistrer / Enregistrer sous / Fichiers récents)
- Enregistre toutes les pièces (géométrie exacte, positions, noms, visibilité, matière) et l'esquisse en cours (entités, contour de référence, plan ou face d'appui, pièce visée).
- Format : JSON lisible + géométrie OpenCASCADE binaire compressée. Les pièces répétées (instances d'un assemblage) ne sont stockées qu'une fois. Fichier compatible Linux / Windows (OCCT 7.6 à 8.x).
- Rapide : l'assemblage Zortrax M200 (68 pièces) s'enregistre en 50 ms et se rouvre en moins de 0,1 s (contre plusieurs secondes pour le STEP), maillage d'affichage inclus.
- Titre de la fenêtre « nom.vlcad* » quand il y a des modifications non enregistrées ; question « Enregistrer ? » avant de fermer, d'ouvrir un autre projet ou d'en créer un nouveau.
- Enregistrement atomique : en cas d'erreur, l'ancien fichier reste intact.
- Un fichier créé par une version plus récente de VLCAD est refusé avec un message clair (numéro de format).
- Windows : double-clic sur un .vlcad ouvre VLCAD ; VLCAD proposé dans « Ouvrir avec » pour les STEP / STL.
- Commandes `enregistrer` et `nouveau`.

### Divers
- Boutons des boîtes de dialogue en français (OK, Annuler, Enregistrer, Ne pas enregistrer…), même sans traductions Qt installées.
- « Quitter » passe par la fermeture normale (question d'enregistrement).

## alpha 0.11 — 23 novembre 2026

### Import SVG dans l'esquisse (Esquisse > Importer un SVG)
- Logos, découpes, pictogrammes : chemins (toutes commandes, arcs), rectangles arrondis, cercles, ellipses, lignes, polylignes, polygones, groupes, `use`/`defs`, SVG imbriqués, transformations, viewBox et unités (mm, cm, in, pt, px).
- Choix de la largeur en mm (proportions conservées), centrage sur l'origine ou coin bas-gauche en (0,0), précision des courbes (0,01 mm par défaut).
- Les courbes sont reconstruites en segments **et arcs** (polylignes à bulges) : contours fidèles à la tolérance près, extrusion propre avec peu de faces. Les cercles restent des cercles exacts.
- Lettres évidées (A, D, O…) : les trous sont reconnus à l'extrusion.
- Texte non vectorisé et images bitmap signalés (à convertir en tracés dans Inkscape / Illustrator).
- Si aucune esquisse n'est ouverte, l'import en crée une sur le plan XY.

## alpha 0.10 — 23 novembre 2026

### AppImage Linux (voir `docs/APPIMAGE.md`)
- `package_linux.sh` : compile, teste, puis fabrique `dist/VLCAD-<version>-x86_64.AppImage`, un seul fichier à donner aux testeurs (Qt, OpenCASCADE et dépendances inclus). L'AppImage est auto-testée avant d'être livrée.
- Correctif du script (même version) : échec sous Fedora 44, le `strip` fourni avec linuxdeploy ne reconnaît pas les bibliothèques récentes (`.relr.dyn`). Le script désactive maintenant cette étape (`NO_STRIP=1`).
- Correctif du script : l'auto-test de l'AppImage échouait sous Fedora 44 (code 127, bibliothèque non chargée). Le module Qt de linuxdeploy embarque un patchelf de 2022 ; le script fournit maintenant celui, plus récent (0.19.1), de linuxdeploy. En cas d'échec, le script affiche la sortie de l'auto-test et les bibliothèques introuvables.

### Ouverture de fichiers au lancement
- `vlcad fichier.step` (ou double-clic sur un fichier associé à VLCAD, ou glisser sur l'icône) ouvre le fichier après l'écran d'accueil. Windows et Linux.

## alpha 0.09 — 23 novembre 2026

### Correction
- **Linux en français : virgule décimale dans les cotes** (« Ø 10,000 mm » au lieu de « Ø 10.000 mm »), qui faisait échouer 2 suites de tests sous Fedora. Sous Linux, Qt applique la langue du système aux fonctions C de conversion des nombres. Les cotes, mesures et messages utilisent maintenant une conversion indépendante de la langue (`geom/NumFormat.h`), et VLCAD remet la conversion C en mode « point » au démarrage (protège aussi OpenCASCADE). Les fichiers DXF étaient déjà écrits et relus indépendamment de la langue.
- Nouveau test `numbersIgnoreSystemLocale` : il passe le système en français (ou allemand) et vérifie le point décimal ; il échouait bien sur l'ancienne version.

## alpha 0.08 — 23 novembre 2026

### Écran d'accueil
- Logo VLCAD affiché au démarrage, sans bordure, pendant 2 secondes, avec la version en cours écrite en bas (reprise automatiquement du numéro de version : rien à modifier à chaque mise à jour). `vlcad --no-splash` le désactive.

### Installateur Windows
- Installation dans **Program Files** (`C:\Program Files\VLCAD`) au lieu du profil utilisateur ; Windows demande l'autorisation (« Oui »).
- **Choix du dossier** à la première installation (pour changer de disque) ; les mises à jour reprennent ce dossier sans rien demander. Un dossier déjà occupé ou la racine d'un disque reçoit un sous-dossier `VLCAD`, et la mise à jour ne supprime plus que les fichiers du programme.
- Une ancienne installation dans le profil (alpha 0.06 / 0.07) est désinstallée automatiquement.
- 64 bits confirmé : compilation x64 imposée dans le code, l'auto-test affiche « Architecture : 64 bits ».

## alpha 0.07 — 23 novembre 2026

### Installateur Windows
- Les logos JPEG des devis fonctionnent dans la version installée : le script copie maintenant les DLL dont dépendent les plugins Qt (ici `jpeg62.dll` pour `qjpeg.dll`), en vérifiant toutes les dépendances avec `dumpbin`.
- Sortie de windeployqt rangée dans `dist\windeployqt.log` (elle s'affichait en morceaux mélangés).

### Compilation
- Plus d'avertissements jaunes « deprecated since OCCT 8.0.0 » : VLCAD n'utilise plus les en-têtes de collections déclarés obsolètes par OpenCASCADE 8 (types équivalents dans `geom/OcctAliases.h`). Toujours compatible OCCT 7.6 sous Linux.

## alpha 0.06 — 23 novembre 2026

### Installateur Windows (voir `docs/INSTALLATEUR.md`)
- `package_windows.bat` : après `build_windows.bat`, fabrique `dist\VLCAD-Setup-<version>.exe` (Inno Setup) et une archive portable. Le script rassemble Qt, OpenCASCADE, les plugins Qt et le runtime Visual C++, puis lance un auto-test de VLCAD depuis ce dossier seul avant de produire l'installateur.
- Installateur sans question ni droits administrateur ; une nouvelle version met à jour l'ancienne au même endroit (VLCAD fermé s'il est ouvert, anciens fichiers retirés, tarifs et devis conservés), puis VLCAD se lance.
- `vlcad.exe --selftest [rapport.txt]` : vérifie une installation (plugin d'affichage, calcul OpenCASCADE, écriture / lecture STEP, formats d'image) et renvoie 0 si tout va bien.

## alpha 0.05 — 23 novembre 2026

### Esquisse
- **Congé (F)** : arrondi entre deux lignes. Choisir le rayon en le tapant dans la zone de saisie + Entrée, puis cliquer les coins (un cercle bleu montre le coin visé). Les lignes sont raccourcies jusqu'aux points de tangence.
- **Modifier un congé** : double-clic dessus (outil Sélection) → nouveau rayon, la tangence est conservée (les lignes s'allongent ou raccourcissent), ou « Supprimer le congé » pour rétablir le coin vif. Rayon trop grand : refusé avec le maximum possible.
- **Chanfrein (H)** : même principe, avec une distance.
- **Révolution** : sélectionner la ligne qui sert d'axe, puis « Révolution… » (angle de 0 à 360°, nouvelle pièce / ajout / enlèvement). Un profil qui traverse l'axe est refusé.
- Boutons **Extruder…** et **Révolution…** dans la barre d'esquisse (l'extrusion existait déjà avec Ctrl+Entrée).
- La barre d'esquisse a sa propre ligne : tous les outils et la zone de saisie restent visibles. « Éclater les polylignes » passe dans le menu Esquisse.

### Vue 3D
- **Vue éclatée** (bouton dans la barre du haut, ou F4) : les pièces s'écartent du centre de l'ensemble proportionnellement à leur position, ce qui garde les alignements (des pièces sur un même axe restent alignées). Animation à l'ouverture et à la fermeture ; curseur d'écartement réglable en direct. Affichage seulement : le document n'est pas modifié. Les modes Mesure et Faces replient automatiquement la vue (ils travaillent sur les positions réelles).

## alpha 0.04 — 22 novembre 2026

### Correction importante
- **Fermeture de VLCAD à l'ouverture d'un STEP** (alpha 0.03) : les pièces placées plusieurs fois dans un assemblage (paliers, poulies, moteurs…) partagent la même géométrie, et le maillage d'affichage parallèle les traitait dans deux threads à la fois, ce qui corrompait la mémoire. Chaque géométrie n'est maintenant maillée qu'une fois, et jamais par deux threads en même temps. Reproduit puis vérifié sur le STEP « Zortrax M200 - Assembly » (68 pièces).

### Projection 2D
- **Mode rapide** (par défaut) : calcul des arêtes cachées sur le maillage, puis reconstruction exacte des droites, arcs et cercles (les points du maillage sont sur les vraies arêtes) ; le reste devient des polylignes. Sur le Zortrax M200 : 6 vues en 4 s au lieu de plus de 10 minutes (une poulie de 151 faces cylindriques prenait à elle seule jusqu'à 3 minutes en calcul exact). Résultat comparé au mode exact : mêmes longueurs visibles et cachées à 1 % près sur les tests, dessin identique sur le Zortrax.
- Mode **exact** toujours disponible (choix « Précision » dans la fenêtre de projection).
- Nouvelle disposition **6 vues** (tous les côtés, méthode européenne).

### Passer de l'esquisse à la 3D et inversement
- Barre **3D / Esquisse** en haut de la fenêtre et touche **F3** : on passe de l'une à l'autre sans perdre l'esquisse.
- En 3D, l'esquisse en cours reste affichée **en bleu à sa place réelle** (plan, face ou plan de projection).
- Une esquisse issue d'une projection en une vue est posée sur la face avant des pièces (côté observateur), et non plus au milieu.

## alpha 0.03 — 22 novembre 2026

### Projection 2D : progression et calcul multicœur
- **Fenêtre de progression** pendant la projection : pièces traitées / total, pourcentage, temps écoulé, bouton **Annuler**. Avant, un calcul long ne montrait rien et donnait l'impression que la commande ne faisait rien.
- **Calcul réparti sur tous les cœurs** : le moteur d'arêtes cachées d'OpenCASCADE ne travaille que sur un cœur. VLCAD découpe désormais le travail :
  - les groupes de pièces qui ne se recouvrent pas à l'écran sont calculés séparément, en parallèle ;
  - dans un gros groupe, chaque pièce n'est masquée que par ses voisines, et les pièces sont réparties entre les cœurs quand il y en a assez pour que ce soit plus rapide (choix automatique).
  - Résultat identique au calcul global (vérifié par les tests, longueurs visibles et cachées comparées vue par vue).
  - Mesuré sur 120 pièces : 1,34 s avant, 0,98 s sur 1 cœur, 0,72 s sur 2 cœurs ; le gain grandit avec le nombre de cœurs.
- Les erreurs pendant le calcul sont toujours rapportées (plus de calcul qui s'arrête sans message).

### Autres traitements parallèles
- Ouverture : le maillage d'affichage de chaque pièce est calculé en arrière-plan, une pièce par cœur, au lieu de l'être pièce par pièce sur l'interface.
- Devis : volumes, surfaces et contours des pièces calculés en parallèle.
- Barre d'activité dans la barre d'état pendant les chargements, exports et projections.

## alpha 0.02 — 22 novembre 2026

### Nouveautés
- **Devis** (menu Devis, Ctrl+Maj+D) : une ligne par pièce visible, matière, procédé, quantité, finitions / traitements (€ par pièce), main-d'œuvre (minutes par pièce). Recalcul immédiat de la masse, du prix unitaire et du total HT, puis TVA et TTC.
  - Usinage CNC : brut avec surépaisseur, temps d'ébauche selon la matière, finition selon la surface, frais de série répartis.
  - Impression 3D : volume imprimé, masse de filament, temps machine, post-traitement.
  - Découpe laser / plasma : détection des pièces de tôle, longueur de coupe (contour + trous), amorçages, format de tôle avec marge et chute.
  - Fabrication / assemblage : matière au poids et temps de main-d'œuvre saisi.
  - Détail de chaque ligne (matière, machine, série, main-d'œuvre, revient, marge) et remarques (combinaison impossible, épaisseur trop forte…).
  - **Export PDF** (logo, coordonnées, client, numéro DEV-AAAA-NNNN automatique, validité, conditions, bon pour accord) et **export CSV** (Excel).
  - Historique : chaque devis exporté est enregistré (Devis > Dossier des devis enregistrés).
  - La matière choisie reste affectée à la pièce : sa masse s'affiche dans les propriétés.
- **Tarifs et matériaux** (Devis > Tarifs et matériaux, ou bouton « Tarifs… » du devis) : 19 matières de base (aciers, inox, aluminiums, laiton, cuivre, plastiques techniques, filaments 3D), taux des procédés, marge, TVA, numérotation, entreprise, logo, conditions. Tout est modifiable, enregistré sur le poste, avec retour aux valeurs de base. Les valeurs fournies sont des ordres de grandeur à remplacer par vos prix.
- **Projection 3D → 2D / DXF** (Fichier > Exporter les pièces en plan 2D, ou Esquisse > Esquisse depuis les pièces 3D) : une ou plusieurs pièces, vue de dessus, face, gauche, droite, dessous ou arrière ; toutes les pièces dans une vue, une vue par pièce côte à côte (un calque par pièce), ou mise en plan 3 vues (méthode européenne). Arêtes cachées en pointillés (calque CACHE, type de ligne DASHED dans le DXF), arêtes de raccordement en option. Les trous restent des cercles exacts. Le résultat s'ouvre dans l'esquisse (modifiable) ou part directement en DXF.
- **Modifier l'esquisse après coup** : double-clic (ou E) sur une entité.
  - Ligne : longueur, angle, point fixe (départ ou arrivée), position.
  - Cercle : centre, diamètre.
  - Arc : rayon en gardant les extrémités (le bombé s'adapte), ou centre / rayon / angles.
  - Deux lignes raccordées (Ctrl+clic) : angle entre elles.
  - Les entités raccordées suivent (lignes et arcs), le contour reste fermé. Annulation avec Ctrl+Z.
  - Polylignes : « Éclater les polylignes » les transforme en lignes et arcs modifiables.
- **Case « Cotes »** dans la barre d'esquisse : affiche toutes les longueurs, Ø, rayons et angles. Sans la case, les cotes de la sélection s'affichent seules.
- Sélection multiple dans l'esquisse (Ctrl / Maj + clic), suppression groupée.
- Commandes texte : `devis`, `tarifs`, `plan2d`.

### Corrections
- Cases à cocher et boutons radio presque invisibles dans le thème sombre (arbre, boîtes de dialogue).
- Esquisse sur une face ou issue d'une projection : cadrage correct à l'ouverture.
- Les arêtes cachées d'une projection ne sont jamais prises dans un profil d'extrusion.

## alpha 0.01 — 22 novembre 2026

### Nouveautés
- **STEP éclaté en pièces** à l'ouverture : une entrée par pièce de l'assemblage, noms du fichier conservés (accents, « Ø »), positions appliquées, pièces identiques numérotées « (1) », « (2) », et une entrée par corps si une pièce contient plusieurs solides.
- **Export STEP nommé** : chaque pièce de l'arbre devient une pièce nommée du fichier. L'export STL n'inclut que les pièces visibles.
- **Outil de mesure** (touche M, ou Sélection > Mesure) : clic sur un sommet, une arête ou une face, puis éventuellement un second élément.
  - Arête : longueur, Ø / rayon et angle d'un arc, rayon de courbure local d'une courbe.
  - Face : aire, Ø d'un cylindre ou d'une sphère, angle au sommet d'un cône, rayon de congé (tore), courbures mini / maxi au point cliqué pour une surface gauche.
  - Trou : type (débouchant / borgne) et profondeur.
  - Deux éléments : distance minimale et ΔX / ΔY / ΔZ, angle entre arêtes, entre faces ou arête / face, écart entre plans parallèles, entraxe entre cercles ou cylindres.
- **Cotes en 3D** : la mesure affiche une cote (longueur, Ø, angle) au-dessus de la pièce. Ctrl+K la conserve, Outils > Effacer les cotes les retire.
- **Modifier le diamètre d'un trou** (Ctrl+D ou commande `diametre <d>`) : agrandir ou réduire, trou débouchant ou borgne (profondeur conservée), trou découpé en plusieurs faces, pièce à plusieurs solides. Fonctionne sur n'importe quel STEP, sans historique.
- **Éclater une pièce** en corps séparés (Outils).
- **Annuler / rétablir** (Ctrl+Z / Ctrl+Y) pour les modifications 3D : ouverture, création, ajout / coupe depuis une esquisse, trou, éclatement, suppression, renommage.
- **Arbre des pièces** : case à cocher pour masquer / afficher (nom grisé si masquée), F2 pour renommer, Suppr pour supprimer.
- **Convertir les entités** dans l'esquisse : en outil Sélection, un clic sur un trait de référence en pointillés le recopie dans l'esquisse.
- Numéro de version affiché (titre, commande `version`, informations de l'exécutable Windows).
- Nouvelles commandes texte : `ouvrir`, `boite`, `mesure`, `diametre`, `eclater`, `annuler`, `retablir`, `version`.
- **Linux** : la vue 3D fonctionne sous X11 et XWayland ; nouveau script `build_linux.sh`.

### Corrections
- Les pièces affichées pouvaient ne plus être sélectionnables (mode de sélection -1).
- Message de l'outil Ligne affiché au démarrage, hors esquisse.
- Dimensions exactes dans les propriétés (la marge de tolérance donnait 120,067 au lieu de 120).
- Remplacement d'un appel OpenCASCADE obsolète (`DetectedShape`).
- Compilation : sources lues en UTF-8 par MSVC, bibliothèques « Draw » d'OpenCASCADE exclues.

### Limites connues
Voir `PROJECT_STATUS.md`.

## Lots précédents (avant numérotation)
- Lot 3a : esquisse sur une face, ajout / coupe dans une pièce.
- Lot 2b : esquisse interactive (ligne, rectangle, cercle, arc, accrochages, saisie numérique).
- Lot 2a : DXF (lecture / écriture), profil DXF extrudé, contour de face vers DXF.
- Lot 1b : identité VLCAD (nom, thème, icône), lecture STL plus rapide.
- Phase 1a : vue 3D, STEP / STL, boîte / cylindre, propriétés.
