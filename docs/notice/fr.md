---
title: Notice d'utilisation
subtitle: CAO / DAO mécanique — Windows, Linux, macOS
lang: fr
---

# Bienvenue dans VLCAD

VLCAD est un logiciel de conception mécanique (CAO) et de dessin technique (DAO) pour Windows, Linux et macOS,
écrit par Luigi Laplace et Vincent Belloy et publié sous licence libre GNU GPL v3. Il sert à :

- **ouvrir** des pièces et des assemblages STEP, STL, OBJ ou 3MF, les mesurer et les modifier directement ;
- **concevoir** des pièces à partir d'esquisses cotées : extrusions, révolutions, balayages, perçages normalisés,
  filetages, congés, coques, répétitions, tôlerie ;
- **assembler** des pièces avec des contraintes (coïncidence, concentricité, distance…) ;
- **dessiner** des plans cotés et tolérancés, imprimables en PDF à l'échelle ou exportés en DXF ;
- **chiffrer** une fabrication (usinage, impression 3D, découpe, tôlerie) ;
- **demander** une pièce ou un plan en français à un assistant d'intelligence artificielle.

Cette notice suit la version indiquée en couverture ; elle est refaite à chaque version, avec des captures d'écran
prises automatiquement dans le logiciel. Les nouveautés de chaque version sont dans le fichier `CHANGELOG.md` et
dans la fenêtre de mise à jour.

> VLCAD est en version bêta : il est utilisable pour du vrai travail mais encore en développement actif.
> Vérifiez toujours les cotes, les plans et les devis qu'il produit avant de fabriquer.

**Conventions de cette notice.** Les commandes sont écrites ainsi : **Esquisse > Tôle…** (menu, puis commande),
les touches ainsi : <kbd>Ctrl</kbd>+<kbd>Z</kbd>. Les unités sont le millimètre et le degré. Sur Mac, <kbd>Ctrl</kbd>
correspond à <kbd>⌘</kbd> et <kbd>Alt</kbd> à <kbd>Option</kbd>.

# Installation et mises à jour

## Installer VLCAD

Les versions se téléchargent sur **vlcad.crea-dictive.fr** et dans les versions publiées sur GitHub
(github.com/Luigi084/VLCAD/releases).

| Système | Fichier | Installation |
|---|---|---|
| Windows 10 / 11, 64 bits | `VLCAD-Setup-….exe` | Double-clic, choix du dossier et de la langue, c'est tout. |
| Linux 64 bits | `VLCAD-…-x86_64.AppImage` | Rendre le fichier exécutable (clic droit > Propriétés, ou `chmod +x`), puis double-clic. |
| macOS 14.4 ou plus récent | `VLCAD-…-macos-universal.dmg` | Ouvrir l'image disque, glisser VLCAD sur le dossier Applications. |

**Windows** peut afficher « Windows a protégé votre ordinateur » (l'installateur n'est pas signé) : cliquez sur
« Informations complémentaires » puis « Exécuter quand même ».

**macOS** refuse la première ouverture d'une application non signée par un compte développeur Apple : ouvrez
**Réglages Système > Confidentialité et sécurité**, descendez jusqu'au message concernant VLCAD et cliquez
« Ouvrir quand même » (une seule fois). Une version qui n'a que `…-macos-x86_64.dmg` tourne aussi sur les Mac
Apple Silicon grâce à Rosetta 2.

## Mises à jour

À chaque lancement, VLCAD vérifie si une version plus récente est publiée. Une fenêtre en présente alors les
nouveautés et propose de l'installer en un clic, ou de sauter cette version. Le menu **Aide > Rechercher des mises à
jour…** vérifie à la main ; **Aide > Vérifier les mises à jour au démarrage** active ou désactive la vérification.
Une mise à jour conserve les réglages, les tarifs et les devis enregistrés.

## Langue

L'interface existe en français, anglais, allemand, espagnol et italien. Sous Windows, la langue se choisit à
l'installation ; sous Linux et macOS, VLCAD suit la langue du système. Elle se change à tout moment par
**Aide > Langue** ; VLCAD propose alors de redémarrer.

# Découvrir l'interface

![La fenêtre de VLCAD au démarrage.](image:fenetre)

La fenêtre se compose de :

- **la barre de menus** (Fichier, Créer, Édition, Esquisse, Sélection, Outils, Devis, Vue, Aide), qui contient toutes
  les commandes ;
- **le ruban**, juste en dessous : les commandes les plus utiles, rangées par onglet de métier ;
- **le panneau Pièces** à gauche : l'arbre des pièces, de leurs fonctions de construction, des sous-ensembles et des
  contraintes d'assemblage ;
- **la vue 3D** au centre (ou l'esquisse en cours) ;
- **le panneau Propriétés** à droite : dimensions, volume, centre de gravité, matériau et masse de la pièce choisie ;
- **le panneau Commandes** en bas : le journal de ce que fait VLCAD et une ligne de commande (tapez `aide` pour la
  liste des commandes texte) ;
- **la barre d'état** : l'aide de la commande en cours et le nombre de fils de calcul.

Les panneaux se déplacent, se détachent et se ferment comme dans tout logiciel ; le menu **Vue** les réaffiche.

## Le ruban

Chaque onglet regroupe un métier. L'onglet **Esquisse** s'affiche tout seul pendant le dessin d'une esquisse.

![Onglet Accueil : fichiers, mode 3D / esquisse, vues, affichage, annulation.](image:ruban-accueil)

![Onglet Esquisse : outils de dessin, modifications, contraintes, saisie, passage en 3D.](image:ruban-esquisse)

![Onglet Fonctions : primitives, références, perçages, congés, coque, répétitions, tôlerie, cotes nommées, assistant IA.](image:ruban-fonctions)

![Onglet Édition directe : modifier une pièce importée sans historique.](image:ruban-edition-directe)

![Onglet Évaluer : mesures, masse, coupe, interférences, analyse des surfaces.](image:ruban-evaluer)

![Onglet Assemblage : contraintes, résolution, glisser, pièce fixe, répétition de composants, contrôle.](image:ruban-assemblage)

![Onglet Mise en plan : plan éditable, projection, plan 2D, nomenclature.](image:ruban-mise-en-plan)

![Onglet Devis : chiffrage, tarifs, devis enregistrés.](image:ruban-devis)

Une commande grisée ne s'applique pas à la sélection actuelle (par exemple « Ø du trou » sans face cylindrique
choisie). Le survol d'un bouton affiche une bulle d'aide.

## Annuler, rétablir

Toute modification s'annule par <kbd>Ctrl</kbd>+<kbd>Z</kbd> (**Édition > Annuler**) et se rétablit par
<kbd>Ctrl</kbd>+<kbd>Y</kbd> (<kbd>Ctrl</kbd>+<kbd>Maj</kbd>+<kbd>Z</kbd> sous Linux et macOS). Dans une esquisse, l'annulation porte sur l'esquisse ; dans la mise en plan, sur le
plan. Une demande à l'assistant IA s'annule d'un seul <kbd>Ctrl</kbd>+<kbd>Z</kbd>, même si elle a créé plusieurs
pièces.

## Thème

VLCAD a un thème sombre (par défaut) et un thème clair : tapez `theme clair` ou `theme sombre` dans la ligne de
commande. Les couleurs du fond de la vue 3D se règlent par **Vue > Fond de la vue…**.

# Se déplacer dans la vue 3D

## Souris et clavier

| Action | Souris | Variante |
|---|---|---|
| Zoomer | Molette | |
| Tourner | Molette enfoncée et glissée | <kbd>Alt</kbd> + clic gauche glissé (pratique sur un pavé tactile) |
| Déplacer la vue | Clic droit glissé | <kbd>Ctrl</kbd> ou <kbd>Maj</kbd> + molette enfoncée |
| Choisir | Clic gauche | <kbd>Ctrl</kbd> ou <kbd>Maj</kbd> + clic : plusieurs pièces |
| Menu de l'élément | Clic droit sur une face, une arête ou une pièce | |

| Touche | Effet |
|---|---|
| <kbd>F</kbd> | Ajuster la vue à l'écran |
| <kbd>Espace</kbd> | Choix de l'orientation : 6 vues, isométrique, normale à la face choisie |
| <kbd>F3</kbd> | Basculer entre la 3D et l'esquisse en cours |
| <kbd>F4</kbd> | Vue éclatée (animée) |
| <kbd>G</kbd> | Déplacer la pièce choisie à la souris |
| <kbd>M</kbd> | Mode Mesure |
| <kbd>Maj</kbd>+<kbd>M</kbd> | Distance entre 2 points |

Les boutons Isométrique, Face, Dessus et Droite de l'onglet Accueil donnent les vues standard. Les plans Face /
Arrière, Dessus / Dessous, Gauche / Droite et l'origine s'affichent en pointillés (**Vue > Plans et origine**) ; le
repère X / Y / Z en bas à gauche rappelle l'orientation.

## Choisir des éléments

Le menu **Sélection** fixe ce que choisit un clic : **Pièces entières** (par défaut), **Sélectionner des faces**,
**Mesure** (sommets, arêtes, faces) ou **Distance entre 2 points**. Un clic sur une face ou une arête fait apparaître
une petite barre d'outils à côté du curseur, avec les commandes possibles (esquisse, longueur, congé, chanfrein,
coupe, mesure…) ; elle s'efface quand la souris s'éloigne.

Le **clic droit** sur une face propose les mesures, « regarder la face », une esquisse sur la face, son contour en DXF
et l'édition directe ; sur une pièce, ses propriétés, la masquer, l'isoler, l'éclater ou la supprimer.

## Styles d'affichage

**Vue > Style d'affichage** (bouton **Style** du ruban) : ombré avec arêtes, ombré, lignes cachées supprimées, lignes
cachées en pointillés, filaire. **Vue > Perspective** passe de la projection parallèle à la perspective.

## Vue en coupe

**Vue > Vue en coupe…** coupe toutes les pièces visibles par un plan (Face, Arrière, Dessus, Dessous, Gauche, Droite,
ou parallèle à une face plane par clic droit sur cette face). Le curseur déplace le plan ; « Inverser le côté coupé »
garde l'autre moitié ; la matière coupée est remplie en bleu. **Propriétés de la section…** donne, par pièce et au
total, l'aire coupée (mm²), son centre de gravité et ses moments quadratiques. **Fermer** revient à la vue complète.

![Vue en coupe par le plan de face.](image:coupe)

## Analyse des surfaces

**Vue > Analyse des surfaces** (onglet Évaluer, groupe Surfaces) : les **zébrures** montrent la continuité des
raccords (bandes continues : raccord tangent ; bandes cassées : arête vive) ; la **carte de courbure** colore chaque
zone selon son plus petit rayon local, de R ≥ 1000 mm à R ≤ 1 mm.

# Fichiers

## Ouvrir et importer

**Fichier > Ouvrir…** (<kbd>Ctrl</kbd>+<kbd>O</kbd>) lit :

- les projets VLCAD `.vlcad`, les assemblages `.vlasm` et les pièces `.vlpart` ;
- le **STEP** (`.step`, `.stp`) : un assemblage est séparé en pièces nommées, avec l'arborescence de ses
  sous-ensembles et les positions ;
- le **STL**, l'**OBJ** (une pièce par objet) et le **3MF** (une pièce par objet du plateau, fichiers de Bambu Studio,
  OrcaSlicer et PrusaSlicer compris).

Un fichier peut aussi être glissé sur la fenêtre. À l'ouverture d'un fichier à plusieurs objets, chaque objet reçoit
une couleur ; les objets identiques (vis, roulements) partagent la même. Clic droit > **Couleur…** change la couleur
d'une pièce, et au choix celle de tous les objets identiques.

## Enregistrer

**Fichier > Enregistrer** (<kbd>Ctrl</kbd>+<kbd>S</kbd>) écrit un projet `.vlcad` : pièces, positions, couleurs,
matériaux, historique de construction, esquisse, contraintes, mise en plan. Le format est ouvert et documenté
(`docs/FORMAT_VLCAD.md`). Un projet écrit par une version récente qui utilise une nouveauté est refusé par une
version plus ancienne, qui la perdrait.

## Assemblages de fichiers

Comme dans SolidWorks, un assemblage peut être enregistré en fichiers séparés : un `.vlpart` par pièce (accompagné de
son `.step`) et un `.vlasm` par sous-ensemble. Les chemins sont gardés en relatif et en absolu ; un fichier
introuvable est conservé dans l'arbre et peut être recherché (clic droit > **Rechercher…**). Seuls les fichiers
modifiés sont réécrits. **Fichier > Insérer une pièce ou un sous-ensemble…** ajoute un fichier existant ;
**Fichier > Pack and Go…** copie l'assemblage et tous ses fichiers dans un dossier (pour l'envoyer ou l'archiver).

Dans l'arbre, des pièces se regroupent en sous-ensemble (clic droit > Regrouper), se déplacent par glisser-déposer,
se renomment par <kbd>F2</kbd> et se masquent par leur case.

## Exporter

- **Exporter en STEP…** : pièces nommées, avec l'arborescence et les exemplaires des pièces identiques ;
- **Exporter en STL…** : maillage pour l'impression 3D ;
- **Exporter avec un plugin** : formats ajoutés par les plugins (**Outils > Plugins…**), dont le GLB des jeux vidéo ;
- **Exporter l'image de la vue…** : PNG ou JPEG, jusqu'en 4K ;
- **Exporter le contour de la face sélectionnée (DXF)…** : pour la découpe laser ou plasma ;
- **Exporter le développé de tôle (DXF)…** : voir le chapitre Tôlerie ;
- **Exporter les pièces en plan 2D…** et **Mise en plan…** : voir le chapitre Mise en plan.

# Esquisses

Une esquisse est un dessin 2D posé sur un plan. Elle sert de profil aux extrusions, révolutions, balayages, perçages
et tôles. Ses cotes et ses relations la rendent paramétrique : changer une cote redessine l'esquisse et la pièce qui
en est issue.

## Commencer une esquisse

- **Esquisse > Nouvelle esquisse — plan Dessus / Dessous**, **Face / Arrière** ou **Gauche / Droite** ;
- **Esquisse > Nouvelle esquisse…** puis un clic sur un plan, un plan de référence ou une face plane ;
- **Esquisse sur la face sélectionnée**, ou **Esquisse à partir du contour de la face sélectionnée** (le contour sert
  de référence accrochable) ;
- **Esquisse depuis les pièces 3D (projection)** : les arêtes des pièces projetées sur le plan.

L'onglet Esquisse s'ouvre et la vue passe en 2D. <kbd>F3</kbd> bascule entre l'esquisse et la 3D, où l'esquisse
reste affichée à sa place.

![Esquisse d'une platine : contour, alésage, 4 trous, cotes et relations.](image:esquisse)

## Dessiner

| Outil | Touche | Utilisation |
|---|---|---|
| Sélection | <kbd>S</kbd> | Choisir des entités (<kbd>Ctrl</kbd>+clic : plusieurs), les déplacer |
| Ligne | <kbd>L</kbd> | Clic au départ, clic à chaque sommet ; double-clic ou <kbd>Échap</kbd> pour finir |
| Rectangle | <kbd>R</kbd> | Deux coins opposés |
| Cercle | <kbd>C</kbd> | Centre puis rayon |
| Arc | <kbd>A</kbd> | Centre, début, fin |
| Congé | <kbd>F</kbd> | Clic sur le coin entre deux lignes ; rayon tapé dans la zone de saisie + <kbd>Entrée</kbd> |
| Chanfrein | <kbd>H</kbd> | Clic sur le coin ; distance tapée dans la zone de saisie |

Les points s'accrochent aux extrémités, milieux, centres et à la grille (case **Grille** et son pas). La **zone de
saisie** du ruban accepte des valeurs exactes pendant le dessin : `x;y` (point absolu), `longueur;angle` pour une
ligne, `largeur;hauteur` pour un rectangle, `rayon` pour un cercle, puis <kbd>Entrée</kbd>.

La case **Cotes** affiche toutes les longueurs, diamètres, rayons et angles. **Modifier** (<kbd>E</kbd>) change la
longueur, l'angle ou le rayon de l'entité choisie, ou l'angle entre deux lignes. **Symétrie** copie les entités
choisies par rapport à la dernière ligne choisie (copie liée). **Construction** passe des entités en géométrie de
construction (trait mixte : axes, repères, hors profil). **Éclater** décompose les polylignes en lignes et arcs.

## Relations et cotes pilotantes

Les boutons du groupe **Contraintes** posent une relation sur la sélection : horizontale, verticale, coïncidente,
parallèle, perpendiculaire, égale, tangente, concentrique, fixe, milieu, point sur, symétrique. **Coter**
(<kbd>D</kbd>) pose une cote pilotante adaptée à la sélection : longueur d'une ligne, Ø d'un cercle, R d'un arc,
angle entre deux lignes, distance entre deux points ou d'un point à une ligne. Un double-clic sur une cote la modifie
et l'esquisse se redessine.

Les relations sont repérées par de petites étiquettes vertes (H, V…), les cotes par des valeurs encadrées en bleu. Une
relation impossible est refusée, avec la contrainte en conflit. Le nombre de degrés de liberté restants s'affiche :
à zéro, l'esquisse est complètement définie.

Une cote peut être liée à une **cote nommée** (par exemple `largeur = épaisseur * 12`, voir plus loin).

## Importer, exporter

**Importer un DXF dans l'esquisse…** et **Importer un SVG…** (logos, découpes : les courbes deviennent des segments
et des arcs) ; **Exporter l'esquisse en DXF…**.

## Passer en 3D

Le groupe **Vers la 3D** termine l'esquisse : **Extruder** (<kbd>Ctrl</kbd>+<kbd>Entrée</kbd>), **Révolution**
(autour de la ligne choisie), **Balayage**, **Perçage**, ou **Esquisse > Tôle…**. **Quitter** abandonne l'esquisse.

# Construire des pièces

Chaque opération devient une **fonction** dans l'arbre de la pièce. Un double-clic sur une fonction rouvre son
dialogue ou son esquisse ; la pièce se recalcule avec tout ce qui suit. Clic droit > Supprimer retire une fonction.

![Pièce construite : la fonction d'extrusion dans l'arbre, les propriétés à droite.](image:piece)

## Extrusion

![Dialogue d'extrusion.](image:extrusion)

- **Opération** : nouvelle pièce, ajout à la pièce visée, ou enlèvement de matière.
- **Condition de fin** : borgne (distance), à travers tout, plan milieu (symétrique), jusqu'à un plan ou une face plane
  (avec un décalage), jusqu'à une face courbe (cylindre, cône, sphère… prolongée au besoin).
- **Sens inverse**, et **Direction 2** de l'autre côté du plan d'esquisse.

Toutes les cases de valeur acceptent des calculs (`200 mm - 50 mm`, `2 * 15`, unités mm, cm, m, °) et des noms de
cotes nommées.

## Révolution et balayage

La **révolution** tourne le profil autour d'une ligne choisie dans l'esquisse ; un demi-profil
dessiné contre l'axe est refermé tout seul. Le **balayage** fait suivre à un profil fermé un chemin dessiné dans une
première esquisse (lignes et arcs bout à bout, ou cercle) : l'esquisse du profil s'ouvre perpendiculaire au début du
chemin. Tubes cintrés, mains courantes, rainures circulaires.

## Perçages normalisés

Dans une esquisse, dessinez un cercle par trou (seul son centre compte), puis **Perçage**.

![Assistant de perçage.](image:percage)

Types : simple (passage ISO 273 fin ou moyen, ou Ø libre), taraudé (foret de taraudage), lamé pour vis ISO 4762
(DIN 974-1), fraisé pour vis ISO 10642, de M3 à M20 ; débouchant ou borgne. Les valeurs proposées suivent les normes
et restent modifiables.

## Filetages et taraudages modélisés

**Fonctions > Filetage**, ou clic droit sur une face cylindrique : un vrai filet hélicoïdal est construit sur un arbre
(filetage) ou dans un trou (taraudage).

![Dialogue de filetage.](image:filetage)

Désignations ISO 261 / 262 de M1,6 à M30 en pas gros et fins, ou diamètre et pas libres ; longueur filetée ou toute
la longueur ; départ de l'autre extrémité ; filet à gauche. Profil de base ISO 68-1 (60°), sans tolérance.

## Congés et chanfreins

**Congé** et **Chanfrein** (onglet Fonctions) : cliquez les arêtes, ou une face pour toutes ses arêtes
(<kbd>Ctrl</kbd>+clic pour en ajouter), puis la valeur. Les arêtes sont retrouvées quand la pièce change en amont.

## Coque

![Dialogue de coque.](image:coque)

Cliquez dans la vue les faces à retirer (ouvertures), réglez l'épaisseur des parois, vers l'intérieur ou
l'extérieur. Sans face retirée, la pièce devient creuse et fermée.

## Répétitions et symétrie

![Répétition linéaire.](image:repetition)

**Répétition linéaire** (une ou deux directions, pas et nombre) et **circulaire** (axe, nombre, angle) de fonctions :
trous, enlèvements, bossages. Modifier l'original met les copies à jour ; un aperçu s'affiche en direct et prévient si
des copies tombent hors de la pièce. **Symétrie** reproduit des fonctions, ou toute la pièce, par rapport à un plan
de base, un plan de référence ou une face plane.

## Primitives

**Créer > Boîte…** et **Créer > Cylindre…** donnent des solides simples, modifiables dans l'arbre.

## Plans, axes et points de référence

Menu **Créer** (onglet Fonctions, groupe Référence) :

- **Plans** : décalé d'un plan ou d'une face, par 3 points, milieu de deux plans, perpendiculaire à une arête,
  incliné autour d'un axe X, Y, Z ou d'une arête, perpendiculaire à un axe par un point ;
- **Axes** : d'une arête, d'un cylindre ou d'un cône, par 2 points, intersection de 2 plans ;
- **Points** : sommet ou point cliqué, centre d'un cercle ou milieu d'une arête, centre d'une face, coordonnées.

Ils servent de support d'esquisse, de limite d'extrusion, d'axe de répétition ou de plan de coupe.

## Cotes nommées

**Outils > Cotes nommées…** : une liste de valeurs nommées (`épaisseur = 3`, `largeur = épaisseur * 12`).

![Cotes nommées.](image:cotes-nommees)

Un nom se tape dans n'importe quelle case de valeur ; clic droit sur une fonction > **Lier aux cotes nommées** pour
ses cotes d'esquisse. Changer une cote nommée met à jour toutes les pièces liées.

# Modifier une pièce importée

Une pièce STEP ou STL n'a pas d'historique de construction. L'onglet **Édition directe** la modifie quand même :

- **Longueur** : choisissez une face plane et donnez la nouvelle longueur ; la paroi s'étire ou se raccourcit, les
  trous et découpes suivent sans se déformer (fonctionne aussi depuis la face cylindrique d'un axe) ;
- **Ø du trou** : nouveau diamètre d'un trou ou d'un alésage, débouchant ou borgne ;
- **Déplacer un trou** : nouvelle position du trou choisi ;
- **Rayon d'arrondi** : nouveau rayon d'un congé ou d'un angle arrondi ;
- **Comment faire ?** explique la marche à suivre.

Les congés, chanfreins, coques et répétitions s'appliquent aussi aux pièces importées. Le corps de départ et les
modifications directes apparaissent dans l'arbre comme formes figées.

# Mesurer et évaluer

## Mesures

<kbd>M</kbd> (onglet Évaluer > **Mesure**) : cliquez un sommet, une arête ou une face, puis éventuellement un
second élément : longueurs, diamètres, rayons, angles, entraxes, distances, courbures s'affichent dans les
propriétés et en cote dans la vue. **Conserver la cote** (<kbd>Ctrl</kbd>+<kbd>K</kbd>) la garde à l'écran ; **Effacer
les cotes** les retire. **Vue > Mesure au survol** affiche la mesure de l'élément sous le curseur.
<kbd>Maj</kbd>+<kbd>M</kbd> mesure la distance entre deux points (accroche aux sommets), en mm et en cm.

## Matériau et masse

**Outils > Matériau de la pièce…** (clic droit sur une pièce > Matériau…) : 72 matériaux de l'industrie avec leur
désignation normalisée et leur masse volumique ; la recherche accepte un nom, une désignation (316, 1.0038, POM…).
La pièce prend l'aspect du matériau et sa masse s'affiche dans les propriétés.

![Choix du matériau.](image:materiau)

**Outils > Masse des pièces…** : masse de chaque pièce cochée, masse totale et centre de gravité de l'ensemble.

![Masse et centre de gravité.](image:masse)

## Interférences

**Outils > Détection d'interférences…** calcule le volume commun de chaque paire de pièces visibles (en mm³, en rouge
dans la vue) et liste à part les pièces simplement en contact. Un clic sur une ligne cadre le volume commun.

![Détection d'interférences.](image:interferences)

# Tôlerie

Une tôle part d'une esquisse fermée : le contour devient une plaque d'épaisseur constante, et des **rabats** se plient
sur les côtés choisis. VLCAD calcule la pièce pliée et son **développé** (la tôle à plat, à découper).

## Créer une tôle

Dessinez le contour de la plaque dans une esquisse (trous compris), puis **Esquisse > Tôle…** (onglet Fonctions >
Tôle).

![Dialogue de tôle : aperçu du développé à gauche, réglages à droite.](image:tole-dialogue)

- **Épaisseur** et **Rayon intérieur de pliage** ;
- **Facteur K** : automatique selon DIN 6935 (d'après R / t), **selon le matériau**, ou imposé. « Selon le
  matériau » prend la ligne de la table qui correspond au matériau de la pièce (son nom exact, sinon sa famille :
  aciers, aciers inoxydables, aluminiums, cuivreux, titane) ; chaque ligne donne trois facteurs K, pour R ≤ t,
  t < R ≤ 3 t et R > 3 t. Le bouton **Table…** modifie la table (ajouter une ligne par matériau précis, revenir aux
  valeurs par défaut) pour la caler sur les essais de votre presse plieuse ; elle est gardée sur l'ordinateur. Les
  facteurs choisis sont enregistrés dans la pièce, qui se reconstruit pareil sur une autre machine ;
- **Longueur des rabats** : la longueur saisie est la partie **droite après le pli** (par défaut), ou la longueur
  **jusqu'à l'arête vive extérieure** ou **intérieure**, comme sur un plan coté sans les rayons (pour un pli de 90° au plus ;
  au-delà, cotes prises à la tangence prolongée). Un rabat trop court pour la longueur choisie est refusé ;
- **Épaisseur de l'autre côté du plan d'esquisse** ;
- un tableau des côtés droits du contour : cochez un côté pour y plier un **rabat** (ou cliquez-le dans l'aperçu),
  puis son **angle** (jusqu'à 180°), sa **longueur droite**, son **rayon** (« tôle » : celui de la tôle ; 0 avec
  180° : ourlet écrasé) et son **sens** (vers le haut ou le bas) ;
- **Retrait début / Retrait fin** : le rabat ne prend qu'une partie du côté ;
- **Rabats suivants** : d'autres rabats pliés au bout de celui-ci, l'un après l'autre (voir plus bas) ;
- **Dégagement de pliage** : entaille dans la plaque au bout d'un rabat en retrait, rectangulaire ou oblongue (fond
  rond), de largeur et profondeur automatiques (t et R + t) ou imposées ;
- **Dégagement d'angle** : trou rond ou carré au sommet où deux rabats se rejoignent (2 (R + t) par défaut) ; les
  rabats commencent à son bord.

L'aperçu montre le développé en direct, avec ses dimensions et le nombre de plis.

![Tôle pliée : trois rabats dont un avec un retour (profil en C), un dégagement d'angle rond, un rabat en retrait avec ses entailles.](image:tole)

Un rabat s'ajoute aussi par clic droit sur un bord de la plaque en 3D > **Rabat sur ce côté de la tôle…**.

## Rabats sur un rabat

Le bouton de la colonne **Rabats suivants** (« aucun… » au départ) ouvre la liste des rabats pliés au bout du rabat
de ce côté, dans l'ordre : **Ajouter** une ligne par pli, puis son **angle**, sa **longueur droite**, son **rayon**
(« tôle » : celui de la tôle) et son **sens** :

- **Même sens (U, C)** : le pli revient vers la face du dessus de la tôle — un retour de 10 mm à 90° fait un profil en
  C, deux retours un profil fermé ;
- **Sens inverse (Z)** : le pli part vers l'autre face — une marche en Z, ou, avec un rabat suivant, un profil en
  chapeau.

Le bouton résume la suite (« 90° × 10 ») ; l'aperçu et le nombre de plis tiennent compte de chaque pli. Le développé
met bout à bout toutes les longueurs droites et les longueurs de pli, avec une ligne de pliage par pli (sens et
angle).

## Développé

**Fichier > Exporter le développé de tôle (DXF)…** écrit le contour à plat, trous compris, avec les lignes de pliage
sur le calque PLIAGE (sens et angle de chaque pli). Les perçages et enlèvements faits après la tôle, perpendiculaires
à la plaque ou à la paroi d'un rabat, sont reportés ; ceux qui ne peuvent pas l'être sont nommés. Le développé se
montre aussi dans une mise en plan (vue « développé »).

# Assemblages

Un assemblage est un ensemble de pièces placées les unes par rapport aux autres. VLCAD les positionne par des
**contraintes** : un clic sur un élément de chaque pièce, et la pièce se place.

![Assemblage : plaque fixe, axe concentrique à l'alésage, cube posé ; degrés de liberté dans l'arbre.](image:assemblage)

## Placer à la main

<kbd>G</kbd> (**Déplacer**) fait glisser la pièce choisie le long des flèches X, Y, Z, avec accroches : contact,
face contre face, faces alignées, axes alignés, centres (<kbd>Maj</kbd> : déplacement libre). Le panneau du
déplacement accepte aussi ΔX, ΔY, ΔZ tapés au clavier. Clic droit > **Déplacer d'une distance…** déplace la pièce selon X, Y, Z
ou la normale d'une face, avec arrêt au contact de la pièce rencontrée.

## Contraintes

Onglet **Assemblage** :

| Contrainte | Éléments | Effet |
|---|---|---|
| Coïncidence | faces planes, arêtes, sommets | plans en appui, sommet sur sommet ou sur un plan, arête dans un plan, arêtes alignées |
| Distance | les mêmes | même chose, à une distance donnée |
| Concentricité | faces cylindriques ou coniques, arêtes circulaires | axes confondus |
| Parallélisme | plans, axes | directions parallèles |
| Angle | deux plans ou deux axes | angle donné |
| Tangence | cylindre et plan, deux cylindres | surfaces tangentes |
| Engrenage | deux faces cylindriques ou arêtes circulaires | rotations liées par un rapport |
| Pignon-crémaillère | face cylindrique ou arête circulaire du pignon, arête droite de la crémaillère | rotation du pignon liée à la translation de la crémaillère |

Choisissez la contrainte, puis cliquez un élément sur chacune des deux pièces. Une paire qui ne convient pas est
refusée avec la raison. Avant d'être ajoutée, la contrainte est montrée en **aperçu** : la pièce apparaît à la place
qu'elle prendra. **Inverser le sens** la retourne (faces de même sens au lieu d'opposées, ou tangence de l'autre côté)
quand l'autre sens donne une autre place ; **OK** valide, **Annuler** la laisse où elle était.

![Aperçu d'une contrainte : le cube est montré affleurant le bord de la plaque avant d'être validé.](image:contrainte-apercu)

Les contraintes s'affichent dans l'arbre avec leur état (satisfaite, en conflit, élément introuvable) ; un
double-clic les modifie.

![Modifier une contrainte : faces alignées ou en vis-à-vis.](image:contrainte)

**Engrenage et pignon-crémaillère** (groupe **Mécanique**) : ces contraintes ne placent pas les pièces, elles **lient
leurs mouvements** à partir de la position actuelle. Placez d'abord chaque roue sur son axe (concentricité), puis
**Engrenage** : cliquez la face cylindrique (ou l'arête circulaire) de chaque roue ; le **rapport** proposé est le
rapport des rayons (roue A / roue B) : quand A tourne de 10°, B tourne de 20° en sens inverse avec un rapport de 2.
**Même sens de rotation** convient à une courroie ou à une couronne à denture intérieure. **Pignon-crémaillère** :
cliquez le pignon puis une arête droite de la crémaillère, dans le sens de son déplacement ; le
**rayon primitif** proposé est celui du pignon : un tour de pignon fait avancer la crémaillère de 2 π R. Le mouvement
se voit avec **Glisser** ; les degrés de liberté en tiennent compte (chaque contrainte retire un mouvement).

![Engrenage entre deux roues montées sur le bâti : rapport 2.](image:engrenage)

**Bornes** : une distance ou un angle peut rester libre entre un minimum et un maximum (coulisse à course limitée,
charnière à débattement limité) : double-clic sur la contrainte > « … libre entre deux bornes ».

## Pièce fixe, résolution

**Pièce fixe** immobilise la pièce choisie ; sans pièce fixe, la première pièce de chaque groupe reste en place.
**Résoudre** replace toutes les pièces ; avec **Recalage auto**, l'assemblage suit tout seul quand une pièce est
modifiée ou déplacée.

## Degrés de liberté

Sous les contraintes, l'arbre indique pour chaque pièce contrainte ce qui lui reste libre : « complètement
contrainte », « libre en 1 translation(s) et 1 rotation(s) », fixe ou référence. Les contraintes **redondantes** (qui
ne retirent rien que les autres ne retirent déjà) sont signalées en bleu.

## Glisser en respectant les contraintes

**Glisser** : saisissez une pièce à la souris et glissez. Elle ne bouge que selon ce qui lui reste libre (coulisse,
rotation autour d'un axe), entraîne les pièces qui lui sont liées et s'arrête aux bornes. <kbd>Échap</kbd> pendant le
glisser l'annule ; <kbd>Échap</kbd> ou clic droit termine le mode. Chaque glisser s'annule par <kbd>Ctrl</kbd>+<kbd>Z</kbd>.

## Répétition de composants

Onglet **Assemblage** > **Linéaire** ou **Circulaire** (groupe Répétition) : copies des pièces cochées, décalées d'un
**pas** le long d'une direction, ou tournées autour d'un **axe** (angle total réparti, ou angle entre deux copies). La
direction ou l'axe : X, Y, Z, un axe de référence, ou **Choisir dans la vue…** (arête droite, arête circulaire ou face
cylindrique). Le **nombre** compte l'original.

![Répétition linéaire de composants : pièces à répéter, direction, nombre, pas.](image:repetition-composants)

La répétition est **paramétrique** : elle apparaît dans l'arbre sous **Répétitions de composants**, et ses copies
(« Cube (2) », « Cube (3) »…, en italique) **suivent l'original** : modifiez sa forme, son matériau ou sa couleur,
déplacez-le, et les copies se refont à leur place. Un double-clic sur la répétition rouvre son dialogue pour changer le
nombre, le pas, la direction ou les pièces répétées ; les copies en trop sont retirées, celles qui manquent sont
ajoutées.

![Répétition paramétrique : le groupe dans l'arbre, la copie du cube en italique.](image:repetition-parametrique)

Les copies partagent la géométrie de l'original (la nomenclature les compte ensemble) et sont fixes : elles ne se
déplacent pas seules et les contraintes de l'original ne sont pas recopiées. Une copie supprimée le reste (sa place
reste vide). Clic droit sur la répétition :

- **Rendre les copies indépendantes** : la répétition disparaît, les copies deviennent des pièces ordinaires (à
  contraindre ou déplacer une à une) ;
- **Supprimer la répétition et ses copies**.

## Nomenclature

**Outils > Nomenclature…** : les pièces identiques sont regroupées avec leur quantité, leur matériau, leurs masses
unitaire et totale et leur encombrement ; par sous-ensemble (repères 2.1, 2.2…) au choix. Export CSV ; la nomenclature
se place aussi sur le plan, ou sur une **feuille de nomenclature** à part (voir Mise en plan).

![Nomenclature.](image:nomenclature)

# Mise en plan

VLCAD fait des plans de deux façons : un **plan 2D** rapide (export direct), et une **mise en plan éditable**
enregistrée dans le projet.

## Plan 2D rapide

**Fichier > Exporter les pièces en plan 2D…** projette les pièces en 1, 3 ou 6 vues (méthode européenne, arêtes
cachées au choix) vers une esquisse, un DXF ou un PDF à l'échelle. La cotation automatique ajoute les cotes
d'encombrement, les repères de perçage regroupés (« 4 × M6 », lamages, fraisures), les cotes de position des trous,
les axes et les filetages dessinés selon ISO 6410. Le PDF est vectoriel, sur une feuille ISO 5457 de l'A4 à l'A0,
à une échelle ISO 5455 automatique ou imposée, avec un cartouche ISO 7200 ; un assemblage donne plusieurs feuilles
(ensemble, puis une par sous-ensemble et par pièce).

## Mise en plan éditable

**Fichier > Mise en plan…** ouvre l'éditeur de plan.

![Éditeur de mise en plan : trois vues, une coupe droite et une coupe oblique, cotes tolérancées, cote entre arêtes, référence, tolérance de position, état de surface, cartouche.](image:mise-en-plan)

- **Feuille** : format, échelle, nomenclature ; **Nomenclature** ajoute une **feuille de nomenclature** : le tableau
  de l'ensemble seul, sans vue, en tête de feuille, sur plusieurs colonnes de droite à gauche quand les lignes ne
  tiennent pas dans la hauteur (les lignes de trop sont signalées : prenez un format plus grand). La nomenclature
  quitte alors les autres feuilles. **Cartouche** : titre, numéro, auteur, société, matériau (la masse et la
  date sont automatiques).
- **Vue** : vues standard, vues projetées alignées (rappel de projection), vues auxiliaires, développé de tôle. Les
  vues suivent les pièces quand elles changent ; un glisser déplace une vue.
- **Coupes** : horizontale, verticale, brisée, demi-coupe, **oblique** (deux clics sur le trait, à n'importe quel
  angle ; double-clic sur la coupe : angle exact, côté regardé), hachurées ; **Détail** : cercle agrandi.
- **Cotes** : horizontale, verticale, alignée, **entre arêtes** (distance entre deux arêtes parallèles, mesurée
  perpendiculairement à elles : cliquez n'importe où sur chaque arête, puis la place de la cote), **arête – point**
  (distance d'un point à une arête droite, mesurée perpendiculairement à l'arête : cliquez l'arête, puis le point —
  sommet, centre ou milieu d'arête — puis la place de la cote), Ø, R, angle,
  chanfrein, accrochées aux sommets, centres et milieux d'arêtes (elles suivent la pièce). Double-clic : valeur
  affichée, texte (« <> » = valeur), **tolérance** (±, écarts, ajustement H7 / g6, cotes limites).
- **Annotations** : bulle de repère, état de surface ISO 1302, tolérance géométrique ISO 1101 (14 caractéristiques,
  zone Ø, modificateurs Ⓜ Ⓛ, références), référence spécifiée (lettre), symbole de soudure ISO 2553, texte libre.
- **PDF** et **DXF** : export de toutes les feuilles.

![Feuille de nomenclature : le tableau de l'ensemble seul, avec son cartouche.](image:feuille-nomenclature)

Molette : zoom ; <kbd>F</kbd> : ajuster ; double-clic sur un élément : ses propriétés ; **Supprimer** retire
l'élément choisi ; <kbd>Ctrl</kbd>+<kbd>Z</kbd> annule.

L'assistant IA sait aussi faire le plan : « fais le plan de la platine en A3 avec les cotes d'encombrement et le Ø de
l'alésage en H7 » (voir le chapitre suivant).

# Assistant IA

L'assistant construit dans VLCAD à partir d'une demande écrite : il lit les pièces (faces, arêtes, historique), crée
des esquisses, des extrusions, des révolutions, des congés, des coques, des répétitions (de fonctions ou de
composants), des balayages, des plans de référence, règle les matériaux, mesure, vérifie les interférences, fait la
nomenclature et **la mise en plan**
(feuilles, vues, coupes, détails, cotes tolérancées, annotations).

![Panneau de l'assistant IA.](image:assistant-ia)

## Réglages

**Outils > Réglages de l'assistant IA…** :

![Réglages de l'assistant.](image:ia-reglages)

- **Claude** (API Anthropic) ou **ChatGPT** (API OpenAI) : collez votre clé d'API ; elle est rangée dans le coffre de
  mots de passe du système (jamais dans un fichier) ;
- **Ollama** : un serveur d'IA local, sans clé ;
- **IA personnalisée** : votre propre serveur, joignable par Internet (https), avec identifiant et mot de passe
  (protocole documenté dans `docs/IA_PERSONNALISEE.md`).

## Utiliser l'assistant

**Outils > Assistant IA…** (<kbd>Ctrl</kbd>+<kbd>Maj</kbd>+<kbd>I</kbd>) ouvre le panneau. Tapez la demande, puis
<kbd>Ctrl</kbd>+<kbd>Entrée</kbd> ou **Envoyer**. Exemples :

- « Platine 120 × 80 × 8 avec 4 trous Ø 6,5 à 10 mm des bords et des congés de 5 mm » ;
- « Ajoute un taraudage M8 dans le trou central » ;
- « Quelle est la masse de l'ensemble en acier S235 ? » ;
- « Fais le plan de la pièce 1 en A3, avec les cotes d'encombrement, le Ø des trous et une coupe à travers
  l'alésage ».

L'assistant propose un plan d'action pour les demandes importantes, puis construit ; chaque étape s'affiche. Toute la
demande s'annule d'un seul <kbd>Ctrl</kbd>+<kbd>Z</kbd>. **Stop** l'interrompt ; **Nouvelle conversation** repart de
zéro. Vérifiez toujours le résultat : l'IA peut se tromper.

# Devis

**Devis > Nouveau devis…** chiffre les pièces visibles : matière, procédé (usinage CNC, impression 3D, découpe laser
ou plasma, tôlerie), quantité, finitions, main-d'œuvre ; marge et TVA.

![Devis.](image:devis)

Les tarifs et les 19 matières se règlent dans **Devis > Tarifs et matériaux…** (prix au kg, temps machine, coût
horaire, logo et conditions de l'entreprise). Le devis s'exporte en PDF et en CSV ; les devis enregistrés se
retrouvent par **Devis > Dossier des devis enregistrés**. Le chiffrage est une estimation tirée de la géométrie : à
vérifier avant envoi au client.

# Annexes

## Raccourcis clavier

| Raccourci | Commande |
|---|---|
| <kbd>Ctrl</kbd>+<kbd>N</kbd> / <kbd>O</kbd> / <kbd>S</kbd> | Nouveau projet / Ouvrir / Enregistrer |
| <kbd>Ctrl</kbd>+<kbd>Maj</kbd>+<kbd>S</kbd> | Enregistrer sous |
| <kbd>Ctrl</kbd>+<kbd>Z</kbd> / <kbd>Y</kbd> | Annuler / Rétablir |
| <kbd>Ctrl</kbd>+<kbd>C</kbd> / <kbd>V</kbd> / <kbd>A</kbd> | Copier / Coller (copie décalée, historique conservé) / Tout sélectionner |
| <kbd>Suppr</kbd> | Supprimer les pièces choisies |
| <kbd>F</kbd> | Ajuster à l'écran |
| <kbd>Espace</kbd> | Orientation |
| <kbd>F3</kbd> | Basculer 3D / esquisse |
| <kbd>F4</kbd> | Vue éclatée |
| <kbd>G</kbd> | Déplacer une pièce à la souris |
| <kbd>M</kbd> / <kbd>Maj</kbd>+<kbd>M</kbd> | Mesure / Distance entre 2 points |
| <kbd>Ctrl</kbd>+<kbd>K</kbd> | Conserver la cote affichée |
| <kbd>Ctrl</kbd>+<kbd>D</kbd> | Modifier le diamètre du trou |
| <kbd>Ctrl</kbd>+<kbd>Maj</kbd>+<kbd>M</kbd> / <kbd>L</kbd> / <kbd>R</kbd> | Déplacer le trou / Changer une longueur / Rayon d'un arrondi |
| <kbd>Ctrl</kbd>+<kbd>Maj</kbd>+<kbd>D</kbd> | Nouveau devis |
| <kbd>Ctrl</kbd>+<kbd>Maj</kbd>+<kbd>I</kbd> | Assistant IA |
| Esquisse : <kbd>S</kbd> <kbd>L</kbd> <kbd>R</kbd> <kbd>C</kbd> <kbd>A</kbd> <kbd>F</kbd> <kbd>H</kbd> | Sélection, Ligne, Rectangle, Cercle, Arc, Congé, Chanfrein |
| Esquisse : <kbd>E</kbd> / <kbd>D</kbd> | Modifier / Coter |
| Esquisse : <kbd>Ctrl</kbd>+<kbd>Entrée</kbd> | Terminer et extruder |

## Commandes texte

La ligne de commande (panneau Commandes) accepte :

| Commande | Effet |
|---|---|
| `aide` | Liste les commandes |
| `nouveau`, `ouvrir <chemin>`, `enregistrer` | Fichiers |
| `annuler`, `retablir` | Annuler, rétablir |
| `vue iso`, `vue face`, `vue dessus`, `vue droite`, `vue ajuster` | Vues |
| `boite L l h` | Crée une boîte |
| `mesure` | Active la mesure |
| `diametre <d>` | Change le diamètre du trou choisi |
| `eclater` | Éclate la pièce choisie en corps séparés |
| `plan2d` | Projection 2D |
| `devis`, `tarifs` | Devis, tarifs |
| `theme sombre`, `theme clair` | Thème |
| `threads [n]` | Nombre de fils de calcul |
| `version`, `quitter` | Version, quitter |

## Où sont mes données ?

Les tarifs (`tarifs.json`) et les devis (`devis/*.json`) sont dans le dossier de données de l'application :
`%APPDATA%\VLCAD\VLCAD` sous Windows, `~/.local/share/VLCAD/VLCAD` sous Linux. Les clés d'API des assistants sont dans
le coffre de mots de passe du système.

## Aide et contributions

Signalez un problème ou proposez une idée sur GitHub (github.com/Luigi084/VLCAD/issues), en joignant si possible le
fichier concerné et la version (**Aide > À propos de VLCAD**). Le code est libre (GNU GPL v3) : le guide
`CONTRIBUTING.md` explique comment participer.
